/**
  selftest.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  faro.exe /selftest <log>: known answers for the parts that need no network and no window
  (reading what the probes print, times, plan names, names allowed on an ssh command line,
  the session pings, the place of the widget, starting with Windows, the update checks).
  tools/audit_sources.py checks the string table. Exit code = the number of failures.
**/

#include "faro.h"
#include "update.h"

#define PS_LINE_CHECK 8001

static int gFails;

void expect(FILE* log, int ok, const char* what)
{
	if (!ok) gFails++;
	fprintf(log, "%-4s %s\r\n", ok ? "ok" : "BAD", what);
}

static void probeAnswers(FILE* log)
{
	ProbeResult r;
	wchar_t w[48];

	ZeroMemory(&r, sizeof(r));
	expect(log, parseProbeLine("{\"ok\":true,\"plan\":\"max\",\"tier\":\"default_claude_max_5x\","
	                           "\"login_ends\":1799409560,\"s5h\":2.0,\"s5h_reset\":\"2026-12-14T00:59:59.927482+00:00\","
	                           "\"week\":39.0,\"week_reset\":\"2026-12-14T23:59:59.927536+00:00\"}", &r) && r.ok,
	       "probe line: a good answer");
	expect(log, r.hasS5h && r.s5h == 2.0 && r.hasWeek && r.week == 39.0, "probe line: both percentages");
	expect(log, r.s5hReset == 1797209999LL && r.weekReset == 1797292799LL, "probe line: reset times in Unix time");
	expect(log, r.loginEnds == 1799409560LL && !wcscmp(r.plan, L"Max 5x"), "probe line: sign-in end and plan");
	expect(log, r.nModels == 0, "probe line: no model limits");

	ZeroMemory(&r, sizeof(r));
	expect(log, parseProbeLine("{\"ok\":true,\"week\":4.0,\"m1_name\":\"Fable\",\"m1\":12.5,"
	                           "\"m1_reset\":\"2026-12-20T12:00:00+00:00\",\"m2_name\":\"Opus\",\"m2\":3}", &r) &&
	            r.nModels == 2 && !wcscmp(r.model[0].name, L"Fable") && r.model[0].pct == 12.5 &&
	            r.model[0].reset == parseIsoTime("2026-12-20T12:00:00Z") && !wcscmp(r.model[1].name, L"Opus") &&
	            r.model[1].pct == 3, "probe line: two model limits");

	ZeroMemory(&r, sizeof(r));
	expect(log, parseProbeLine("{\"ok\":true,\"plan\":\"max\",\"week\":4.0,\"week_reset\":\"2026-12-20T11:59:59+00:00\"}", &r)
	            && r.ok && !r.hasS5h && r.hasWeek, "probe line: no 5-hour session open");

	ZeroMemory(&r, sizeof(r));
	expect(log, parseProbeLine("{\"ok\":false,\"error\":\"NOLOGIN\"}", &r) && !r.ok && r.errCode == ERR_NOLOGIN,
	       "probe line: not signed in");
	ZeroMemory(&r, sizeof(r));
	expect(log, parseProbeLine("{\"ok\": false, \"error\": \"NET timed out\"}", &r) && r.errCode == ERR_NET &&
	            !wcscmp(r.errText, L"NET timed out"), "probe line: network error, spaces after the colons");
	expect(log, !r.off && !r.measuredAt, "probe line: a plain answer is of a computer that is on, taken now");
	ZeroMemory(&r, sizeof(r));
	expect(log, parseProbeLine("{\"ok\":true,\"week\":15,\"measured\":1798012291,\"off\":true}", &r) && r.ok && r.off &&
	            r.measuredAt == 1798012291LL, "probe line: numbers kept for a computer that is switched off");
	ZeroMemory(&r, sizeof(r));
	expect(log, !parseProbeLine("not json", &r), "probe line: anything else is not an answer");

	expect(log, parseIsoTime("1970-01-01T00:00:00Z") == 0, "time: the epoch");
	expect(log, parseIsoTime("2026-12-14T09:00:00+09:00") == parseIsoTime("2026-12-14T00:00:00+00:00"), "time: an offset");
	expect(log, parseIsoTime("2024-02-29T12:00:00.5-03:00") == 1709218800LL, "time: a leap day, fractions and a negative offset");
	expect(log, parseIsoTime("2026-13-01T00:00:00Z") == 0 && parseIsoTime("") == 0, "time: nonsense is 0");

	planLabel("team", "default_claude_max_5x", w, 48);
	expect(log, !wcscmp(w, L"Team 5x"), "plan: Team 5x");
	planLabel("max", "default_claude_max_20x", w, 48);
	expect(log, !wcscmp(w, L"Max 20x"), "plan: Max 20x");
	planLabel("pro", "default_claude_ai", w, 48);
	expect(log, !wcscmp(w, L"Pro"), "plan: Pro, no multiplier");

	expect(log, detectOs("Linux\n") == OS_POSIX && detectOs("Darwin\r\n") == OS_POSIX, "system: Linux and macOS");
	expect(log, detectOs("\r\nMicrosoft Windows [Version 10.0.26100.4652]\r\n") == OS_WINDOWS, "system: Windows");
	expect(log, detectOs("Windows_NT\r\n") == OS_WINDOWS, "system: Windows, asked through PowerShell");
	expect(log, detectOs("") == OS_AUTO, "system: no answer");

	expect(log, sshNameValid(L"build-server.local", 0) && sshNameValid(L"192.0.2.21", 0) &&
	            sshNameValid(L"fe80::1%eth0", 0), "ssh names: host names and addresses");
	expect(log, !sshNameValid(L"-oProxyCommand=x", 0) && !sshNameValid(L"a b", 0) && !sshNameValid(L"a;b", 0) &&
	            !sshNameValid(L"", 0) && sshNameValid(L"", 1), "ssh names: options, spaces and separators are refused");

	{
		static char big[3100];
		const char* script = "# note\r\n\r\n  $a = 1\r\n\t# more\r\nb\n";
		wchar_t line[PS_LINE_CHECK];
		expect(log, psCommandLine(script, strlen(script), line, PS_LINE_CHECK) &&
		            !wcscmp(line, L"powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand "
		                          L"IAAgACQAYQAgAD0AIAAxAAoAYgA="), "probe line: the Windows probe, without comments, in UTF-16 and base64");
		memset(big, 'a', sizeof(big));
		expect(log, !psCommandLine(big, sizeof(big), line, PS_LINE_CHECK) && !psCommandLine(script, strlen(script), line, 40),
		       "probe line: a probe that does not fit goes on standard input");
	}
}

static void pingAnswers(FILE* log)
{
	PingPlan p;
	PingWindow w[MAX_WINDOWS];
	int opens[MAX_PINGS], n;

	ZeroMemory(&p, sizeof(p));
	p.workFrom = 9 * 60;
	p.workTo = 18 * 60;
	pingSuggest(&p);
	expect(log, p.n == 3 && p.at[0] == 5 * 60 && p.at[1] == 10 * 60 + 1 && p.at[2] == 15 * 60 + 3,
	       "pings: suggested for 9 to 18 at 05:00, 10:01 and 15:03");
	n = pingWindows(&p, 1, w, MAX_WINDOWS, opens);
	expect(log, n == 3 && w[0].start == 300 && w[1].start == 600 && w[2].start == 900 && w[2].end == 1200 &&
	            opens[0] == 0 && opens[1] == 1 && opens[2] == 2, "pings: each opens its window");
	expect(log, w[0].work == 60 && w[1].work == 300 && w[2].work == 180, "pings: the minutes of each window in the working hours");
	expect(log, pingFreshLimits(&p, 1) == 3 && pingFreshLimits(&p, 0) == 2, "pings: three fresh limits instead of two");

	p.enabled = 1;
	p.days = WORKDAYS;
	expect(log, pingRetryHelps(&p, 4, 6 * 60 + 1), "pings: a window that ends at 06:00 leaves one more ping, for three fresh limits");
	expect(log, !pingRetryHelps(&p, 4, 8 * 60 + 11), "pings: one that ends at 08:10 leaves none, the day has two fresh limits either way");
	expect(log, !pingRetryHelps(&p, 0, 4 * 60 + 1), "pings: one that ends at 04:00 leaves none, the ping of 05:00 is still ahead");
	expect(log, !pingRetryHelps(&p, 5, 6 * 60 + 1), "pings: none on a day out of the plan");
	p.enabled = 0;
	expect(log, !pingRetryHelps(&p, 4, 6 * 60 + 1), "pings: none when they are off");

	{
		int days = -1, m;
		p.enabled = 1;
		p.days = WORKDAYS;
		m = pingNext(&p, 0, 9 * 60, &days);
		expect(log, m == 601 && days == 0, "pings: the next one, later today");
		m = pingNext(&p, 4, 16 * 60, &days);
		expect(log, m == 300 && days == 3, "pings: after Friday's last one, Monday's first");
		m = pingNext(&p, 5, 3 * 60, &days);
		expect(log, m == 300 && days == 2, "pings: none on Saturday, so Monday's");
		p.enabled = 0;
		expect(log, pingNext(&p, 0, 0, &days) == -1, "pings: none when they are off");
	}

	p.n = 1;
	p.at[0] = 5 * 60 + 20;
	n = pingWindows(&p, 1, w, MAX_WINDOWS, opens);
	expect(log, n == 3 && w[0].start == 320 && w[0].end == 620 && w[1].start == 620 && w[2].start == 920 &&
	            opens[0] == 0, "pings: a window counts from the minute that opens it, not from the full hour");

	p.n = 2;
	p.at[0] = 5 * 60;
	p.at[1] = 7 * 60;
	pingWindows(&p, 1, w, MAX_WINDOWS, opens);
	expect(log, opens[0] == 0 && opens[1] == -1, "pings: one inside an open window sends nothing");

	p.at[0] = 60;
	p.at[1] = 22 * 60 + 30;
	pingWindows(&p, 1, w, MAX_WINDOWS, opens);
	expect(log, opens[0] == -1 && opens[1] >= 0, "pings: the window of the evening before is still open after midnight");

	p.n = 3;
	p.at[0] = 10 * 60 + 30;
	p.at[1] = 10 * 60 + 30;
	p.at[2] = 25 * 60;
	pingTidy(&p);
	expect(log, p.n == 2 && p.at[0] == 60 && p.at[1] == 630, "pings: sorted, without repeats, within the day");

	{
		wchar_t t[64], cut[24];
		pingTaskName(L"user", t, 64);
		expect(log, !wcscmp(t, L"Faro session pings - user"), "pings: the task has the name of its user");
		pingTaskName(L"a\\b/c:d*e?f\"g<h>i|j\tk.", t, 64);
		expect(log, !wcscmp(t, L"Faro session pings - a_b_c_d_e_f_g_h_i_j_k_"), "pings: what a task name cannot hold is replaced");
		pingTaskName(L"", t, 64);
		expect(log, !wcscmp(t, L"Faro session pings -_"), "pings: without the name of the user, the task is not the shared one");
		pingTaskName(L"a long name", cut, 24);
		expect(log, !wcscmp(cut, L"Faro session pings - a_"), "pings: a name that does not fit is cut");
	}
}

static void placeAnswers(FILE* log)
{
	RECT second = { 1920, 0, 3840, 1040 }, left = { -1280, 200, 0, 1184 }, narrow = { 100, 50, 500, 350 };
	POINT a = cornerPosition(&second, 1.0f), b = cornerPosition(&second, 2.0f);
	POINT c = cornerPosition(&left, 1.5f), d = cornerPosition(&narrow, 1.0f);

	expect(log, a.x == 3360 && a.y == 40 && b.x == 2880 && b.y == 40, "position: the top right corner of a second screen, at its scale");
	expect(log, c.x == -720 && c.y == 240, "position: a screen to the left of the main one");
	expect(log, d.x == 100 && d.y == 90, "position: never past the left edge of a narrow screen");

	expect(log, autoStartChange(1, 0, 0) == 1 && autoStartChange(1, 0, 1) == 1 && autoStartChange(0, 0, 1) == -1,
	       "start with Windows: an installed copy follows its setting");
	expect(log, autoStartChange(1, 1, 0) == 0 && autoStartChange(0, 1, 0) == 0 && autoStartChange(1, 1, 1) == -1,
	       "start with Windows: a portable copy is never added, and removes only its own entry");
}

/* One border or corner dragged on a 1000 x 800 work area, for a window of 400 x 300 to 900 x 700. */
static int sized(int edge, int l, int t, int r, int b, int el, int et, int er, int eb)
{
	RECT rc, work = { 0, 0, 1000, 800 };

	SetRect(&rc, l, t, r, b);
	layoutClampSizing(edge, &rc, &work, 400, 300, 900, 700);
	return rc.left == el && rc.top == et && rc.right == er && rc.bottom == eb;
}

static void sizingAnswers(FILE* log)
{
	RECT rc, small = { 0, 0, 300, 200 };

	expect(log, sized(WMSZ_LEFT, -50, 100, 500, 500, 0, 100, 500, 500) && sized(WMSZ_LEFT, -900, 0, 950, 500, 50, 0, 950, 500) && sized(WMSZ_LEFT, 300, 100, 500, 500, 100, 100, 500, 500),
	       "sizing: left border stops at the screen, the smallest and the largest width");
	expect(log, sized(WMSZ_RIGHT, 50, 100, 1200, 500, 50, 100, 950, 500) && sized(WMSZ_RIGHT, 100, 100, 200, 500, 100, 100, 500, 500),
	       "sizing: right border");
	expect(log, sized(WMSZ_TOP, 100, -20, 500, 500, 100, 0, 500, 500) && sized(WMSZ_TOP, 100, -20, 500, 750, 100, 50, 500, 750) && sized(WMSZ_TOP, 100, 400, 500, 500, 100, 200, 500, 500),
	       "sizing: top border");
	expect(log, sized(WMSZ_BOTTOM, 100, 50, 500, 900, 100, 50, 500, 750) && sized(WMSZ_BOTTOM, 100, 100, 500, 150, 100, 100, 500, 400),
	       "sizing: bottom border");
	expect(log, sized(WMSZ_TOPLEFT, -10, -10, 500, 500, 0, 0, 500, 500) && sized(WMSZ_TOPLEFT, -10, -10, 950, 750, 50, 50, 950, 750) && sized(WMSZ_TOPLEFT, 450, 450, 500, 500, 100, 200, 500, 500),
	       "sizing: top left corner");
	expect(log, sized(WMSZ_TOPRIGHT, 50, -10, 1100, 750, 50, 50, 950, 750) && sized(WMSZ_TOPRIGHT, 100, 450, 150, 500, 100, 200, 500, 500),
	       "sizing: top right corner");
	expect(log, sized(WMSZ_BOTTOMLEFT, -10, 50, 950, 900, 50, 50, 950, 750) && sized(WMSZ_BOTTOMLEFT, 450, 100, 500, 150, 100, 100, 500, 400),
	       "sizing: bottom left corner");
	expect(log, sized(WMSZ_BOTTOMRIGHT, 50, 50, 1100, 900, 50, 50, 950, 750) && sized(WMSZ_BOTTOMRIGHT, 100, 100, 150, 150, 100, 100, 500, 400),
	       "sizing: bottom right corner");
	SetRect(&rc, 0, 0, 100, 100);
	layoutClampSizing(WMSZ_BOTTOMRIGHT, &rc, &small, 400, 300, 900, 700);
	expect(log, rc.right == 300 && rc.bottom == 200, "sizing: a screen smaller than the window gives all it has");
}

/* A settings file in ANSI, made beside the log and removed after. */
static void iniAnswers(FILE* log, const wchar_t* logPath)
{
	static const char ansi[] = "[General]\r\nName=user\r\n";
	wchar_t ini[MAX_PATH], bak[MAX_PATH + 16], v[16], *p, *slash = NULL;
	BYTE head[2] = { 0, 0 };
	int converted, again;
	FILE* f;

	lstrcpynW(ini, logPath, MAX_PATH - 24);
	for (p = ini; *p; p++) if (*p == L'\\' || *p == L'/') slash = p;
	lstrcpyW(slash ? slash + 1 : ini, L"faro-selftest.ini");
	_snwprintf(bak, MAX_PATH + 16, L"%ls.ansi.bak", ini);
	bak[MAX_PATH + 15] = 0;
	if ((f = _wfopen(ini, L"wb")) != NULL) { fwrite(ansi, 1, sizeof(ansi) - 1, f); fclose(f); }
	converted = iniUpgrade(ini);
	again = iniUpgrade(ini);
	if ((f = _wfopen(ini, L"rb")) != NULL) { if (fread(head, 1, 2, f) != 2) head[0] = 0; fclose(f); }
	GetPrivateProfileStringW(L"General", L"Name", L"", v, 16, ini);
	expect(log, converted && !again && head[0] == 0xFF && head[1] == 0xFE && !wcscmp(v, L"user"),
	       "settings: a faro.ini in ANSI is turned into UTF-16 once, keeping what it says");
	WritePrivateProfileStringW(L"General", L"Name", L"\u00f1and\u00fa \u65e5\u672c", ini);
	GetPrivateProfileStringW(L"General", L"Name", L"", v, 16, ini);
	expect(log, !wcscmp(v, L"\u00f1and\u00fa \u65e5\u672c") && GetFileAttributesW(bak) != INVALID_FILE_ATTRIBUTES,
	       "settings: after it any character is kept, and the file as it was stays beside it");
	DeleteFileW(ini);
	DeleteFileW(bak);
}

int runSelfTest(const wchar_t* logPath)
{
	FILE* log = _wfopen(logPath, L"wb");

	if (!log) return 1;
	gFails = 0;
	probeAnswers(log);
	pingAnswers(log);
	placeAnswers(log);
	sizingAnswers(log);
	iniAnswers(log, logPath);
	upd_selftest(log);
	fprintf(log, "%s: %d failure(s)\r\n", gFails ? "FAILED" : "PASSED", gFails);
	fclose(log);
	return gFails;
}
