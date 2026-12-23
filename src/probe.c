/**
  probe.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Measuring one computer. The measuring itself is done by a small script on that computer
  (probe_windows.ps1 for Windows, probe_posix.py for Linux and macOS, both built into the
  executable), so the sign-in token never leaves it: Faro starts PowerShell here, or the
  OpenSSH client for another computer, hands it the script (on its standard input, or for
  another Windows on the command line) and reads back one line of JSON. Each measurement runs
  on a thread of its own and posts its answer to the window.
**/

#include "faro.h"
#include "json_mini.h"

#define PROBE_TIMEOUT_MS  150000        /* a token renewal on a slow computer takes a while */
#define DETECT_TIMEOUT_MS 30000
#define OUT_CAP           (64 * 1024)
#define PS_LINE_MAX       8000          /* under the 8191 characters cmd.exe takes */
#define CMD_CAP           (PS_LINE_MAX + 2048)

/* "iex ([Console]::In.ReadToEnd())" in UTF-16 and base64: PowerShell runs whatever arrives on
 * its standard input as one script. Encoded, it reads the same to cmd.exe and to PowerShell,
 * whichever of the two the SSH server of a Windows computer starts. */
#define PS_BOOT L"aQBlAHgAIAAoAFsAQwBvAG4AcwBvAGwAZQBdADoAOgBJAG4ALgBSAGUAYQBkAFQAbwBFAG4AZAAoACkAKQA="
#define PS_RUN  L"-NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand "
#define PS_ARGS PS_RUN PS_BOOT

typedef struct {
	Source src;
	HWND to;
	UINT msg;
} ProbeJob;

/* ------------------------------------------------------------------ the answer */

/* The string value of "key" into out; 0 when it is missing or is not a string. */
static int jsonStr(const char* text, const char* key, char* out, size_t cap)
{
	const char* p = jsonAt(text, key);

	out[0] = 0;
	return p && jsonString(p, out, cap, NULL) != NULL;
}

static int jsonNum(const char* text, const char* key, double* v)
{
	const char* p = jsonAt(text, key);
	char* end;

	if (!p || *p == 'n') return 0;      /* missing or null */
	*v = strtod(p, &end);
	return end != p;
}

static int errorCode(const char* e)
{
	if (!strncmp(e, "NOLOGIN", 7)) return ERR_NOLOGIN;
	if (!strncmp(e, "NOCLAUDE", 8)) return ERR_NOCLAUDE;
	if (!strncmp(e, "EXPIRED", 7)) return ERR_EXPIRED;
	if (!strncmp(e, "NET", 3)) return ERR_NET;
	if (!strncmp(e, "REPLY", 5)) return ERR_REPLY;
	return ERR_OTHER;
}

long long parseIsoTime(const char* s)
{
	int y, mo, d, h, mi, sec, n = 0;
	long long days, t;
	const char* p;

	if (!s || sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &sec, &n) != 6 || n < 19) return 0;
	if (mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
	/* days from 1970-01-01 to the date, civil calendar */
	{
		int yy = y - (mo <= 2);
		int era = (yy >= 0 ? yy : yy - 399) / 400;
		int yoe = yy - era * 400;
		int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
		int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
		days = (long long)era * 146097 + doe - 719468;
	}
	t = days * 86400 + h * 3600 + mi * 60 + sec;
	p = s + n;
	if (*p == '.') { p++; while (*p >= '0' && *p <= '9') p++; }
	if (*p == '+' || *p == '-')
	{
		int oh = 0, om = 0, sign = *p == '-' ? -1 : 1;
		if (sscanf(p + 1, "%2d:%2d", &oh, &om) >= 1) t -= sign * (oh * 3600 + om * 60);
	}
	return t;
}

/* "max" + "default_claude_max_5x" -> "Max 5x"; the multiplier is the last part of the tier. */
void planLabel(const char* plan, const char* tier, wchar_t* out, int cap)
{
	wchar_t p[32] = L"";
	const char* m = tier ? strrchr(tier, '_') : NULL;

	if (plan && plan[0])
	{
		MultiByteToWideChar(CP_UTF8, 0, plan, -1, p, 32);
		p[31] = 0;
		p[0] = towupper(p[0]);
	}
	if (m && m[1] >= '0' && m[1] <= '9' && strchr(m, 'x'))
		_snwprintf(out, cap, p[0] ? L"%ls %hs" : L"%ls%hs", p, m + 1);
	else
		lstrcpynW(out, p, cap);
	out[cap - 1] = 0;
}

int parseProbeLine(const char* text, ProbeResult* r)
{
	char s[256], plan[32], tier[64];
	const char *ok = jsonAt(text, "ok"), *off = jsonAt(text, "off");
	double v;

	if (!ok) return 0;
	r->ok = !strncmp(ok, "true", 4);
	r->off = off && !strncmp(off, "true", 4);
	if (jsonNum(text, "measured", &v) && v > 0) r->measuredAt = (long long)v;
	if (jsonNum(text, "s5h", &v)) { r->hasS5h = 1; r->s5h = v; }
	if (jsonNum(text, "week", &v)) { r->hasWeek = 1; r->week = v; }
	if (jsonStr(text, "s5h_reset", s, sizeof(s))) r->s5hReset = parseIsoTime(s);
	if (jsonStr(text, "week_reset", s, sizeof(s))) r->weekReset = parseIsoTime(s);
	if (jsonNum(text, "login_ends", &v)) r->loginEnds = (long long)v;
	for (r->nModels = 0; r->nModels < MAX_MODELS; r->nModels++)
	{
		ModelLimit* m = &r->model[r->nModels];
		char key[16], name[64];
		_snprintf(key, sizeof(key), "m%d_name", r->nModels + 1);
		if (!jsonStr(text, key, name, sizeof(name)) || !name[0]) break;
		MultiByteToWideChar(CP_UTF8, 0, name, -1, m->name, 32);
		m->name[31] = 0;
		key[2] = 0;                     /* "m1" */
		if (!jsonNum(text, key, &m->pct)) m->pct = 0;
		_snprintf(key, sizeof(key), "m%d_reset", r->nModels + 1);
		if (jsonStr(text, key, s, sizeof(s))) m->reset = parseIsoTime(s);
	}
	jsonStr(text, "plan", plan, sizeof(plan));
	jsonStr(text, "tier", tier, sizeof(tier));
	planLabel(plan, tier, r->plan, 48);
	if (!r->ok)
	{
		jsonStr(text, "error", s, sizeof(s));
		r->errCode = errorCode(s);
		MultiByteToWideChar(CP_UTF8, 0, s, -1, r->errText, 200);
		r->errText[199] = 0;
	}
	return 1;
}

/* "uname -s || ver" answered "Linux", "Darwin"... or "Microsoft Windows [Version ...]"; asked
 * for its OS variable, a PowerShell answered "Windows_NT". */
int detectOs(const char* out)
{
	const char* p = out;

	if (strstr(out, "Microsoft Windows") || strstr(out, "Windows_NT")) return OS_WINDOWS;
	while (*p)
	{
		while (isWs(*p)) p++;
		if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) return OS_POSIX;
		while (*p && *p != '\n') p++;
	}
	return OS_AUTO;
}

/* ------------------------------------------------------------------ running a command */

typedef struct { char* p; size_t n; } Buf;

/* Whatever is waiting in a pipe, appended to b (the rest is read and dropped past OUT_CAP). */
static void drain(HANDLE h, Buf* b)
{
	DWORD avail = 0, got;
	char tmp[4096];

	while (PeekNamedPipe(h, NULL, 0, NULL, &avail, NULL) && avail)
	{
		if (!ReadFile(h, tmp, avail < sizeof(tmp) ? avail : sizeof(tmp), &got, NULL) || !got) break;
		if (b->n + got < OUT_CAP) { memcpy(b->p + b->n, tmp, got); b->n += got; b->p[b->n] = 0; }
	}
}

/* CreateProcessW for a command without a window whose standard streams are std[0..2], in the
 * folder dir (NULL: this program's). The child inherits those three handles and no other:
 * several commands start at once on threads of their own, and a pipe end of one kept open by the
 * child of another would never reach its end of file. It starts suspended. */
static int startCommand(const wchar_t* cmd, const wchar_t* dir, HANDLE std[3], PROCESS_INFORMATION* pi)
{
	STARTUPINFOEXW si;
	SIZE_T size = 0;
	wchar_t* line = _wcsdup(cmd);       /* CreateProcessW may write to its command line */
	int ok = 0;

	ZeroMemory(&si, sizeof(si));
	si.StartupInfo.cb = sizeof(si);
	si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	si.StartupInfo.hStdInput = std[0];
	si.StartupInfo.hStdOutput = std[1];
	si.StartupInfo.hStdError = std[2];
	InitializeProcThreadAttributeList(NULL, 1, 0, &size);
	si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)malloc(size);
	if (line && si.lpAttributeList && InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size))
	{
		ok = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, std,
		                               3 * sizeof(HANDLE), NULL, NULL) &&
		     CreateProcessW(NULL, line, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
		                    NULL, dir, &si.StartupInfo, pi);
		DeleteProcThreadAttributeList(si.lpAttributeList);
	}
	free(si.lpAttributeList);
	free(line);
	return ok;
}

/* Runs cmd with no window in the folder dir (NULL: this program's), writes `in` to its standard
 * input and collects what it prints. Returns its exit code, -1 when it could not start, -2 when
 * it ran out of time (and was stopped, with every process it had started). */
static int runCommand(const wchar_t* cmd, const wchar_t* dir, const void* in, DWORD inLen, DWORD timeoutMs, Buf* out, Buf* err)
{
	SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
	HANDLE inR, inW, outR, outW, errR, errW, std[3], job;
	PROCESS_INFORMATION pi;
	DWORD start, code = (DWORD)-1, w;

	if (!CreatePipe(&inR, &inW, &sa, inLen + 4096)) return -1;
	if (!CreatePipe(&outR, &outW, &sa, 0)) { CloseHandle(inR); CloseHandle(inW); return -1; }
	if (!CreatePipe(&errR, &errW, &sa, 0))
	{
		CloseHandle(inR); CloseHandle(inW); CloseHandle(outR); CloseHandle(outW);
		return -1;
	}
	/* the parent's ends are not inherited */
	SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
	SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
	SetHandleInformation(errR, HANDLE_FLAG_INHERIT, 0);

	std[0] = inR;
	std[1] = outW;
	std[2] = errW;
	if (!startCommand(cmd, dir, std, &pi))
	{
		CloseHandle(inR); CloseHandle(inW); CloseHandle(outR); CloseHandle(outW); CloseHandle(errR); CloseHandle(errW);
		return -1;
	}
	CloseHandle(inR);
	CloseHandle(outW);
	CloseHandle(errW);

	/* in a job from before its first instruction, so that what it starts can be stopped with it */
	job = CreateJobObjectW(NULL, NULL);
	if (job && !AssignProcessToJobObject(job, pi.hProcess)) { CloseHandle(job); job = NULL; }
	ResumeThread(pi.hThread);

	/* the pipe was made large enough to take the whole script at once */
	if (inLen) WriteFile(inW, in, inLen, &w, NULL);
	CloseHandle(inW);

	start = GetTickCount();
	for (;;)
	{
		DWORD r = WaitForSingleObject(pi.hProcess, 50);
		drain(outR, out);
		drain(errR, err);
		if (r == WAIT_OBJECT_0) break;
		if (GetTickCount() - start > timeoutMs)
		{
			if (!job || !TerminateJobObject(job, 1)) TerminateProcess(pi.hProcess, 1);
			WaitForSingleObject(pi.hProcess, 5000);
			code = (DWORD)-2;
			break;
		}
	}
	drain(outR, out);
	drain(errR, err);
	if (code != (DWORD)-2) GetExitCodeProcess(pi.hProcess, &code);
	if (job) CloseHandle(job);
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	CloseHandle(outR);
	CloseHandle(errR);
	return (int)code;
}

int runQuiet(const wchar_t* cmd, const wchar_t* dir, DWORD timeoutMs, char* out, size_t cap)
{
	Buf o, e;
	int code;

	o.p = (char*)malloc(OUT_CAP + 1);
	e.p = (char*)malloc(OUT_CAP + 1);
	o.n = e.n = 0;
	if (!o.p || !e.p || !cap) { free(o.p); free(e.p); return -1; }
	o.p[0] = e.p[0] = 0;
	code = runCommand(cmd, dir, NULL, 0, timeoutMs, &o, &e);
	_snprintf(out, cap, "%s%s", o.p, e.p);
	out[cap - 1] = 0;
	free(o.p);
	free(e.p);
	return code;
}

/* ------------------------------------------------------------------ the commands */

static const void* probeScript(int os, DWORD* n)
{
	HRSRC r = FindResourceW(NULL, MAKEINTRESOURCEW(os == OS_WINDOWS ? IDR_PROBE_WINDOWS : IDR_PROBE_POSIX), (LPCWSTR)RT_RCDATA);
	HGLOBAL g = r ? LoadResource(NULL, r) : NULL;

	*n = r ? SizeofResource(NULL, r) : 0;
	return g ? LockResource(g) : NULL;
}

/* Byte i of text in UTF-16LE, or -1 past its end. */
static int utf16Byte(const wchar_t* text, size_t bytes, size_t i)
{
	return i < bytes ? (int)((i & 1) ? text[i / 2] >> 8 : text[i / 2] & 0xff) : -1;
}

/* The Windows probe as one PowerShell command line, without its comment or blank lines, in UTF-16
 * and base64, so that it does not travel on standard input: the OpenSSH client of Windows does not
 * pass on the end of that input, and PowerShell on the other side would wait for it until the
 * measurement ran out of time. 0 when it would not fit in PS_LINE_MAX characters (or in cap);
 * the probe then goes on standard input. */
int psCommandLine(const char* script, size_t n, wchar_t* out, int cap)
{
	static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	wchar_t* text = (wchar_t*)malloc((n + 1) * sizeof(wchar_t));
	const char *p = script, *end = script + n;
	size_t len = 0, bytes, k, o;

	if (!text) return 0;
	while (p < end)
	{
		const char *e = (const char*)memchr(p, '\n', (size_t)(end - p)), *a = p, *b;
		if (!e) e = end;
		b = e;
		while (b > p && b[-1] == '\r') b--;
		while (a < b && (*a == ' ' || *a == '\t')) a++;
		if (a < b && *a != '#')
		{
			if (len) text[len++] = L'\n';
			len += (size_t)MultiByteToWideChar(CP_UTF8, 0, p, (int)(b - p), text + len, (int)(n + 1 - len));
		}
		p = e + 1;
	}
	bytes = len * 2;
	o = wcslen(L"powershell " PS_RUN);
	if (!len || o + (bytes + 2) / 3 * 4 > PS_LINE_MAX || o + (bytes + 2) / 3 * 4 >= (size_t)cap) { free(text); return 0; }
	lstrcpyW(out, L"powershell " PS_RUN);
	for (k = 0; k < bytes; k += 3)
	{
		int b0 = utf16Byte(text, bytes, k), b1 = utf16Byte(text, bytes, k + 1), b2 = utf16Byte(text, bytes, k + 2);
		out[o++] = (wchar_t)b64[b0 >> 2];
		out[o++] = (wchar_t)b64[((b0 & 3) << 4) | (b1 < 0 ? 0 : b1 >> 4)];
		out[o++] = b1 < 0 ? L'=' : (wchar_t)b64[((b1 & 15) << 2) | (b2 < 0 ? 0 : b2 >> 6)];
		out[o++] = b2 < 0 ? L'=' : (wchar_t)b64[b2 & 63];
	}
	out[o] = 0;
	free(text);
	return 1;
}

/* Host and user names go on a command line: letters, digits and . - _ : @ % [ ] only, and
 * never a leading hyphen, so neither can be taken for an option of ssh. */
int sshNameValid(const wchar_t* s, int allowEmpty)
{
	if (!*s) return allowEmpty;
	if (*s == L'-') return 0;
	for (; *s; s++)
		if (!(iswalnum(*s) || wcschr(L".-_:@%[]", *s))) return 0;
	return 1;
}

static void sshPath(wchar_t* out)
{
	wchar_t sys[MAX_PATH];

	if (!GetSystemDirectoryW(sys, MAX_PATH)) lstrcpyW(sys, L"C:\\Windows\\System32");
	_snwprintf(out, MAX_PATH, L"%ls\\OpenSSH\\ssh.exe", sys);
	out[MAX_PATH - 1] = 0;
}

/* The command line that reaches s and runs `remote` there (for a computer reached over SSH;
 * noInput: with nothing on its standard input), or the PowerShell that runs the probe here.
 * 0 when the settings cannot make a safe one, or it does not fit in cap. */
static int buildCommand(const Source* s, const wchar_t* remote, int noInput, wchar_t* cmd, int cap)
{
	wchar_t ssh[MAX_PATH], port[24] = L"", key[MAX_PATH + 48] = L"", user[80] = L"";
	int n;

	if (s->kind == KIND_LOCAL)
	{
		wchar_t sys[MAX_PATH];
		if (!GetSystemDirectoryW(sys, MAX_PATH)) return 0;
		_snwprintf(cmd, cap, L"\"%ls\\WindowsPowerShell\\v1.0\\powershell.exe\" " PS_ARGS, sys);
		cmd[cap - 1] = 0;
		return 1;
	}
	if (!sshNameValid(s->host, 0) || !sshNameValid(s->user, 1) || wcschr(s->key, L'"')) return 0;
	sshPath(ssh);
	if (s->port && s->port != 22) _snwprintf(port, 24, L" -p %d", s->port);
	if (s->key[0]) _snwprintf(key, MAX_PATH + 48, L" -i \"%ls\" -o IdentitiesOnly=yes", s->key);
	if (s->user[0]) _snwprintf(user, 80, L" -l %ls", s->user);
	/* BatchMode: a password prompt would wait forever with nobody to answer it. accept-new: the
	 * first connection to a computer records its key, and a changed key is refused. */
	n = _snwprintf(cmd, cap, L"\"%ls\"%ls -T -o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=10 "
	               L"-o StrictHostKeyChecking=accept-new%ls%ls%ls %ls \"%ls\"", ssh, noInput ? L" -n" : L"", port, key,
	               user, s->host, remote);
	cmd[cap - 1] = 0;
	return n >= 0 && n < cap;
}

/* The first line of what ssh said on its error output that is not one of its notices. */
static void sshReason(const char* err, wchar_t* out, int cap)
{
	const char* p = err;

	out[0] = 0;
	while (*p)
	{
		const char* e = strchr(p, '\n');
		size_t n = e ? (size_t)(e - p) : strlen(p);
		while (n && isWs(p[n - 1])) n--;
		if (n && strncmp(p, "**", 2) && !strstr(p, "Warning: Permanently added"))
		{
			char line[200];
			if (n >= sizeof(line)) n = sizeof(line) - 1;
			memcpy(line, p, n);
			line[n] = 0;
			MultiByteToWideChar(CP_UTF8, 0, line, -1, out, cap);
			out[cap - 1] = 0;
			return;
		}
		if (!e) break;
		p = e + 1;
	}
}

/* The probe's answer: the last {"ok":... in the output, up to the end of its line. PowerShell
 * may print its own progress records around it. */
static const char* lastJsonLine(char* text)
{
	char *p = text, *found = NULL, *e;

	while ((p = strstr(p, "{\"ok\"")) != NULL) found = p++;
	if (found && (e = strchr(found, '\n')) != NULL) *e = 0;
	return found;
}

void probeMeasure(const Source* s, ProbeResult* r)
{
	wchar_t cmd[CMD_CAP], remote[PS_LINE_MAX + 1];
	const void* script;
	DWORD scriptLen;
	Buf out, err;
	int inLine;
	int os = s->kind == KIND_LOCAL ? OS_WINDOWS : s->os != OS_AUTO ? s->os : s->osFound;
	int code;
	const char* line;

	out.p = (char*)malloc(OUT_CAP + 1);
	err.p = (char*)malloc(OUT_CAP + 1);
	if (!out.p || !err.p) { r->errCode = ERR_OTHER; goto done; }

	if (s->kind == KIND_SSH)
	{
		wchar_t ssh[MAX_PATH];
		sshPath(ssh);
		if (GetFileAttributesW(ssh) == INVALID_FILE_ATTRIBUTES) { r->errCode = ERR_NOSSH; goto done; }
	}

	/* which kind of system is on the other side, asked once and remembered for the session */
	if (os == OS_AUTO)
	{
		out.n = err.n = 0;
		out.p[0] = err.p[0] = 0;
		if (!buildCommand(s, L"uname -s || ver", 0, cmd, CMD_CAP)) { r->errCode = ERR_START; goto done; }
		code = runCommand(cmd, NULL, NULL, 0, DETECT_TIMEOUT_MS, &out, &err);
		os = detectOs(out.p);
		/* a Windows whose SSH server starts PowerShell knows neither "||" nor "ver": it is asked in
		 * its own words (255 is ssh itself failing) */
		if (os == OS_AUTO && code >= 0 && code != 255)
		{
			err.n = 0;
			err.p[0] = 0;
			if (!buildCommand(s, L"echo $env:OS", 0, cmd, CMD_CAP)) { r->errCode = ERR_START; goto done; }
			code = runCommand(cmd, NULL, NULL, 0, DETECT_TIMEOUT_MS, &out, &err);
			if (strstr(out.p, "Windows_NT")) os = OS_WINDOWS;
		}
		if (os == OS_AUTO)
		{
			r->errCode = code == -2 ? ERR_TIMEOUT : code == -1 ? ERR_START : ERR_SSH;
			sshReason(err.p, r->errText, 200);
			goto done;
		}
	}
	r->osFound = os;

	script = probeScript(os, &scriptLen);
	/* to another Windows, on the command line when it fits; ssh -n then gives the other side
	 * nothing on standard input, so nothing to wait for */
	inLine = script && s->kind == KIND_SSH && os == OS_WINDOWS &&
	         psCommandLine((const char*)script, scriptLen, remote, PS_LINE_MAX + 1);
	if (!script || !buildCommand(s, inLine ? remote : os == OS_WINDOWS ? L"powershell " PS_ARGS : L"python3 -", inLine,
	                             cmd, CMD_CAP))
	{
		r->errCode = ERR_START;
		goto done;
	}
	out.n = err.n = 0;
	out.p[0] = err.p[0] = 0;
	code = runCommand(cmd, NULL, script, inLine ? 0 : scriptLen, PROBE_TIMEOUT_MS, &out, &err);
	line = lastJsonLine(out.p);
	if (line && parseProbeLine(line, r)) goto done;
	if (code == -2) r->errCode = ERR_TIMEOUT;
	else if (code == -1) r->errCode = ERR_START;
	else
	{
		r->errCode = s->kind == KIND_SSH ? ERR_SSH : ERR_OTHER;
		sshReason(err.p, r->errText, 200);
	}

done:
	free(out.p);
	free(err.p);
}

static DWORD WINAPI probeThread(void* arg)
{
	ProbeJob* j = (ProbeJob*)arg;
	ProbeResult* r = (ProbeResult*)calloc(1, sizeof(ProbeResult));

	if (r)
	{
		r->id = j->src.id;
		probeMeasure(&j->src, r);
		if (!r->ok && !r->errCode) r->errCode = ERR_OTHER;
		if (!PostMessageW(j->to, j->msg, 0, (LPARAM)r)) free(r);
	}
	free(j);
	return 0;
}

int probeStart(const Source* s, HWND to, UINT msg)
{
	ProbeJob* j = (ProbeJob*)malloc(sizeof(ProbeJob));
	HANDLE t;

	if (!j) return 0;
	j->src = *s;
	j->to = to;
	j->msg = msg;
	t = CreateThread(NULL, 0, probeThread, j, 0, NULL);
	if (!t) { free(j); return 0; }
	CloseHandle(t);
	return 1;
}
