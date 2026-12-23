/**
  updui.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The window side of the self-installing update: the daily check, the question, the download
  and its verification on a thread of its own, running the setup (update.c has the rest).

  When GitHub has a newer release, one question, and then everything happens alone: the setup
  and its signature (<setup>.sigv2) are downloaded, the signature must be the author's, for this
  program and the version offered (without it nothing runs and the file is deleted), Faro
  closes, the setup runs in silence keeping the install options, waits for this process to be
  gone (/WHWAITPID) and starts Faro again (/WHRELAUNCH, see installer/Faro.iss). A portable copy
  cannot be installed over: it is offered the download page.
**/

#include "faro.h"
#include "update.h"

#include <winhttp.h>
#include <bcrypt.h>
#include <time.h>

#define UPD_AGENT  L"Faro/" APP_VERSION
#define UPD_PAGE   L"https://" APP_REPO L"/releases/latest"
#define UPD_FOLDER L"FaroUpdate-"

struct UpdJob {
	int stage;                          /* 0 the check, 1 the download */
	int interactive;                    /* asked for from the menu: say so when nothing is new */
	DWORD err;                          /* Win32 / WinHTTP error, or HTTP status; 0 = none */
	int errStr;                         /* or a string saying what went wrong; 0 = none */
	UpdRelease rel;
	wchar_t file[MAX_PATH];             /* the verified setup (stage 1) */
	HANDLE lock;                        /* read handle to it, denying writes and deletes: from the
	                                     * check until the setup has started, nobody can swap it */
};

static int gUpdBusy = 0;
static UpdJob* gUpdCheck = NULL;        /* the check running, if any (only the window's thread uses it) */
static int gUpdDownloading = 0;
static int gUpdAsking = 0;              /* a question about a new version is on the screen */
static wchar_t gUpdTag[64];

typedef struct { char* p; size_t n, cap; } MemSink;
typedef struct { HANDLE f; int lastPct; ULONGLONG lastMb; } FileSink;

static void unlockSetup(UpdJob* j)
{
	if (j->stage && j->lock && j->lock != INVALID_HANDLE_VALUE) CloseHandle(j->lock);
	j->lock = INVALID_HANDLE_VALUE;
}

static int sinkMem(void* ctx, const BYTE* d, DWORD n, ULONGLONG done, ULONGLONG total)
{
	MemSink* m = (MemSink*)ctx;

	(void)done; (void)total;
	if (m->n + n + 1 > m->cap) return 0;        /* larger than any answer we expect */
	memcpy(m->p + m->n, d, n);
	m->n += n;
	m->p[m->n] = 0;
	return 1;
}

static int sinkFile(void* ctx, const BYTE* d, DWORD n, ULONGLONG done, ULONGLONG total)
{
	FileSink* s = (FileSink*)ctx;
	DWORD w;

	if (!WriteFile(s->f, d, n, &w, NULL) || w != n) return 0;
	if (total)
	{
		int pct = (int)(done * 100 / total);
		if (pct != s->lastPct) { s->lastPct = pct; PostMessageW(hMain, WM_APP_PROGRESS, (WPARAM)pct, (LPARAM)done); }
	}
	else if ((done >> 20) != s->lastMb) { s->lastMb = done >> 20; PostMessageW(hMain, WM_APP_PROGRESS, (WPARAM)-1, (LPARAM)done); }
	return 1;
}

static int memOpen(MemSink* m, size_t cap)
{
	m->cap = cap;
	m->n = 0;
	m->p = (char*)malloc(cap);
	if (m->p) m->p[0] = 0;
	return m->p != NULL;
}

/* Hands the finished job to the window (onUpdateDone), or frees it when the window is gone. */
static void finishJob(UpdJob* j)
{
	if (!PostMessageW(hMain, WM_APP_UPDATE, 0, (LPARAM)j))
	{
		unlockSetup(j);
		free(j);
	}
}

static DWORD WINAPI checkThread(void* arg)
{
	UpdJob* j = (UpdJob*)arg;
	MemSink m;

	if (!memOpen(&m, 1 << 20)) j->err = ERROR_OUTOFMEMORY;
	else
	{
		j->err = upd_http_get(UPD_API_URL, UPD_AGENT, L"application/vnd.github+json", 10000, sinkMem, &m);
		if (!j->err && !upd_parse_release(m.p, &j->rel)) j->errStr = S_UPD_BADREPLY;
		free(m.p);
	}
	finishJob(j);
	return 0;
}

/* Downloads go to %TEMP%\FaroUpdate-<16 random hex digits>, a new folder each time, so no
 * other program can prepare a file there in advance. Returns 0 if no folder could be made. */
static int newUpdateFolder(wchar_t* dir)
{
	wchar_t base[MAX_PATH];
	BYTE r[8];
	int tries, i;

	if (!GetTempPathW(MAX_PATH, base)) return 0;
	for (tries = 0; tries < 8; tries++)
	{
		wchar_t* p;
		if (BCryptGenRandom(NULL, r, sizeof(r), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return 0;
		_snwprintf(dir, MAX_PATH, L"%ls" UPD_FOLDER, base);
		dir[MAX_PATH - 1] = 0;
		p = dir + wcslen(dir);
		if (p + 17 > dir + MAX_PATH) return 0;
		for (i = 0; i < 8; i++) { _snwprintf(p, 3, L"%02x", r[i]); p += 2; }
		*p = 0;
		if (CreateDirectoryW(dir, NULL)) return 1;
		if (GetLastError() != ERROR_ALREADY_EXISTS) return 0;
	}
	return 0;
}

/* Removes the setups of earlier updates (run, failed or cut short when Faro closed). A file
 * still in use (a setup still running) refuses and stays for the next start. */
void removeUpdateLeftovers(void)
{
	wchar_t base[MAX_PATH], pat[MAX_PATH], dir[MAX_PATH], f[MAX_PATH];
	WIN32_FIND_DATAW d, e;
	HANDLE h, k;

	if (!GetTempPathW(MAX_PATH, base)) return;
	_snwprintf(pat, MAX_PATH, L"%ls" UPD_FOLDER L"*", base);
	pat[MAX_PATH - 1] = 0;
	h = FindFirstFileW(pat, &d);
	if (h == INVALID_HANDLE_VALUE) return;
	do
	{
		if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
		_snwprintf(dir, MAX_PATH, L"%ls%ls", base, d.cFileName);
		dir[MAX_PATH - 1] = 0;
		_snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
		pat[MAX_PATH - 1] = 0;
		k = FindFirstFileW(pat, &e);
		if (k != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (e.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
				_snwprintf(f, MAX_PATH, L"%ls\\%ls", dir, e.cFileName);
				f[MAX_PATH - 1] = 0;
				DeleteFileW(f);
			} while (FindNextFileW(k, &e));
			FindClose(k);
		}
		RemoveDirectoryW(dir);
	} while (FindNextFileW(h, &d));
	FindClose(h);
}

/* The whole of an open file, for checking its signature; NULL if it cannot be read. */
static char* readHandle(HANDLE f, DWORD* n)
{
	LARGE_INTEGER size;
	char* p;
	DWORD got = 0;

	if (!GetFileSizeEx(f, &size) || size.QuadPart > 256u * 1024 * 1024) return NULL;
	p = (char*)malloc((size_t)size.QuadPart + 1);
	if (!p) return NULL;
	SetFilePointer(f, 0, NULL, FILE_BEGIN);
	if (!ReadFile(f, p, (DWORD)size.QuadPart, &got, NULL) || got != (DWORD)size.QuadPart) { free(p); return NULL; }
	*n = got;
	return p;
}

/* The thread of the download: the setup's signature, then the setup, then the check of one
 * against the other. The check is made through a handle that denies writing and deleting to
 * everyone else and stays open until the setup has been started (onUpdateDone), so the file
 * that runs is the file that was checked. A setup that is incomplete or does not validate is
 * deleted here, so it can never be run. */
static DWORD WINAPI downloadThread(void* arg)
{
	UpdJob* j = (UpdJob*)arg;
	wchar_t dir[MAX_PATH], name[128], url[1024];
	MemSink sig;
	FileSink s;

	j->lock = INVALID_HANDLE_VALUE;
	if (!newUpdateFolder(dir)) { j->err = GetLastError() ? GetLastError() : ERROR_PATH_NOT_FOUND; finishJob(j); return 0; }
	MultiByteToWideChar(CP_UTF8, 0, j->rel.setupName, -1, name, 128);
	_snwprintf(j->file, MAX_PATH, L"%ls\\%ls", dir, name);
	j->file[MAX_PATH - 1] = 0;

	if (!memOpen(&sig, 1024)) { j->err = ERROR_OUTOFMEMORY; RemoveDirectoryW(dir); finishJob(j); return 0; }
	MultiByteToWideChar(CP_UTF8, 0, j->rel.setupSigUrl, -1, url, 1024);
	j->err = upd_http_get(url, UPD_AGENT, NULL, 30000, sinkMem, &sig);
	if (j->err == HTTP_STATUS_NOT_FOUND) { j->err = 0; j->errStr = S_UPD_BADSIG; }   /* listed, but not there */
	if (j->err || j->errStr) { free(sig.p); RemoveDirectoryW(dir); finishJob(j); return 0; }

	s.lastPct = -1;
	s.lastMb = 0;
	s.f = CreateFileW(j->file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (s.f == INVALID_HANDLE_VALUE) j->err = GetLastError();
	else
	{
		MultiByteToWideChar(CP_UTF8, 0, j->rel.setupUrl, -1, url, 1024);
		j->err = upd_http_get(url, UPD_AGENT, NULL, 60000, sinkFile, &s);
		if (!FlushFileBuffers(s.f) && !j->err) j->err = GetLastError();
		CloseHandle(s.f);
		if (!j->err)
		{
			j->lock = CreateFileW(j->file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
			if (j->lock == INVALID_HANDLE_VALUE) j->err = GetLastError();
			else
			{
				DWORD n = 0;
				char* body = readHandle(j->lock, &n);
				if (!body || !upd_release_signed(UPD_ID, j->rel.tag, body, n, sig.p)) j->errStr = S_UPD_BADSIG;
				free(body);
			}
		}
	}
	if (j->err || j->errStr)
	{
		if (j->lock != INVALID_HANDLE_VALUE) { CloseHandle(j->lock); j->lock = INVALID_HANDLE_VALUE; }
		DeleteFileW(j->file);
		RemoveDirectoryW(dir);
	}
	free(sig.p);
	finishJob(j);
	return 0;
}

static void startUpdateJob(int stage, int interactive, const UpdRelease* rel)
{
	UpdJob* j = (UpdJob*)calloc(1, sizeof(UpdJob));
	HANDLE t = NULL;

	if (j)
	{
		j->stage = stage;
		j->interactive = interactive;
		if (rel) j->rel = *rel;
		gUpdBusy = 1;
		if (stage == 0) gUpdCheck = j;
		t = CreateThread(NULL, 0, stage ? downloadThread : checkThread, j, 0, NULL);
	}
	if (t) { CloseHandle(t); return; }
	free(j);
	gUpdBusy = 0;
	gUpdCheck = NULL;
	gUpdDownloading = 0;
	setStatusText(NULL);
}

/* One automatic check a day, stamped in the .ini when GitHub answered; one that fails, for want
 * of a network for example, is tried again at the next hour. */
static int dailyCheckDue(void)
{
	wchar_t buf[32];
	long long last, now = (long long)_time64(NULL);

	iniStr(SEC_GENERAL, L"UpdateCheck", buf, 32);
	last = _wtoi64(buf);
	return now - last >= 24 * 3600 || now < last;
}

static void stampCheck(void)
{
	wchar_t buf[32];

	_snwprintf(buf, 32, L"%lld", (long long)_time64(NULL));
	buf[31] = 0;
	iniSetStr(SEC_GENERAL, L"UpdateCheck", buf);
}

void checkUpdates(int interactive)
{
	if (gUpdBusy)
	{
		/* the daily check is under way: asked for from the menu, it now answers as such */
		if (interactive && gUpdCheck) { gUpdCheck->interactive = 1; setStatusText(T(S_UPD_CHECKING)); }
		return;
	}
	if (!interactive && (gUpdAsking || !gAutoUpdate || !dailyCheckDue())) return;
	if (interactive) setStatusText(T(S_UPD_CHECKING));
	startUpdateJob(0, interactive, NULL);
}

/* Message boxes go over the widget when it is shown, or stand alone when it is hidden. */
static HWND owner(void) { return IsWindowVisible(hMain) ? hMain : NULL; }

static void updateMessage(int fmt, const UpdJob* j)
{
	wchar_t why[256], msg[640];

	if (j->errStr) lstrcpynW(why, T(j->errStr), 256);
	else { _snwprintf(why, 256, T(S_UPD_NET), (unsigned long)j->err); why[255] = 0; }
	_snwprintf(msg, 640, T(fmt), why);
	msg[639] = 0;
	MessageBoxW(owner(), msg, L"Faro", MB_OK | MB_ICONWARNING);
}

/* The buttons of the two questions; above the ids of the system's own (IDOK, IDCANCEL...). */
enum { BTN_NOW = 100, BTN_NOTES, BTN_LATER, BTN_YES, BTN_NO };

/* A question with its own buttons (the first is the default). Returns the id of the button
 * pressed, or another number when the dialog was closed. */
static int ask(const wchar_t* head, const wchar_t* body, TASKDIALOG_BUTTON* b, int n)
{
	TASKDIALOGCONFIG tc;
	int r = 0;

	ZeroMemory(&tc, sizeof(tc));
	tc.cbSize = sizeof(tc);
	tc.hwndParent = owner();
	tc.hInstance = gInst;
	tc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
	tc.pszWindowTitle = L"Faro";
	tc.pszMainIcon = TD_INFORMATION_ICON;
	tc.pszMainInstruction = head;
	tc.pszContent = body;
	tc.cButtons = (UINT)n;
	tc.pButtons = b;
	tc.nDefaultButton = b[0].nButtonID;
	if (FAILED(TaskDialogIndirect(&tc, &r, NULL, NULL))) return 0;
	return r;
}

/* The one question; answers as ask does. */
static int askUpdate(const wchar_t* tag)
{
	TASKDIALOG_BUTTON b[3];
	wchar_t head[256], body[1024];

	_snwprintf(head, 256, T(S_UPD_ASK_HEAD), tag);
	head[255] = 0;
	_snwprintf(body, 1024, T(S_UPD_ASK), APP_VERSION);
	body[1023] = 0;
	b[0].nButtonID = BTN_NOW;   b[0].pszButtonText = T(S_UPD_NOW);
	b[1].nButtonID = BTN_NOTES; b[1].pszButtonText = T(S_UPD_NOTES);
	b[2].nButtonID = BTN_LATER; b[2].pszButtonText = T(S_UPD_LATER);
	return ask(head, body, b, 3);
}

/* The first start asks once whether Faro may ask GitHub for a new version every day, instead
 * of doing it unasked. A dialog closed without an answer saves nothing and the question comes
 * back next time. A start by the setup after an update means the check was on: it stays on. */
void askAutoUpdateOnce(int updated)
{
	TASKDIALOG_BUTTON b[2];
	int r;

	if (iniInt(SEC_GENERAL, L"CheckUpdatesAsked", 0)) return;
	if (updated) { gAutoUpdate = 1; saveGeneral(); iniSetInt(SEC_GENERAL, L"CheckUpdatesAsked", 1); return; }

	b[0].nButtonID = BTN_YES; b[0].pszButtonText = T(S_FIRST_UPD_YES);
	b[1].nButtonID = BTN_NO;  b[1].pszButtonText = T(S_FIRST_UPD_NO);
	r = ask(T(S_FIRST_UPD_HEAD), T(S_FIRST_UPD_BODY), b, 2);
	if (r != BTN_YES && r != BTN_NO) { gAutoUpdate = 0; return; }   /* asked again next time */
	gAutoUpdate = (r == BTN_YES);
	saveGeneral();
	iniSetInt(SEC_GENERAL, L"CheckUpdatesAsked", 1);
	settingsRefresh();
}

/* "Version x is available": a question that opens the download page on Yes. */
static void offerPage(int fmt, const wchar_t* tag)
{
	wchar_t msg[640];

	_snwprintf(msg, 640, T(fmt), tag, APP_VERSION);
	msg[639] = 0;
	if (MessageBoxW(owner(), msg, L"Faro", MB_YESNO | MB_ICONINFORMATION) == IDYES)
		ShellExecuteW(NULL, L"open", UPD_PAGE, NULL, NULL, SW_SHOWNORMAL);
}

void onUpdateProgress(int pct, ULONGLONG done)
{
	wchar_t amount[32], buf[256];

	if (!gUpdDownloading) return;
	if (pct >= 0) _snwprintf(amount, 32, L"%d %%", pct);
	else          _snwprintf(amount, 32, L"%u MB", (unsigned)(done >> 20));
	amount[31] = 0;
	_snwprintf(buf, 256, T(S_UPD_DOWNLOADING), gUpdTag, amount);
	buf[255] = 0;
	setStatusText(buf);
}

void onUpdateDone(UpdJob* j)
{
	gUpdBusy = 0;
	gUpdCheck = NULL;

	if (j->stage == 0)
	{
		wchar_t tag[64];
		const wchar_t* bare = tag;

		if (!j->err) stampCheck();
		if (j->interactive) setStatusText(NULL);
		gUpdAsking = 1;
		if (j->err || j->errStr)
		{
			if (j->interactive) updateMessage(S_UPD_ERROR, j);
			gUpdAsking = 0;
			free(j);
			return;
		}
		MultiByteToWideChar(CP_UTF8, 0, j->rel.tag, -1, tag, 64);
		tag[63] = 0;
		while (*bare == L'v' || *bare == L'V') bare++;
		if (!upd_is_newer(tag, APP_VERSION))
		{
			if (j->interactive)
			{
				wchar_t msg[256];
				_snwprintf(msg, 256, T(S_UPD_UPTODATE), APP_VERSION);
				msg[255] = 0;
				MessageBoxW(owner(), msg, L"Faro", MB_OK | MB_ICONINFORMATION);
			}
		}
		else if (!upd_installed_copy()) offerPage(S_UPD_PORTABLE, bare);
		else if (!j->rel.setupUrl[0] || !j->rel.setupSigUrl[0]) offerPage(S_UPD_AVAILABLE, bare);
		else
		{
			int r = askUpdate(bare);
			if (r == BTN_NOTES) ShellExecuteW(NULL, L"open", UPD_PAGE, NULL, NULL, SW_SHOWNORMAL);
			else if (r == BTN_NOW)
			{
				lstrcpynW(gUpdTag, bare, 64);
				gUpdDownloading = 1;
				onUpdateProgress(0, 0);
				startUpdateJob(1, 1, &j->rel);
			}
		}
		gUpdAsking = 0;
		free(j);
		return;
	}

	/* the download is over: run the verified setup, then close so that it can replace Faro */
	gUpdDownloading = 0;
	if (!j->err && !j->errStr)
	{
		SHELLEXECUTEINFOW sei;
		wchar_t args[160];

		_snwprintf(args, 160, L"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /WHWAITPID=%lu /WHRELAUNCH=1",
		           (unsigned long)GetCurrentProcessId());
		args[159] = 0;
		ZeroMemory(&sei, sizeof(sei));
		sei.cbSize = sizeof(sei);
		sei.fMask = SEE_MASK_NOASYNC;
		sei.hwnd = owner();
		sei.lpVerb = L"open";
		sei.lpFile = j->file;
		sei.lpParameters = args;
		sei.nShow = SW_SHOWNORMAL;
		if (ShellExecuteExW(&sei))
		{
			/* the setup has started (SEE_MASK_NOASYNC): the file can be let go */
			unlockSetup(j);
			free(j);
			quitFaro();
			return;
		}
		j->err = GetLastError();                /* refused, e.g. the elevation prompt cancelled */
	}
	unlockSetup(j);
	setStatusText(NULL);
	updateMessage(S_UPD_FAILED, j);
	free(j);
}
