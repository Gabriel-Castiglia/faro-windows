/**
  ping.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Session pings: a one-word message to Claude at set times, so that the 5-hour windows of the
  plan start when the user wants them to and reset inside working hours. The plan (days, times,
  working hours) is kept in faro.ini; a task of the Windows Task Scheduler runs "faro.exe /ping"
  at those times. A ping first measures this computer and sends nothing when a window is
  already open, so two computers on the same account, or a ping that comes late, never spend
  a message twice. When the window it finds open ends where the plan would lose a fresh limit,
  it leaves one more ping for the minute after that window ends, in a task of its own that
  runs once and goes away.
**/

#include "faro.h"

#include <lmcons.h>
#include <sddl.h>
#include <time.h>

/* installer/Faro.iss has these three too (tools/audit_sources.py compares them) */
#define TASK_NAME     L"Faro session pings"
#define TASK_USER     L" - "            /* between it and the name of the user */
#define TASK_BAD      L"\\/:*?\"<>|"    /* what the name of a task cannot hold */
#define TASK_ONCE     L" - once"        /* after the user's task name: the one extra ping */
#define TASK_CAP      (UNLEN + 32)
#define TASK_XML_CAP  (64 * 1024)
#define PING_PROMPT   L"hi"
#define PING_MODEL    L"haiku"
/* as the probes run Claude Code: without the user's settings or hooks, and keeping no session */
#define PING_ARGS     L" -p " PING_PROMPT L" --model " PING_MODEL L" --setting-sources= --no-session-persistence"
#define PING_LATE     10                /* minutes a ping may follow the reset it is meant for */
#define PING_TIMEOUT  180000            /* a cold start of Claude Code takes a while */
#define RETRY_MAX     3                 /* measurements repeated while there is no network... */
#define RETRY_WAIT    25000             /* ...this long after each... */
#define RETRY_UNTIL   180000            /* ...and none after this: the task is stopped at 10 minutes */
#define LOG_NAME      L"pings.log"
#define LOG_KEEP      (32 * 1024)       /* the log is cut back to its newest part past twice this */
#define LOG_STAMP     17                /* a line's "2026-12-14 10:01 ", before the result */

PingPlan gPing;

/* ------------------------------------------------------------------ the plan */

void hhmm(int m, wchar_t* out, int cap)
{
	m = ((m % DAY_MIN) + DAY_MIN) % DAY_MIN;
	_snwprintf(out, cap, L"%02d:%02d", m / 60, m % 60);
	out[cap - 1] = 0;
}

static int cmpInt(const void* a, const void* b) { return *(const int*)a - *(const int*)b; }

/* Sorted, without repeats, each a minute of the day. */
void pingTidy(PingPlan* p)
{
	int i, n = 0;

	for (i = 0; i < p->n; i++) p->at[i] = ((p->at[i] % DAY_MIN) + DAY_MIN) % DAY_MIN;
	qsort(p->at, (size_t)p->n, sizeof(int), cmpInt);
	for (i = 0; i < p->n; i++)
		if (!n || p->at[i] != p->at[n - 1]) p->at[n++] = p->at[i];
	p->n = n;
}

/* Minutes of [a, b) that fall inside the working hours of any day. */
static int workOverlap(const PingPlan* p, int a, int b)
{
	int day, sum = 0;

	for (day = -1; day <= 1; day++)
	{
		int lo = p->workFrom + day * DAY_MIN, hi = p->workTo + day * DAY_MIN;
		int s = a > lo ? a : lo, e = b < hi ? b : hi;
		if (e > s) sum += e - s;
	}
	return sum;
}

/* A day like any other, minute by minute: a ping, or the user's own first message at any time
 * of the working hours, opens a window when none is open; Claude counts a window from the minute
 * of the message that opens it. The day before is followed first, since one of its windows
 * may still be open after midnight; a ping a few minutes after the user's message counts as
 * the one that opens the window. Returns the number of today's windows; win[k].ping is the
 * ping that opens it, -1 for the user's own message, and opens[i] (when given) the window ping
 * i opens, or -1 when it finds one already open. withPings 0 shows the day without them. */
int pingWindows(const PingPlan* p, int withPings, PingWindow* win, int cap, int* opens)
{
	int t, i, n = 0, openUntil = INT_MIN;

	if (opens) for (i = 0; i < p->n; i++) opens[i] = -1;
	for (t = -DAY_MIN; t < DAY_MIN; t++)
	{
		int m = t < 0 ? t + DAY_MIN : t, ping = -1, start;
		if (withPings)
			for (i = 0; i < p->n; i++) if (p->at[i] == m) ping = i;
		if (ping < 0 && !(m >= p->workFrom && m < p->workTo)) continue;
		if (t < openUntil) continue;
		start = t;
		openUntil = start + WINDOW_MIN;
		/* a ping a few minutes later opens nearly the same window: it is the ping's, which still
		 * opens it on a day the user sends nothing at that time */
		if (ping < 0 && withPings)
			for (i = 0; i < p->n; i++)
				if (p->at[i] > m && p->at[i] <= m + PING_LATE) { ping = i; break; }
		if (t < 0 || n >= cap) continue;
		win[n].start = start;
		win[n].end = start + WINDOW_MIN;
		win[n].ping = ping;
		win[n].work = workOverlap(p, win[n].start, win[n].end);
		if (ping >= 0 && opens) opens[ping] = n;
		n++;
	}
	return n;
}

/* How many fresh limits the working hours see in a day, with the pings or without them. */
int pingFreshLimits(const PingPlan* p, int withPings)
{
	PingWindow w[MAX_WINDOWS];
	int k, n = pingWindows(p, withPings, w, MAX_WINDOWS, NULL), count = 0;

	for (k = 0; k < n; k++) if (w[k].work > 0) count++;
	return count;
}

int pingNext(const PingPlan* p, int weekday, int minute, int* inDays)
{
	int ahead, i;

	if (!p->enabled || !p->n || !p->days) return -1;
	for (ahead = 0; ahead <= 7; ahead++)
	{
		int d = (weekday + ahead) % 7;
		if (!(p->days & (1 << d))) continue;
		for (i = 0; i < p->n; i++)
			if (ahead || p->at[i] > minute) { *inDays = ahead; return p->at[i]; }
	}
	return -1;
}

/* Minutes of [t0, t1), counted from `minute` of `weekday`, that fall in the working hours of a
 * day of the plan. */
static int planWork(const PingPlan* p, int weekday, int minute, int t0, int t1)
{
	int t, sum = 0;

	for (t = t0; t < t1; t++)
	{
		int at = minute + t, m = at % DAY_MIN, d = (weekday + at / DAY_MIN) % 7;
		if ((p->days & (1 << d)) && m >= p->workFrom && m < p->workTo) sum++;
	}
	return sum;
}

/* The windows that open in the day that follows `minute` of `weekday`, with no window open at
 * its start, as pingWindows counts them: a ping of the plan opens one, and so does the user's
 * own first message at any minute of the working hours (here only on the days of the plan);
 * extra adds a ping at the first minute. Returns how many of them reach the working hours. */
static int freshAhead(const PingPlan* p, int weekday, int minute, int extra)
{
	int t, i, openUntil = 0, count = 0;

	for (t = 0; t < DAY_MIN; t++)
	{
		int at = minute + t, m = at % DAY_MIN, d = (weekday + at / DAY_MIN) % 7, opens = 0;
		if (t < openUntil) continue;
		if (p->days & (1 << d))
		{
			for (i = 0; i < p->n; i++) if (p->at[i] == m) opens = 1;
			if (m >= p->workFrom && m < p->workTo) opens = 1;
		}
		if (t == 0 && extra) opens = 1;
		if (!opens) continue;
		openUntil = t + WINDOW_MIN;
		if (planWork(p, weekday, minute, t, openUntil) > 0) count++;
	}
	return count;
}

int pingRetryHelps(const PingPlan* p, int weekday, int minute)
{
	if (!p->enabled || !p->n || !p->days) return 0;
	return freshAhead(p, weekday, minute, 1) > freshAhead(p, weekday, minute, 0);
}

void pingBadge(wchar_t* out, int cap)
{
	SYSTEMTIME st;
	wchar_t when[32], at[8];
	int days, weekday, m;

	GetLocalTime(&st);
	weekday = (st.wDayOfWeek + 6) % 7;
	m = pingNext(&gPing, weekday, st.wHour * 60 + st.wMinute, &days);
	if (m < 0) { lstrcpynW(out, T(S_PING_BADGE_OFF), cap); return; }
	hhmm(m, at, 8);
	if (days) _snwprintf(when, 32, L"%ls %ls", T(S_DAY_MON + (weekday + days) % 7), at);
	else lstrcpynW(when, at, 32);
	when[31] = 0;
	_snwprintf(out, cap, T(S_PING_BADGE), when);
	out[cap - 1] = 0;
}

/* The pings that make the most of the working hours: the first window ends one hour into
 * them, and each next ping follows the reset by a minute or more (the clocks of the computer
 * and of Claude need not agree to the second). */
void pingSuggest(PingPlan* p)
{
	int t = p->workFrom - p->workFrom % 60 + 60 - WINDOW_MIN, k = 0;

	p->n = 0;
	while (p->n < MAX_PINGS && (p->n == 0 || t < p->workTo))
	{
		p->at[p->n++] = t + (k ? 2 * k - 1 : 0);
		t += WINDOW_MIN;
		k++;
	}
	pingTidy(p);
}

static void appendW(wchar_t* out, size_t cap, const wchar_t* s)
{
	size_t len = wcslen(out);
	if (len + 1 < cap) { lstrcpynW(out + len, s, (int)(cap - len)); }
}

void pingLoad(void)
{
	wchar_t times[128], *s, *e;

	ZeroMemory(&gPing, sizeof(gPing));
	gPing.enabled = iniInt(SEC_GENERAL, L"Pings", 0) != 0;
	gPing.days = iniInt(SEC_GENERAL, L"PingDays", WORKDAYS) & EVERY_DAY;
	gPing.workFrom = clampInt(iniInt(SEC_GENERAL, L"WorkFrom", 9 * 60), 0, DAY_MIN - 15);
	gPing.workTo = clampInt(iniInt(SEC_GENERAL, L"WorkTo", 18 * 60), gPing.workFrom + 15, DAY_MIN);
	iniStr(SEC_GENERAL, L"PingTimes", times, 128);
	for (s = times; *s && gPing.n < MAX_PINGS; s = e)
	{
		int h, m;
		while (*s == L' ' || *s == L',') s++;
		if (swscanf(s, L"%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) gPing.at[gPing.n++] = h * 60 + m;
		for (e = s; *e && *e != L' ' && *e != L','; e++) {}
		if (e == s) break;
	}
	pingTidy(&gPing);
}

void pingSave(void)
{
	wchar_t times[128] = L"", at[8];
	int i;

	for (i = 0; i < gPing.n; i++)
	{
		hhmm(gPing.at[i], at, 8);
		if (i) appendW(times, 128, L" ");
		appendW(times, 128, at);
	}
	iniSetInt(SEC_GENERAL, L"Pings", gPing.enabled);
	iniSetInt(SEC_GENERAL, L"PingDays", gPing.days);
	iniSetInt(SEC_GENERAL, L"WorkFrom", gPing.workFrom);
	iniSetInt(SEC_GENERAL, L"WorkTo", gPing.workTo);
	iniSetStr(SEC_GENERAL, L"PingTimes", times);
}

/* ------------------------------------------------------------------ the task */

/* A path as XML text. */
static void appendXmlPath(wchar_t* out, size_t cap, const wchar_t* s)
{
	for (; *s; s++)
	{
		wchar_t one[2] = { *s, 0 };
		appendW(out, cap, *s == L'&' ? L"&amp;" : *s == L'<' ? L"&lt;" : *s == L'>' ? L"&gt;" : one);
	}
}

/* The definition of the task, as the Task Scheduler reads it: one weekly trigger per time, or,
 * with once, a single trigger at that time that the Task Scheduler deletes when it has passed.
 * It runs only while the user is signed in (registering it any other way needs an
 * administrator), wakes the computer from sleep when Windows allows it, and does not run
 * late: a ping long after its time would open the window at the wrong hour. */
static void taskXml(const wchar_t* exe, time_t once, wchar_t* x, size_t cap)
{
	static const wchar_t* dayTag[7] = { L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday", L"Sunday" };
	SYSTEMTIME st;
	wchar_t part[160], at[8];
	int i, d;

	GetLocalTime(&st);
	x[0] = 0;
	appendW(x, cap, L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
	                L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
	                L"<RegistrationInfo><Description>Faro: session pings, as chosen in its Settings.</Description></RegistrationInfo>\r\n"
	                L"<Triggers>\r\n");
	if (once)
	{
		time_t end = once + PING_LATE * 60;
		struct tm a, b, *t;
		t = localtime(&once);
		if (t) a = *t; else ZeroMemory(&a, sizeof(a));
		t = localtime(&end);
		if (t) b = *t; else ZeroMemory(&b, sizeof(b));
		_snwprintf(part, 160, L"<TimeTrigger><StartBoundary>%04d-%02d-%02dT%02d:%02d:00</StartBoundary>",
		           a.tm_year + 1900, a.tm_mon + 1, a.tm_mday, a.tm_hour, a.tm_min);
		part[159] = 0;
		appendW(x, cap, part);
		_snwprintf(part, 160, L"<EndBoundary>%04d-%02d-%02dT%02d:%02d:00</EndBoundary><Enabled>true</Enabled></TimeTrigger>\r\n",
		           b.tm_year + 1900, b.tm_mon + 1, b.tm_mday, b.tm_hour, b.tm_min);
		part[159] = 0;
		appendW(x, cap, part);
	}
	for (i = 0; !once && i < gPing.n; i++)
	{
		hhmm(gPing.at[i], at, 8);
		_snwprintf(part, 160, L"<CalendarTrigger><StartBoundary>%04d-%02d-%02dT%ls:00</StartBoundary><Enabled>true</Enabled>"
		           L"<ScheduleByWeek><DaysOfWeek>", st.wYear, st.wMonth, st.wDay, at);
		part[159] = 0;
		appendW(x, cap, part);
		for (d = 0; d < 7; d++)
			if (gPing.days & (1 << d)) { _snwprintf(part, 160, L"<%ls />", dayTag[d]); part[159] = 0; appendW(x, cap, part); }
		appendW(x, cap, L"</DaysOfWeek><WeeksInterval>1</WeeksInterval></ScheduleByWeek></CalendarTrigger>\r\n");
	}
	appendW(x, cap, L"</Triggers>\r\n"
	                L"<Principals><Principal id=\"Author\"><LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>\r\n"
	                L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
	                L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
	                L"<StartWhenAvailable>false</StartWhenAvailable><Enabled>true</Enabled><WakeToRun>true</WakeToRun>"
	                L"<ExecutionTimeLimit>PT10M</ExecutionTimeLimit>");
	if (once) appendW(x, cap, L"<DeleteExpiredTaskAfter>PT0S</DeleteExpiredTaskAfter>");
	appendW(x, cap, L"</Settings>\r\n"
	                L"<Actions Context=\"Author\"><Exec><Command>");
	appendXmlPath(x, cap, exe);
	appendW(x, cap, L"</Command><Arguments>/ping</Arguments></Exec></Actions>\r\n</Task>\r\n");
}

/* The name of a user's task: all the users of a computer share one folder of the Task Scheduler,
 * so each has a task of their own. What a name cannot hold becomes an underscore. */
void pingTaskName(const wchar_t* user, wchar_t* out, int cap)
{
	wchar_t* p;

	_snwprintf(out, (size_t)cap, TASK_NAME TASK_USER L"%ls", user);
	out[cap - 1] = 0;
	for (p = out; *p; p++)
		if (*p < L' ' || wcschr(TASK_BAD, *p)) *p = L'_';
	if (p[-1] == L'.' || p[-1] == L' ') p[-1] = L'_';      /* Windows drops them at the end of a file name */
}

static void myTask(wchar_t out[TASK_CAP])
{
	wchar_t user[UNLEN + 1];
	DWORD n = UNLEN + 1;

	if (!GetUserNameW(user, &n)) user[0] = 0;
	pingTaskName(user, out, TASK_CAP - 8);
}

static void myOnceTask(wchar_t out[TASK_CAP])
{
	myTask(out);
	wcscat(out, TASK_ONCE);
}

/* schtasks.exe with one task: what to do with it, its name and the other options. What it printed
 * goes to out; returns its exit code (0: done). */
static int schtasks(const wchar_t* verb, const wchar_t* task, const wchar_t* options, char* out, size_t cap)
{
	enum { CMD_CAP = MAX_PATH * 2 + TASK_CAP + 64 };
	wchar_t sys[MAX_PATH], cmd[CMD_CAP];

	if (!GetSystemDirectoryW(sys, MAX_PATH)) return -1;
	_snwprintf(cmd, CMD_CAP, L"\"%ls\\schtasks.exe\" /%ls /TN \"%ls\"%ls", sys, verb, task, options);
	cmd[CMD_CAP - 1] = 0;
	return runQuiet(cmd, NULL, 30000, out, cap);
}

/* "<UserId>S-1-5-...</UserId>" of the user running Faro, as a task's definition names its owner. */
static int myUserId(char* out, size_t cap)
{
	union { TOKEN_USER user; BYTE room[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]; } t;
	HANDLE token;
	DWORD n;
	char* sid = NULL;
	int ok;

	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return 0;
	ok = GetTokenInformation(token, TokenUser, &t, sizeof(t), &n) && ConvertSidToStringSidA(t.user.User.Sid, &sid);
	CloseHandle(token);
	if (!ok) return 0;
	_snprintf(out, cap, "<UserId>%s</UserId>", sid);
	out[cap - 1] = 0;
	LocalFree(sid);
	return 1;
}

/* Removes the task earlier versions made, TASK_NAME with no user, when it is this user's: with the
 * task of this user's own beside it, every ping would run twice. Another user's stays. */
static void removeSharedTask(void)
{
	char me[256], *xml;                 /* a SID is at most 184 characters long as text */

	if (!myUserId(me, sizeof(me))) return;
	xml = (char*)malloc(TASK_XML_CAP);
	if (!xml) return;
	if (schtasks(L"Query", TASK_NAME, L" /XML", xml, TASK_XML_CAP) == 0 && strstr(xml, me))
		schtasks(L"Delete", TASK_NAME, L" /F", xml, TASK_XML_CAP);
	free(xml);
}

/* Registers a task from the plan, or the one extra ping at once. Returns 0 when Windows accepted it. */
static int registerTask(const wchar_t* task, time_t once)
{
	wchar_t exe[MAX_PATH], dir[MAX_PATH], file[MAX_PATH], options[MAX_PATH + 16];
	wchar_t* x;
	char out[512];
	HANDLE h;
	DWORD n, wrote;
	int code;

	if (GetModuleFileNameW(NULL, exe, MAX_PATH) >= MAX_PATH) return -1;
	n = GetTempPathW(MAX_PATH, dir);
	if (!n || n + 20 >= MAX_PATH) return -1;
	_snwprintf(file, MAX_PATH, once ? L"%lsfaro-ping-once.xml" : L"%lsfaro-pings.xml", dir);
	file[MAX_PATH - 1] = 0;
	x = (wchar_t*)malloc(16384 * sizeof(wchar_t));
	if (!x) return -1;
	x[0] = 0xFEFF;                      /* the Task Scheduler wants UTF-16 with its mark */
	taskXml(exe, once, x + 1, 16383);
	h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
	if (h == INVALID_HANDLE_VALUE) { free(x); return -1; }
	WriteFile(h, x, (DWORD)(wcslen(x) * sizeof(wchar_t)), &wrote, NULL);
	CloseHandle(h);
	free(x);
	_snwprintf(options, MAX_PATH + 16, L" /XML \"%ls\" /F", file);
	options[MAX_PATH + 15] = 0;
	code = schtasks(L"Create", task, options, out, sizeof(out));
	DeleteFileW(file);
	return code;
}

void pingDropRetry(void)
{
	wchar_t task[TASK_CAP];
	char out[512];

	if (gDemo) return;
	myOnceTask(task);
	schtasks(L"Delete", task, L" /F", out, sizeof(out));
}

/* The task follows the plan: made again from it, or removed when nothing is to be sent.
 * Returns 0 when Windows accepted it. */
int pingApply(void)
{
	wchar_t task[TASK_CAP];
	char out[512];
	int code;

	if (gDemo) return 0;
	myTask(task);
	if (!gPing.enabled || !gPing.n || !gPing.days)
	{
		schtasks(L"Delete", task, L" /F", out, sizeof(out));
		pingDropRetry();
		removeSharedTask();
		return 0;
	}
	code = registerTask(task, 0);
	if (code == 0) removeSharedTask();
	return code;
}

int pingTaskExists(void)
{
	wchar_t task[TASK_CAP];
	char out[512];

	if (gDemo) return gPing.enabled;   /* the pictures of the guide show a plan in place */
	myTask(task);
	return schtasks(L"Query", task, L"", out, sizeof(out)) == 0;
}

/* ------------------------------------------------------------------ the log */

static void logPath(wchar_t* out)
{
	wchar_t* slash;

	lstrcpynW(out, gIni, MAX_PATH);
	slash = wcsrchr(out, L'\\');
	if (slash && (size_t)(slash - out) + 12 < MAX_PATH) wcscpy(slash + 1, LOG_NAME);
}

/* One line per ping: "2026-12-14 10:01 sent", "... open 15:00" (a window was already open
 * until then), "... open 08:10 retry 08:11" (and one more ping was left for 08:11) or
 * "... failed <reason>". */
static void logLine(const char* what)
{
	wchar_t path[MAX_PATH];
	SYSTEMTIME st;
	char line[300];
	FILE* f;
	long size;

	logPath(path);
	GetLocalTime(&st);
	_snprintf(line, 300, "%04d-%02d-%02d %02d:%02d %s\r\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, what);
	line[299] = 0;
	f = _wfopen(path, L"ab");
	if (!f) return;
	fputs(line, f);
	size = ftell(f);
	fclose(f);
	if (size > 2 * LOG_KEEP)
	{
		/* keep the newest part, from the start of a line */
		char* buf = (char*)malloc((size_t)size + 1);
		f = buf ? _wfopen(path, L"rb") : NULL;
		if (f)
		{
			size_t n = fread(buf, 1, (size_t)size, f);
			char* from = buf + (n > LOG_KEEP ? n - LOG_KEEP : 0);
			fclose(f);
			buf[n] = 0;
			while (*from && *from != '\n') from++;
			if (*from) from++;
			if ((f = _wfopen(path, L"wb")) != NULL) { fputs(from, f); fclose(f); }
		}
		free(buf);
	}
}

/* The last line of the log, as the Settings show it; 0 when no ping has run yet. retry gets the
 * time of the extra ping an open window left, or stays empty. */
int pingLastLine(wchar_t* when, int whenCap, int* what, wchar_t* detail, int detailCap, wchar_t* retry, int retryCap)
{
	wchar_t path[MAX_PATH];
	char buf[4096], *line = NULL, *p;
	FILE* f;
	size_t n;
	long size;

	logPath(path);
	if ((f = _wfopen(path, L"rb")) == NULL) return 0;
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, size > (long)sizeof(buf) - 1 ? size - (long)sizeof(buf) + 1 : 0, SEEK_SET);
	n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = 0;
	for (p = buf; *p; p++)
		if ((p == buf || p[-1] == '\n') && strlen(p) > LOG_STAMP) line = p;
	if (!line) return 0;
	if ((p = strpbrk(line, "\r\n")) != NULL) *p = 0;
	MultiByteToWideChar(CP_UTF8, 0, line, LOG_STAMP - 1, when, whenCap);
	when[whenCap < LOG_STAMP ? whenCap - 1 : LOG_STAMP - 1] = 0;
	p = line + LOG_STAMP;
	*what = !strncmp(p, "sent", 4) ? PING_SENT : !strncmp(p, "open", 4) ? PING_OPEN : PING_FAILED;
	p = strchr(p, ' ');
	detail[0] = 0;
	retry[0] = 0;
	if (p && *what == PING_OPEN)
	{
		char* r = strstr(p + 1, " retry ");
		if (r) { MultiByteToWideChar(CP_UTF8, 0, r + 7, -1, retry, retryCap); *r = 0; }
	}
	if (p) MultiByteToWideChar(CP_UTF8, 0, p + 1, -1, detail, detailCap);
	detail[detailCap - 1] = 0;
	retry[retryCap - 1] = 0;
	return 1;
}

/* ------------------------------------------------------------------ faro.exe /ping */

/* Claude Code of this user: the native install first, then whatever the PATH finds. */
static int findClaude(wchar_t* out)
{
	wchar_t* part;
	DWORD n = GetEnvironmentVariableW(L"USERPROFILE", out, MAX_PATH);

	if (n && n + 24 < MAX_PATH)
	{
		wcscat(out, L"\\.local\\bin\\claude.exe");
		if (GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES) return 1;
	}
	if (SearchPathW(NULL, L"claude.exe", NULL, MAX_PATH, out, &part)) return 1;
	if (SearchPathW(NULL, L"claude.cmd", NULL, MAX_PATH, out, &part)) return 2;
	return 0;
}

/* This computer measured for a ping. Woken from sleep by the task, it may have no network yet:
 * the measurement is repeated for a while, also when the sign-in could not be renewed, which is
 * how the lack of a network shows when the access token has run out meanwhile. */
static void measureForPing(ProbeResult* r)
{
	Source me;
	ULONGLONG start = GetTickCount64();
	int tries;

	ZeroMemory(&me, sizeof(me));
	me.kind = KIND_LOCAL;
	for (tries = 0;; tries++)
	{
		ZeroMemory(r, sizeof(*r));
		probeMeasure(&me, r);
		if (r->ok || (r->errCode != ERR_NET && r->errCode != ERR_EXPIRED)) return;
		if (tries == RETRY_MAX || GetTickCount64() - start > RETRY_UNTIL) return;
		Sleep(RETRY_WAIT);
	}
}

/* Run by the task: measures this computer, and sends the message only when no window is open. */
int runPing(void)
{
	ProbeResult r;
	wchar_t claude[MAX_PATH], cmd[MAX_PATH * 2 + 128], sys[MAX_PATH], home[MAX_PATH];
	char out[2048], what[300];
	int kind, code;
	DWORD n;

	measureForPing(&r);
	if (r.ok && r.hasS5h && r.s5hReset > (long long)time(NULL) + 60)
	{
		struct tm* lt;
		time_t until = (time_t)r.s5hReset + 1;  /* the reset is reported a fraction before the minute */
		time_t again;
		int h = 0, m = 0;
		lt = localtime(&until);
		if (lt) { h = lt->tm_hour; m = lt->tm_min; }
		_snprintf(what, 300, "open %02d:%02d", h, m);
		/* the extra ping, at the start of the minute after the reset */
		again = until - (lt ? lt->tm_sec : 0) + 60;
		lt = localtime(&again);
		if (lt && pingRetryHelps(&gPing, (lt->tm_wday + 6) % 7, lt->tm_hour * 60 + lt->tm_min))
		{
			wchar_t task[TASK_CAP];
			int rh = lt->tm_hour, rm = lt->tm_min;
			myOnceTask(task);
			if (registerTask(task, again) == 0)
				_snprintf(what, 300, "open %02d:%02d retry %02d:%02d", h, m, rh, rm);
		}
		what[299] = 0;
		logLine(what);
		return 0;
	}
	kind = findClaude(claude);
	if (!kind) { logLine("failed NOCLAUDE"); return 1; }
	if (kind == 2 && GetSystemDirectoryW(sys, MAX_PATH))
		_snwprintf(cmd, MAX_PATH * 2 + 128, L"\"%ls\\cmd.exe\" /c \"\"%ls\"" PING_ARGS L"\"", sys, claude);
	else
		_snwprintf(cmd, MAX_PATH * 2 + 128, L"\"%ls\"" PING_ARGS, claude);
	cmd[MAX_PATH * 2 + 127] = 0;
	/* in the user's own folder: a task starts in the one of the system */
	n = GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH);
	code = runQuiet(cmd, n && n < MAX_PATH ? home : NULL, PING_TIMEOUT, out, sizeof(out));
	if (code == 0) logLine("sent");
	else
	{
		char* e;
		for (e = out; *e; e++) if (*e == '\r' || *e == '\n') *e = ' ';
		_snprintf(what, 300, "failed %s", code == -2 ? "TIMEOUT" : code == -1 ? "START" : out[0] ? out : "EXIT");
		what[299] = 0;
		logLine(what);
	}
	return code != 0;
}
