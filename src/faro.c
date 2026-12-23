/**
  faro.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The program: the widget window, its icon in the notification area, the menu they share,
  measuring every computer on a timer, and the command line. The widget can be dragged
  anywhere; its header has Measure now, Settings, Hide (Faro stays in the notification area)
  and Close (Faro ends).
**/

#include "faro.h"

#include <time.h>

#define UI_STRINGS_TABLE
#include "ui_strings.h"

#define WIDGET_CLASS L"FaroWidget"
#define SINGLE_MUTEX L"Local\\Faro.Widget.1"
#define LOGIN_WARN_SECONDS (3 * 24 * 3600)

Source gSrc[MAX_SOURCES];
Usage gUse[MAX_SOURCES];
int gSrcCount;

HINSTANCE gInst;
HWND hMain;
int gLang = LANG_EN;
int gIntervalMin = 5;
int gAutoStart = 1, gOnTop = 0, gAutoUpdate = 1;
int gEveryScreen = 0;
int gTheme = THEME_NIGHT;
int gOpacity = 0;
int gPalette = PALETTE_THEME;
int gIconColour = ICON_BLUE;

static NOTIFYICONDATAW gTray;
static UINT gTaskbarCreated;
static HWND gTip;
static int gTracking;                   /* TrackMouseEvent asked for WM_MOUSELEAVE */

const wchar_t* T(int id)
{
	if (id < 0 || id >= S_COUNT) return L"";
	return UI_STRINGS[gLang][id] ? UI_STRINGS[gLang][id] : UI_STRINGS[LANG_EN][id];
}

static float scaleOf(HWND w);
static float scale(void) { return scaleOf(hMain); }
static long long now(void) { return (long long)_time64(NULL); }

static const wchar_t* localeName(void)
{
	return gLang == LANG_JP ? L"ja-JP" : gLang == LANG_ES ? L"es-ES" : L"en-US";
}

/* ------------------------------------------------------------------ texts of the widget */

/* A Unix time as local date and time in the interface's language: "Tue 15 09:00", or only
 * "09:00" when the day does not matter. */
static void localWhen(long long t, int withDay, wchar_t* out, int cap)
{
	ULARGE_INTEGER u;
	FILETIME ft;
	SYSTEMTIME utc, loc;
	wchar_t day[48] = L"", hm[16] = L"";

	u.QuadPart = (ULONGLONG)(t + 11644473600LL) * 10000000ULL;
	ft.dwLowDateTime = u.LowPart;
	ft.dwHighDateTime = u.HighPart;
	if (!FileTimeToSystemTime(&ft, &utc) || !SystemTimeToTzSpecificLocalTime(NULL, &utc, &loc)) { out[0] = 0; return; }
	if (withDay) GetDateFormatEx(localeName(), 0, &loc, T(S_FMT_DAY), day, 48, NULL);
	GetTimeFormatEx(localeName(), 0, &loc, L"HH:mm", hm, 16);
	_snwprintf(out, cap, withDay ? L"%ls %ls" : L"%ls%ls", day, hm);
	out[cap - 1] = 0;
}

void formatReset(long long t, int weekly, wchar_t* out, int cap)
{
	wchar_t when[64];

	out[0] = 0;
	if (!t) return;
	if (t <= now()) { lstrcpynW(out, T(S_RESET_PASSED), cap); return; }
	localWhen(t, weekly || t - now() > 20 * 3600, when, 64);
	_snwprintf(out, cap, T(S_RESETS_AT), when);
	out[cap - 1] = 0;
}

/* "3 min ago" and the like. */
static void ago(long long t, wchar_t* out, int cap)
{
	long long d = now() - t;

	if (d < 60) lstrcpynW(out, T(S_AGO_NOW), cap);
	else if (d < 3600) _snwprintf(out, cap, T(S_AGO_MIN), (int)(d / 60));
	else if (d < 48 * 3600) _snwprintf(out, cap, T(S_AGO_HOURS), (int)(d / 3600));
	else _snwprintf(out, cap, T(S_AGO_DAYS), (int)(d / 86400));
	out[cap - 1] = 0;
}

void describeError(const Usage* u, wchar_t* out, int cap)
{
	static const int text[] = { S_ERR_OTHER, S_ERR_NOLOGIN, S_ERR_NOCLAUDE, S_ERR_EXPIRED, S_ERR_NET, S_ERR_REPLY,
	                            S_ERR_SSH, S_ERR_NOSSH, S_ERR_TIMEOUT, S_ERR_START, S_ERR_OTHER };
	int e = u->errCode >= 0 && u->errCode <= ERR_OTHER ? u->errCode : ERR_OTHER;

	/* the probe's own words help where the short text cannot say enough */
	if ((e == ERR_SSH || e == ERR_OTHER || e == ERR_NET) && u->errText[0])
		_snwprintf(out, cap, L"%ls (%ls)", T(text[e]), u->errText);
	else lstrcpynW(out, T(text[e]), cap);
	out[cap - 1] = 0;
}

int sourceStatus(int i, wchar_t* out, int cap)
{
	const Usage* u = &gUse[i];
	wchar_t a[48], why[240], when[64];
	int sev = 0;

	if (!u->have)
	{
		if (u->busy) lstrcpynW(out, T(S_ST_MEASURING), cap);
		else if (u->errCode) { describeError(u, why, 240); _snwprintf(out, cap, T(S_ST_FAILED), why); sev = 2; }
		else lstrcpynW(out, T(S_ST_WAITING), cap);
		out[cap - 1] = 0;
		return sev;
	}
	ago(u->goodAt, a, 48);
	if (u->off) _snwprintf(out, cap, T(S_ST_OFF), a);
	else if (u->loginEnds && u->loginEnds - now() < LOGIN_WARN_SECONDS)
	{
		localWhen(u->loginEnds, 1, when, 64);
		_snwprintf(out, cap, T(u->loginEnds <= now() ? S_ST_LOGIN_ENDED : S_ST_LOGIN_ENDS), when);
		sev = u->loginEnds <= now() ? 2 : 1;
	}
	else if (u->errCode && u->failedAt >= u->goodAt)
	{
		describeError(u, why, 240);
		_snwprintf(out, cap, T(S_ST_STALE), a, why);
		sev = 1;
	}
	else _snwprintf(out, cap, T(u->busy ? S_ST_FRESH_BUSY : S_ST_FRESH), a);
	out[cap - 1] = 0;
	return sev;
}

/* ------------------------------------------------------------------ the notification area */

/* The icon's tooltip: one short line per computer. */
static void trayTip(void)
{
	wchar_t tip[128] = L"Faro";
	int i, n = 4;

	for (i = 0; i < gSrcCount; i++)
	{
		wchar_t line[64];
		const Usage* u = &gUse[i];
		if (!u->have) continue;
		_snwprintf(line, 64, L"\n%.16ls: %.0f%% / %.0f%%", gSrc[i].name, u->hasS5h ? u->s5h : 0.0, u->hasWeek ? u->week : 0.0);
		line[63] = 0;
		if (n + (int)wcslen(line) >= 127) break;
		wcscat(tip, line);
		n += (int)wcslen(line);
	}
	lstrcpynW(gTray.szTip, tip, 128);
	gTray.uFlags = NIF_TIP | NIF_SHOWTIP;
	Shell_NotifyIconW(NIM_MODIFY, &gTray);
}

static void trayAdd(void)
{
	ZeroMemory(&gTray, sizeof(gTray));
	gTray.cbSize = sizeof(gTray);
	gTray.hWnd = hMain;
	gTray.uID = 1;
	gTray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
	gTray.uCallbackMessage = WM_APP_TRAY;
	gTray.hIcon = appIcon(GetSystemMetrics(SM_CXSMICON));
	lstrcpyW(gTray.szTip, L"Faro");
	Shell_NotifyIconW(NIM_ADD, &gTray);
	gTray.uVersion = NOTIFYICON_VERSION_4;
	Shell_NotifyIconW(NIM_SETVERSION, &gTray);
}

/* A balloon from the icon, said once: hiding the widget does not end Faro. */
static void trayHint(void)
{
	if (iniInt(SEC_GENERAL, L"HideHintShown", 0)) return;
	iniSetInt(SEC_GENERAL, L"HideHintShown", 1);
	gTray.uFlags = NIF_INFO;
	lstrcpynW(gTray.szInfoTitle, L"Faro", 64);
	lstrcpynW(gTray.szInfo, T(S_TRAY_HINT), 256);
	gTray.dwInfoFlags = NIIF_INFO;
	Shell_NotifyIconW(NIM_MODIFY, &gTray);
}

/* ------------------------------------------------------------------ the menu */

static void showMenu(int x, int y)
{
	HMENU m = CreatePopupMenu(), lang = CreatePopupMenu(), theme = CreatePopupMenu();
	int cmd, k;

	AppendMenuW(lang, MF_STRING | (gLang == LANG_EN ? MF_CHECKED : 0), IDM_LANG_EN, L"English");
	AppendMenuW(lang, MF_STRING | (gLang == LANG_JP ? MF_CHECKED : 0), IDM_LANG_JP, L"\x65E5\x672C\x8A9E");
	AppendMenuW(lang, MF_STRING | (gLang == LANG_ES ? MF_CHECKED : 0), IDM_LANG_ES, L"Espa\x00F1ol");
	AppendMenuW(m, MF_STRING, IDM_REFRESH, T(S_MENU_REFRESH));
	AppendMenuW(m, MF_STRING, IDM_SHOWHIDE, T(IsWindowVisible(hMain) ? S_MENU_HIDE : S_MENU_SHOW));
	AppendMenuW(m, MF_STRING, IDM_SETTINGS, T(S_MENU_SETTINGS));
	AppendMenuW(m, MF_STRING, IDM_RESETPOS, T(S_MENU_RESETPOS));
	for (k = 0; k < THEME_COUNT; k++)
		AppendMenuW(theme, MF_STRING | (gTheme == k ? MF_CHECKED : 0), IDM_THEME_FIRST + k, T(S_THEME_NIGHT + k));
	AppendMenuW(m, MF_POPUP, (UINT_PTR)theme, T(S_MENU_THEME));
	AppendMenuW(m, MF_POPUP, (UINT_PTR)lang, T(S_MENU_LANG));
	AppendMenuW(m, MF_SEPARATOR, 0, NULL);
	AppendMenuW(m, MF_STRING, IDM_UPDATES, T(S_MENU_UPDATES));
	AppendMenuW(m, MF_STRING, IDM_ABOUT, T(S_MENU_ABOUT));
	AppendMenuW(m, MF_SEPARATOR, 0, NULL);
	AppendMenuW(m, MF_STRING, IDM_EXIT, T(S_MENU_EXIT));
	SetMenuDefaultItem(m, IDM_SHOWHIDE, FALSE);

	SetForegroundWindow(hMain);         /* so that the menu closes when clicked away */
	cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, x, y, 0, hMain, NULL);
	DestroyMenu(m);
	if (cmd) PostMessageW(hMain, WM_COMMAND, (WPARAM)cmd, 0);
}

static void setLanguage(int lang)
{
	if (lang == gLang) return;
	gLang = lang;
	saveGeneral();
	relayout();
	trayTip();
	if (settingsOpen()) settingsWindow();   /* rebuilt in the new language */
}

/* The icon on the chosen tile colour. Loaded once per size and colour: LoadImage with
 * LR_SHARED keeps it for the life of the program. */
HICON appIcon(int size)
{
	return (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_TILE_FIRST + gIconColour), IMAGE_ICON, size, size, LR_SHARED);
}

void setIconColour(int colour)
{
	if (colour < 0 || colour >= ICON_COUNT || colour == gIconColour) return;
	gIconColour = colour;
	saveGeneral();
	gTray.uFlags = NIF_ICON;
	gTray.hIcon = appIcon(GetSystemMetrics(SM_CXSMICON));
	Shell_NotifyIconW(NIM_MODIFY, &gTray);
	if (settingsOpen()) settingsWindow();   /* its title bar takes the new icon */
}

void setTheme(int theme)
{
	if (theme < 0 || theme >= THEME_COUNT || theme == gTheme) return;
	gTheme = theme;
	saveGeneral();
	relayout();
	settingsRefresh();
}

void setOpacity(int percent)
{
	percent = clampOpacity(percent);
	if (percent == gOpacity) return;
	gOpacity = percent;
	saveGeneral();
	relayout();
}

void setPalette(int palette)
{
	palette = clampInt(palette, 0, PALETTE_COUNT - 1);
	if (palette == gPalette) return;
	gPalette = palette;
	saveGeneral();
	relayout();
}

static void onCommand(int id)
{
	if (id >= IDM_THEME_FIRST && id < IDM_THEME_FIRST + THEME_COUNT) { setTheme(id - IDM_THEME_FIRST); return; }
	if (id >= IDM_ICON_FIRST && id < IDM_ICON_FIRST + ICON_COUNT) { setIconColour(id - IDM_ICON_FIRST); return; }
	switch (id)
	{
	case IDM_REFRESH:  measureAll(); break;
	case IDM_SETTINGS: openSettings(); break;
	case IDM_SHOWHIDE: showWidget(!IsWindowVisible(hMain)); break;
	case IDM_ABOUT:    aboutWindow(hMain); break;
	case IDM_UPDATES:  checkUpdates(1); break;
	case IDM_EXIT:     quitFaro(); break;
	case IDM_RESETPOS: resetPosition(); break;
	case IDM_LANG_EN:  setLanguage(LANG_EN); break;
	case IDM_LANG_JP:  setLanguage(LANG_JP); break;
	case IDM_LANG_ES:  setLanguage(LANG_ES); break;
	}
}

/* ------------------------------------------------------------------ actions */

void measureAll(void)
{
	int i;

	for (i = 0; i < gSrcCount && !gDemo; i++)
	{
		if (gUse[i].busy) continue;
		gUse[i].busy = probeStart(&gSrc[i], hMain, WM_APP_RESULT);
	}
	relayout();
}

void applyResult(const ProbeResult* r)
{
	Usage* u;
	int i;

	for (i = 0; i < gSrcCount && gSrc[i].id != r->id; i++) {}
	if (i == gSrcCount) return;         /* removed while it was being measured */
	u = &gUse[i];
	u->busy = 0;
	if (r->osFound) gSrc[i].osFound = r->osFound;
	if (r->ok)
	{
		u->have = 1;
		u->off = r->off;
		u->hasS5h = r->hasS5h; u->s5h = r->s5h; u->s5hReset = r->s5hReset;
		u->hasWeek = r->hasWeek; u->week = r->week; u->weekReset = r->weekReset;
		u->loginEnds = r->loginEnds;
		u->nModels = r->nModels;
		memcpy(u->model, r->model, sizeof(u->model));
		lstrcpynW(u->plan, r->plan, 48);
		/* an answer kept by another computer says when it was taken; never later than now */
		u->goodAt = r->measuredAt && r->measuredAt < now() ? r->measuredAt : now();
		u->errCode = ERR_NONE;
		u->errText[0] = 0;
	}
	else
	{
		u->failedAt = now();
		u->errCode = r->errCode;
		lstrcpynW(u->errText, r->errText, 200);
	}
	relayout();
	trayTip();
	settingsRefresh();
}

/* ------------------------------------------------------------------ every screen */

#define MAX_COPIES 8
#define SEC_SCREENS L"Screens"
#define SEC_SIZES   L"Sizes"
static HWND gCopy[MAX_COPIES];          /* the widget again, one on each other screen */
static wchar_t gCopyKey[MAX_COPIES][48];/* the screen of each copy, as its place on the desktop */
static int gCopies;

/* A screen is known by its place on the desktop: the same key for its widget's place
 * ([Screens]) and size ([Sizes]), and it stays the same across restarts. */
static void screenKey(const RECT* whole, wchar_t key[48])
{
	_snwprintf(key, 48, L"%ld_%ld_%ld_%ld", whole->left, whole->top, whole->right, whole->bottom);
	key[47] = 0;
}

static RECT workOf(HWND w);
static void savePosition(void);

/* The widget moved back inside its screen's work area, if it reaches past an edge. 1 when it was
 * moved. */
static int keepInside(void)
{
	RECT r, work = workOf(hMain);
	int x, y;

	if (!GetWindowRect(hMain, &r)) return 0;
	x = r.right > work.right ? work.right - (r.right - r.left) : r.left;
	y = r.bottom > work.bottom ? work.bottom - (r.bottom - r.top) : r.top;
	x = x < work.left ? work.left : x;
	y = y < work.top ? work.top : y;
	if (x == r.left && y == r.top) return 0;
	SetWindowPos(hMain, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	return 1;
}

int screenSize(const RECT* whole)
{
	wchar_t key[48];
	screenKey(whole, key);
	return clampInt(iniInt(SEC_SIZES, key, 100), SCREEN_SIZE_MIN, SCREEN_SIZE_MAX);
}

void setScreenSize(const RECT* whole, int percent)
{
	wchar_t key[48];
	screenKey(whole, key);
	iniSetInt(SEC_SIZES, key, clampInt(percent, SCREEN_SIZE_MIN, SCREEN_SIZE_MAX));
	relayout();
	if (keepInside()) savePosition();   /* grown, the widget may reach past the screen's edge */
	syncScreens();                      /* the copies stand anew, kept inside their screens */
}

/* Pixels per device-independent pixel of a widget: its screen's DPI, times the size chosen for
 * that screen in Settings. */
static float scaleOf(HWND w)
{
	MONITORINFO mi;
	if (!monitorInfoOf(w, &mi)) return GetDpiForWindow(w) / 96.0f;
	return GetDpiForWindow(w) / 96.0f * (float)screenSize(&mi.rcMonitor) / 100.0f;
}

static RECT workOf(HWND w)
{
	MONITORINFO mi;
	monitorInfoOf(w, &mi);
	return mi.rcWork;
}

typedef struct { HMONITOR skip; RECT work[MAX_SCREENS]; RECT whole[MAX_SCREENS]; int primary[MAX_SCREENS]; int n; } Screens;

static BOOL CALLBACK addScreen(HMONITOR m, HDC dc, LPRECT r, LPARAM data)
{
	Screens* s = (Screens*)data;
	MONITORINFO mi;
	ZeroMemory(&mi, sizeof(mi));
	mi.cbSize = sizeof(mi);

	(void)dc; (void)r;
	if (m != s->skip && s->n < MAX_SCREENS && GetMonitorInfoW(m, &mi))
	{
		s->whole[s->n] = mi.rcMonitor;
		s->primary[s->n] = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
		s->work[s->n++] = mi.rcWork;
	}
	return TRUE;
}

int listScreens(RECT* whole, int* primary, int cap)
{
	Screens s;
	int i;

	ZeroMemory(&s, sizeof(s));
	EnumDisplayMonitors(NULL, NULL, addScreen, (LPARAM)&s);
	for (i = 0; i < s.n && i < cap; i++) { whole[i] = s.whole[i]; primary[i] = s.primary[i]; }
	return i;
}

/* The screen the widget stands on, as listScreens gives it; -1 when there is no widget. */
int widgetScreen(void)
{
	MONITORINFO mi;
	RECT whole[MAX_SCREENS];
	int primary[MAX_SCREENS], n, i;

	if (!hMain || !monitorInfoOf(hMain, &mi)) return -1;
	n = listScreens(whole, primary, MAX_SCREENS);
	for (i = 0; i < n; i++)
		if (EqualRect(&whole[i], &mi.rcMonitor)) return i;
	return -1;
}

/* Each copy stands where it was left on its screen (remembered per screen, by the screen's place
 * on the desktop); on a screen it has not been moved on yet, where the widget stands on its own
 * screen, measured from the corner of the work area. Always kept inside the work area, at the
 * size it has on its screen. */
void syncScreens(void)
{
	Screens s;
	RECT mine, main;
	int i;

	for (i = 0; i < gCopies; i++) DestroyWindow(gCopy[i]);
	gCopies = 0;
	if (!hMain || !gEveryScreen || !IsWindowVisible(hMain)) return;
	ZeroMemory(&s, sizeof(s));
	s.skip = MonitorFromWindow(hMain, MONITOR_DEFAULTTONEAREST);
	EnumDisplayMonitors(NULL, NULL, addScreen, (LPARAM)&s);
	mine = workOf(hMain);
	GetWindowRect(hMain, &main);
	for (i = 0; i < s.n && gCopies < MAX_COPIES; i++)
	{
		RECT* w = &s.work[i];
		RECT r;
		int x = w->left + (main.left - mine.left), y = w->top + (main.top - mine.top);
		wchar_t key[48], at[32];
		HWND c;

		screenKey(&s.whole[i], key);
		iniStr(SEC_SCREENS, key, at, 32);
		if (at[0]) swscanf(at, L"%d %d", &x, &y);

		/* on its screen first, so that it is painted at that screen's DPI and size */
		x = x < w->left ? w->left : x >= w->right ? w->right - 1 : x;
		y = y < w->top ? w->top : y >= w->bottom ? w->bottom - 1 : y;
		c = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | (gOnTop ? WS_EX_TOPMOST : 0), WIDGET_CLASS, L"Faro",
		                    WS_POPUP, x, y, 10, 10, NULL, NULL, gInst, NULL);
		if (!c) continue;
		lstrcpyW(gCopyKey[gCopies], key);
		gCopy[gCopies++] = c;
		paintWidget(c, scaleOf(c));
		GetWindowRect(c, &r);
		x = x + (r.right - r.left) > w->right ? w->right - (r.right - r.left) : x;
		y = y + (r.bottom - r.top) > w->bottom ? w->bottom - (r.bottom - r.top) : y;
		x = x < w->left ? w->left : x;
		y = y < w->top ? w->top : y;
		SetWindowPos(c, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
		ShowWindow(c, SW_SHOWNOACTIVATE);
	}
}

/* A copy was moved: its place is kept for its screen. FALSE when w is the widget itself. */
static int copyMoved(HWND w)
{
	int i;
	RECT r;
	wchar_t at[32];

	for (i = 0; i < gCopies; i++)
		if (gCopy[i] == w && GetWindowRect(w, &r))
		{
			_snwprintf(at, 32, L"%ld %ld", r.left, r.top);
			at[31] = 0;
			iniSetStr(SEC_SCREENS, gCopyKey[i], at);
			return 1;
		}
	return 0;
}

/* Mouse positions on a copy, as if they were on the widget: the buttons are where the widget
 * painted them, at its own scale. */
static void onMain(HWND w, int* x, int* y)
{
	float k;
	if (w == hMain) return;
	k = scaleOf(hMain) / scaleOf(w);
	*x = (int)(*x * k);
	*y = (int)(*y * k);
}

static void tipsMove(void);

void relayout(void)
{
	int i;

	for (i = 0; i < gCopies; i++) paintWidget(gCopy[i], scaleOf(gCopy[i]));
	if (!hMain) return;
	paintWidget(hMain, scale());
	tipsMove();
}

void showWidget(int show)
{
	if (show)
	{
		relayout();
		ShowWindow(hMain, SW_SHOWNOACTIVATE);
	}
	else
	{
		ShowWindow(hMain, SW_HIDE);
		trayHint();
	}
	syncScreens();
	iniSetInt(SEC_GENERAL, L"Visible", show);
}

void applyOnTop(void)
{
	int i;

	SetWindowPos(hMain, gOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	for (i = 0; i < gCopies; i++)
		SetWindowPos(gCopy[i], gOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void restartTimer(void)
{
	SetTimer(hMain, TIMER_MEASURE, (UINT)gIntervalMin * 60000u, NULL);
}

void openSettings(void)
{
	settingsShow();
}

/* Faro ends: nothing brings it back until it is started again (or Windows starts it at the
 * next sign-in, when that is chosen in Settings). */
void quitFaro(void)
{
	DestroyWindow(hMain);
}

/* ------------------------------------------------------------------ the window */

static void savePosition(void)
{
	RECT r;

	if (!GetWindowRect(hMain, &r)) return;
	iniSetInt(SEC_GENERAL, L"X", r.left);
	iniSetInt(SEC_GENERAL, L"Y", r.top);
}

#define START_RIGHT 480                 /* the widget's corner from the right edge, in DIPs: its width and a margin */
#define START_TOP   40                  /* and from the top, in pixels */

POINT cornerPosition(const RECT* work, float k)
{
	POINT p;

	p.x = work->right - (LONG)(START_RIGHT * k);
	if (p.x < work->left) p.x = work->left;
	p.y = work->top + START_TOP;
	return p;
}

/* The first place: on the main screen. */
static POINT defaultPosition(void)
{
	RECT work;

	SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
	return cornerPosition(&work, GetDpiForSystem() / 96.0f);
}

/* Where the widget was left, if that place is still on a screen; otherwise the first place. */
static POINT startPosition(void)
{
	POINT p;

	p.x = iniInt(SEC_GENERAL, L"X", INT_MIN);
	p.y = iniInt(SEC_GENERAL, L"Y", INT_MIN);
	if (p.x != INT_MIN && p.y != INT_MIN)
	{
		POINT probe = { p.x + 40, p.y + 20 };
		if (MonitorFromPoint(probe, MONITOR_DEFAULTTONULL)) return p;
	}
	return defaultPosition();
}

/* The screens changed: the widget goes where it was left, if a screen is still there, and stays in
 * sight. Where it was left is not forgotten: a screen that is off for a while, or a laptop away
 * from its dock, gives it its place back when the screen returns. */
static void screensChanged(void)
{
	POINT p = startPosition();

	SetWindowPos(hMain, NULL, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	relayout();
	keepInside();
	syncScreens();
}

/* Back near the top right corner of the screen it stands on (the nearest one, for a widget out of
 * every screen), and the copies likewise: for a widget lost out of sight. */
void resetPosition(void)
{
	RECT work = workOf(hMain);
	POINT p = cornerPosition(&work, scale());

	iniWrite(SEC_SCREENS, NULL, NULL);
	SetWindowPos(hMain, NULL, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	savePosition();
	showWidget(1);
}

/* The tooltips of the header buttons follow where the buttons were painted. */
static void tipsAdd(void)
{
	int i;

	gTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
	                       0, 0, 0, 0, hMain, NULL, gInst, NULL);
	for (i = HIT_REFRESH; i < HIT_COUNT; i++)
	{
		TOOLINFOW ti;
		ZeroMemory(&ti, sizeof(ti));
		ti.cbSize = sizeof(ti);
		ti.uFlags = TTF_SUBCLASS;
		ti.hwnd = hMain;
		ti.uId = (UINT_PTR)i;
		ti.lpszText = LPSTR_TEXTCALLBACKW;
		SendMessageW(gTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
	}
}

static void tipsMove(void)
{
	int i;

	if (!gTip) return;
	for (i = HIT_REFRESH; i < HIT_COUNT; i++)
	{
		TOOLINFOW ti;
		ZeroMemory(&ti, sizeof(ti));
		ti.cbSize = sizeof(ti);
		ti.hwnd = hMain;
		ti.uId = (UINT_PTR)i;
		ti.rect = buttonRect(i);
		SendMessageW(gTip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
	}
}

static void onButton(int hit)
{
	switch (hit)
	{
	case HIT_REFRESH:  measureAll(); break;
	case HIT_SETTINGS: openSettings(); break;
	case HIT_HIDE:     showWidget(0); break;
	case HIT_CLOSE:    quitFaro(); break;
	case HIT_PINGS:    openPings(); break;
	}
}

static LRESULT CALLBACK widgetProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
	if (msg == gTaskbarCreated && gTaskbarCreated && w == hMain) { trayAdd(); trayTip(); return 0; }

	switch (msg)
	{
	case WM_NCHITTEST:
	{
		POINT p = { (short)LOWORD(lp), (short)HIWORD(lp) };
		ScreenToClient(w, &p);
		onMain(w, (int*)&p.x, (int*)&p.y);
		/* anywhere but a button moves the widget */
		return hitTest(p.x, p.y) ? HTCLIENT : HTCAPTION;
	}
	case WM_MOUSEMOVE:
	{
		int x = (short)LOWORD(lp), y = (short)HIWORD(lp), h;
		onMain(w, &x, &y);
		h = hitTest(x, y);
		if (!gTracking)
		{
			TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, w, 0 };
			gTracking = TrackMouseEvent(&t);
		}
		if (h != gHover) { gHover = h; relayout(); }
		return 0;
	}
	case WM_MOUSELEAVE:
	case WM_NCMOUSEMOVE:
		gTracking = 0;
		if (gHover) { gHover = HIT_NONE; relayout(); }
		return 0;
	case WM_LBUTTONUP:
	{
		int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
		onMain(w, &x, &y);
		onButton(hitTest(x, y));
		return 0;
	}
	case WM_CONTEXTMENU:
	{
		POINT p = { (short)LOWORD(lp), (short)HIWORD(lp) };
		if (p.x == -1 && p.y == -1) GetCursorPos(&p);
		showMenu(p.x, p.y);
		return 0;
	}
	case WM_NCRBUTTONUP:
		showMenu((short)LOWORD(lp), (short)HIWORD(lp));
		return 0;
	case WM_EXITSIZEMOVE:
		if (!copyMoved(w))
		{
			savePosition();
			relayout();                 /* another screen may have another size */
			syncScreens();              /* a copy on the screen the widget left */
		}
		else relayout();
		return 0;
	case WM_DISPLAYCHANGE:
		if (w == hMain) screensChanged();
		return 0;
	case WM_DPICHANGED:
	{
		const RECT* r = (const RECT*)lp;
		SetWindowPos(w, NULL, r->left, r->top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
		relayout();
		return 0;
	}
	case WM_NOTIFY:
		if (((NMHDR*)lp)->code == TTN_GETDISPINFOW)
		{
			static const int tip[HIT_COUNT] = { 0, S_TIP_REFRESH, S_TIP_SETTINGS, S_TIP_HIDE, S_TIP_CLOSE, S_PING_TITLE };
			NMTTDISPINFOW* d = (NMTTDISPINFOW*)lp;
			UINT_PTR id = d->hdr.idFrom;
			d->lpszText = (LPWSTR)(id < HIT_COUNT ? T(tip[id]) : L"");
			return 0;
		}
		break;
	case WM_TIMER:
		if (wp == TIMER_MEASURE) measureAll();
		else if (wp == TIMER_MINUTE) relayout();   /* "measured N min ago" moves on */
		else if (wp == TIMER_UPDATE) checkUpdates(0);
		return 0;
	case WM_APP_RESULT:
		applyResult((ProbeResult*)lp);
		free((void*)lp);
		return 0;
	case WM_APP_TEST:
		onTestResult((ProbeResult*)lp);
		return 0;
	case WM_APP_UPDATE:
		onUpdateDone((UpdJob*)lp);
		return 0;
	case WM_APP_PROGRESS:
		onUpdateProgress((int)wp, (ULONGLONG)lp);
		return 0;
	case WM_APP_SHOWME:
		showWidget(1);
		return 0;
	case WM_APP_TRAY:
		switch (LOWORD(lp))
		{
		case NIN_SELECT:
		case NIN_KEYSELECT:
			showWidget(!IsWindowVisible(w));
			break;
		case WM_CONTEXTMENU:
			showMenu((short)LOWORD(wp), (short)HIWORD(wp));
			break;
		}
		return 0;
	case WM_COMMAND:
		onCommand(LOWORD(wp));
		return 0;
	case WM_CLOSE:
		quitFaro();
		return 0;
	case WM_DESTROY:
		if (w != hMain) return 0;       /* a copy */
		savePosition();
		Shell_NotifyIconW(NIM_DELETE, &gTray);
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(w, msg, wp, lp);
}

/* ------------------------------------------------------------------ start */

/* A demo set of computers for the pictures of the user guide: no real names or numbers. */
static void demoData(void)
{
	static const wchar_t* names[3] = { L"Studio-PC", L"Build-Server", L"Laptop" };
	static const wchar_t* plans[3] = { L"Max 5x", L"Max 20x", L"Pro" };
	static const double s5h[3] = { 18, 64, 91 }, week[3] = { 42, 23, 77 };
	long long t = now();
	int i;

	gSrcCount = 3;
	for (i = 0; i < 3; i++)
	{
		ZeroMemory(&gSrc[i], sizeof(gSrc[i]));
		ZeroMemory(&gUse[i], sizeof(gUse[i]));
		gSrc[i].id = newSourceId();
		lstrcpyW(gSrc[i].name, names[i]);
		gSrc[i].kind = i ? KIND_SSH : KIND_LOCAL;
		gSrc[i].port = 22;
		if (i) lstrcpyW(gSrc[i].host, i == 1 ? L"build-server.example" : L"laptop.example");
		if (i) lstrcpyW(gSrc[i].user, L"user");
		gUse[i].have = gUse[i].hasS5h = gUse[i].hasWeek = 1;
		gUse[i].s5h = s5h[i];
		gUse[i].week = week[i];
		gUse[i].s5hReset = t + 3600 * (i + 1);
		gUse[i].weekReset = t + 86400 * (i + 2);
		gUse[i].goodAt = t - 60 * (i * 2);
		lstrcpyW(gUse[i].plan, plans[i]);
	}
	gUse[2].loginEnds = t + 2 * 86400;
	gPing.enabled = 1;
	gPing.days = WORKDAYS;
	gPing.workFrom = 9 * 60;
	gPing.workTo = 18 * 60;
	pingSuggest(&gPing);
	for (i = 0; i < 2; i++)
	{
		gUse[i].nModels = 1;
		lstrcpyW(gUse[i].model[0].name, L"Fable");
		gUse[i].model[0].pct = i ? 12 : 31;
		gUse[i].model[0].reset = gUse[i].weekReset;
	}
}

static int langArg(const wchar_t* v)
{
	if (!_wcsicmp(v, L"jp") || !_wcsicmp(v, L"ja")) return LANG_JP;
	if (!_wcsicmp(v, L"es")) return LANG_ES;
	if (!_wcsicmp(v, L"en")) return LANG_EN;
	return -1;
}

static int themeArg(const wchar_t* v)
{
	static const wchar_t* names[THEME_COUNT] = { L"night", L"ocean", L"paper", L"sand", L"retro-dark", L"retro-light",
	                                             L"contrast-black", L"contrast-white" };
	int k;

	for (k = 0; k < THEME_COUNT; k++)
		if (!_wcsicmp(v, names[k])) return k;
	return -1;
}

/* What the command line asks for; -1, 0 or an empty path: nothing. */
typedef struct {
	int lang, theme, opacity, palette;
	int updated, ping;
	wchar_t selftest[MAX_PATH], picture[MAX_PATH];
} Options;

static void readOptions(Options* o)
{
	int argc, i;
	wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);

	ZeroMemory(o, sizeof(*o));
	o->lang = o->theme = o->opacity = o->palette = -1;
	for (i = 1; argv && i < argc; i++)
	{
		if (!_wcsnicmp(argv[i], L"/lang:", 6)) o->lang = langArg(argv[i] + 6);
		else if (!_wcsnicmp(argv[i], L"/theme:", 7)) o->theme = themeArg(argv[i] + 7);
		else if (!_wcsnicmp(argv[i], L"/opacity:", 9)) o->opacity = _wtoi(argv[i] + 9);
		else if (!_wcsnicmp(argv[i], L"/colours:", 9)) o->palette = _wtoi(argv[i] + 9);
		else if (!_wcsicmp(argv[i], L"/updated")) o->updated = 1;
		else if (!_wcsicmp(argv[i], L"/selftest") && i + 1 < argc) lstrcpynW(o->selftest, argv[++i], MAX_PATH);
		else if (!_wcsicmp(argv[i], L"/picture") && i + 1 < argc) lstrcpynW(o->picture, argv[++i], MAX_PATH);
		else if (!_wcsicmp(argv[i], L"/demo")) gDemo = 1;
		else if (!_wcsicmp(argv[i], L"/ping")) o->ping = 1;
	}
	LocalFree(argv);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdLine, int show)
{
	GpStartupInput gsi = { 1, NULL, FALSE, FALSE };
	INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_UPDOWN_CLASS | ICC_DATE_CLASSES | ICC_LINK_CLASS };
	WNDCLASSEXW wc;
	HANDLE single;
	MSG m;
	POINT at;
	Options o;

	(void)prev; (void)cmdLine; (void)show;
	gInst = inst;
	readOptions(&o);
	iniPath();
	loadSettings();
	if (o.selftest[0]) return runSelfTest(o.selftest);
	if (o.ping) return runPing();
	if (o.lang >= 0) gLang = o.lang;
	if (o.theme >= 0) gTheme = o.theme;
	if (o.opacity >= 0) gOpacity = clampOpacity(o.opacity);
	if (o.palette >= 0) gPalette = clampInt(o.palette, 0, PALETTE_COUNT - 1);
	if (gDemo) demoData();

	GdiplusStartup(&gGdipToken, &gsi, NULL);
	if (o.picture[0])
	{
		demoData();
		drawWidgetToPng(o.picture, 2.0f);
		GdiplusShutdown(gGdipToken);
		return 0;
	}

	/* one Faro per user session: a second start shows the first one (a demo runs beside it) */
	single = gDemo ? NULL : CreateMutexW(NULL, TRUE, SINGLE_MUTEX);
	if (single && GetLastError() == ERROR_ALREADY_EXISTS)
	{
		HWND other = FindWindowW(WIDGET_CLASS, NULL);
		if (other) PostMessageW(other, WM_APP_SHOWME, 0, 0);
		return 0;
	}
	/* only the one Faro of the session converts an ANSI faro.ini: never a self-test, a ping or a demo,
	 * and never while another Faro may be writing the file */
	if (!gDemo) iniUpgrade(gIni);

	if (o.lang >= 0 || o.theme >= 0 || o.opacity >= 0 || o.palette >= 0) saveGeneral();   /* e.g. the language the setup ran in */
	InitCommonControlsEx(&icc);
	removeUpdateLeftovers();

	ZeroMemory(&wc, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = widgetProc;
	wc.hInstance = inst;
	wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
	wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
	wc.lpszClassName = WIDGET_CLASS;
	RegisterClassExW(&wc);

	at = startPosition();
	hMain = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | (gOnTop ? WS_EX_TOPMOST : 0), WIDGET_CLASS, L"Faro",
	                        WS_POPUP, at.x, at.y, 10, 10, NULL, NULL, inst, NULL);
	if (!hMain) return 1;
	gTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
	trayAdd();
	tipsAdd();
	relayout();
	if (iniInt(SEC_GENERAL, L"Visible", 1)) ShowWindow(hMain, SW_SHOWNOACTIVATE);
	syncScreens();
	setAutoStart(gAutoStart);           /* follows the executable if it was moved or updated */
	if (gPing.enabled) pingApply();     /* so does the task of the session pings */

	measureAll();
	restartTimer();
	SetTimer(hMain, TIMER_MINUTE, 60000, NULL);
	if (!gDemo)
	{
		askAutoUpdateOnce(o.updated);
		checkUpdates(0);
		SetTimer(hMain, TIMER_UPDATE, 3600000, NULL);
	}

	while (GetMessageW(&m, NULL, 0, 0) > 0)
	{
		if (settingsDialogMessage(&m)) continue;
		TranslateMessage(&m);
		DispatchMessageW(&m);
	}
	GdiplusShutdown(gGdipToken);
	if (single) CloseHandle(single);
	return 0;
}
