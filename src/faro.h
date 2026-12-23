/**
  faro.h
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  What the parts of the program share: the computers it measures and what it learnt about
  them, the settings, the window messages, and the functions each file offers the others.
**/

#ifndef FARO_H
#define FARO_H

#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <limits.h>

#include "version.h"
#include "resource.h"
#include "ui_strings.h"

#define WIDEN2(x) L##x
#define WIDEN(x)  WIDEN2(x)
#define APP_VERSION WIDEN(FARO_VERSION_STR)
#define APP_REPO    WIDEN(FARO_REPO_STR)

/* ------------------------------------------------------------------ computers */

#define MAX_SOURCES 16
#define MAX_MODELS  2                   /* weekly limits of one model (Fable, for one) shown per computer */

/* The weekly limit of one model, when the plan has one. */
typedef struct {
	wchar_t name[32];
	double pct;
	long long reset;
} ModelLimit;

enum { KIND_LOCAL = 0, KIND_SSH = 1 };
enum { OS_AUTO = 0, OS_WINDOWS = 1, OS_POSIX = 2 };

/* One computer whose Claude account is shown: this one, or another one reached over SSH. */
typedef struct {
	int id;                             /* stable while the program runs, so a late result finds its row */
	wchar_t name[64];
	int kind;
	wchar_t host[128], user[64], key[MAX_PATH];
	int port;
	int os;                             /* what the user chose */
	int osFound;                        /* what OS_AUTO found out (OS_AUTO until then) */
} Source;

/* What the last measurements of one computer said. A failed measurement keeps the last good
 * numbers and only records why it failed and when. */
typedef struct {
	int have;                           /* at least one good measurement */
	int busy;                           /* a measurement is running */
	int off;                            /* the answer says the computer is switched off */
	int hasS5h, hasWeek;
	double s5h, week;
	long long s5hReset, weekReset;      /* Unix time, 0 = unknown */
	long long loginEnds;                /* when the sign-in itself ends, 0 = unknown */
	int nModels;
	ModelLimit model[MAX_MODELS];
	wchar_t plan[48];
	long long goodAt, failedAt;         /* Unix time of the last good and the last failed try */
	int errCode;                        /* ERR_* of the last failed try */
	wchar_t errText[200];               /* the probe's own words, for the details */
} Usage;

enum { ERR_NONE = 0, ERR_NOLOGIN, ERR_NOCLAUDE, ERR_EXPIRED, ERR_NET, ERR_REPLY, ERR_SSH, ERR_NOSSH,
       ERR_TIMEOUT, ERR_START, ERR_OTHER };

extern Source gSrc[MAX_SOURCES];
extern Usage gUse[MAX_SOURCES];
extern int gSrcCount;

/* ------------------------------------------------------------------ settings and state */

extern HINSTANCE gInst;
extern HWND hMain;
extern int gLang;
extern int gIntervalMin;                /* minutes between measurements */
extern int gAutoStart, gOnTop, gAutoUpdate;
extern int gEveryScreen;                /* a copy of the widget on every other screen */

enum { THEME_NIGHT = 0, THEME_OCEAN, THEME_PAPER, THEME_SAND, THEME_RETRO_DARK, THEME_RETRO_LIGHT,
       THEME_CONTRAST_BLACK, THEME_CONTRAST_WHITE, THEME_COUNT };
enum { PALETTE_THEME = 0, PALETTE_COUNT = 7 };   /* the colour sets of draw.c: the theme's own, then six */
extern int gTheme;
extern int gOpacity;                    /* the background's opacity in percent; 0: the theme's own */
void setOpacity(int percent);
extern int gPalette;                    /* the colour set for low, middle and high use; 0: the theme's */
void setPalette(int palette);

/* The tile colour of the icon in the notification area and on the windows (tools/make_icon.py). */
enum { ICON_NIGHT = 0, ICON_BLUE, ICON_TEAL, ICON_AMBER, ICON_RED, ICON_PURPLE, ICON_COUNT };
extern int gIconColour;
HICON appIcon(int size);
void setIconColour(int colour);
extern wchar_t gIni[MAX_PATH];
extern int gDemo;                       /* /demo: invented computers, nothing measured or kept */
extern int gPortable;                   /* faro.ini is beside the executable */

#define WM_APP_RESULT   (WM_APP + 1)    /* lParam: ProbeResult*, from a measuring thread */
#define WM_APP_UPDATE   (WM_APP + 2)    /* lParam: UpdJob*, from the update thread */
#define WM_APP_PROGRESS (WM_APP + 3)    /* wParam: percent or -1, lParam: bytes so far */
#define WM_APP_TRAY     (WM_APP + 4)    /* the notification-area icon */
#define WM_APP_TEST     (WM_APP + 5)    /* lParam: ProbeResult*, the Test button of a computer */
#define WM_APP_SHOWME   (WM_APP + 6)    /* a second start asks the running one to show itself */

#define SEC_GENERAL L"Faro"         /* the .ini section of the general settings */

#define TIMER_MEASURE 1
#define TIMER_MINUTE  2
#define TIMER_UPDATE  3                 /* every hour: is the daily look for a new version due? */

/* ------------------------------------------------------------------ text */

/* The text of a string id in the current language. */
const wchar_t* T(int id);

/* ------------------------------------------------------------------ config.c */

void iniPath(void);
int  iniUpgrade(const wchar_t* path);
void iniWrite(const wchar_t* section, const wchar_t* key, const wchar_t* v);   /* v or key NULL: removed */
int  iniInt(const wchar_t* section, const wchar_t* key, int def);
void iniSetInt(const wchar_t* section, const wchar_t* key, int v);
void iniStr(const wchar_t* section, const wchar_t* key, wchar_t* out, int cap);
void iniSetStr(const wchar_t* section, const wchar_t* key, const wchar_t* v);
void loadSettings(void);
void saveSources(void);
void saveGeneral(void);
int  newSourceId(void);
void setAutoStart(int on);
/* What setAutoStart does with Faro's value among the programs Windows starts: 1 writes it, -1
 * removes it, 0 leaves it. `mine`: the value there now starts this executable. */
int  autoStartChange(int on, int portable, int mine);
int  clampInt(int v, int lo, int hi);
int  clampOpacity(int percent);         /* 20 to 100, or 0 for the theme's own */

/* ------------------------------------------------------------------ probe.c */

/* The answer of one measurement, handed from a measuring thread to the window. */
typedef struct {
	int id;                             /* Source.id */
	int ok;
	int osFound;
	int off;                            /* "off":true, numbers kept for a computer that is switched off */
	long long measuredAt;               /* "measured": when the numbers were taken; 0 = just now */
	int hasS5h, hasWeek;
	double s5h, week;
	long long s5hReset, weekReset, loginEnds;
	int nModels;
	ModelLimit model[MAX_MODELS];
	wchar_t plan[48];
	int errCode;
	wchar_t errText[200];
} ProbeResult;

/* Measures one computer on this thread, waiting for the answer. */
void probeMeasure(const Source* s, ProbeResult* r);
/* Runs cmd with no window and no input in the folder dir (NULL: this program's); what it printed
 * (both streams) goes to out. Returns its exit code, -1 when it could not start, -2 when it ran
 * out of time. */
int  runQuiet(const wchar_t* cmd, const wchar_t* dir, DWORD timeoutMs, char* out, size_t cap);

/* Measures one computer on a thread of its own; the answer comes back as `msg` (WM_APP_RESULT
 * or WM_APP_TEST) to `to`, carrying a ProbeResult* the receiver frees. 0 if it could not start. */
int  probeStart(const Source* s, HWND to, UINT msg);

/* The pure parts, for the self-test. */
int  parseProbeLine(const char* text, ProbeResult* r);
long long parseIsoTime(const char* s);
void planLabel(const char* plan, const char* tier, wchar_t* out, int cap);
int  detectOs(const char* unameOutput);
int  sshNameValid(const wchar_t* name, int allowEmpty);
int  psCommandLine(const char* script, size_t n, wchar_t* out, int cap);

/* ------------------------------------------------------------------ layout.c (the windows: their parts, resizing) */

int  monitorInfoOf(HWND w, MONITORINFO* mi);   /* the screen w is on; 0 when Windows does not say */
HFONT uiFont(int dpi, int bold);        /* the system's message font; never to be deleted */
/* A hidden top-level window of the given client size, in DIPs at the scale of the screen of
 * `anchor`: centred on it, or with its corner at that of `at` (when given). */
HWND makeWindow(const wchar_t* cls, const wchar_t* title, HWND owner, HWND anchor, const RECT* at, int cw, int ch);
int  px(int v);                         /* DIPs -> pixels at the scale of the window made last; px(96) is its DPI */
/* A child control at (x, y, w, h) in DIPs of the window made last, in the message font. */
HWND ctl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id);
void dimText(HWND c);                   /* a static text in grey */
LRESULT ctlColour(WPARAM wp, LPARAM lp);       /* the answer to WM_CTLCOLORSTATIC */
void layoutRemember(HWND w);
void layoutClampSizing(int edge, RECT* r, const RECT* work, int minW, int minH, int maxW, int maxH);
int  layoutMessage(HWND w, UINT msg, WPARAM wp, LPARAM lp, LRESULT* result);

/* ------------------------------------------------------------------ ping.c (session pings) */

#define DAY_MIN     1440
#define WINDOW_MIN  300                 /* the 5-hour session of the plan */
#define MAX_PINGS   6
#define MAX_WINDOWS 12                  /* a day holds at most five windows; room to spare */
#define WORKDAYS    0x1F                /* PingPlan.days: Monday to Friday */
#define EVERY_DAY   0x7F

/* When to send a ping: the days (bit 0 Monday ... bit 6 Sunday), the times as minutes of the
 * day, sorted, and the working hours they are meant for. */
typedef struct {
	int enabled;
	int days;
	int n;
	int at[MAX_PINGS];
	int workFrom, workTo;               /* minutes of the day, workFrom < workTo */
} PingPlan;

/* One 5-hour window of a day, in minutes from that day's midnight (the end may pass the next one). */
typedef struct {
	int start, end;
	int ping;                           /* the ping that opens it; -1: the user's own first message */
	int work;                           /* minutes of it inside the working hours */
} PingWindow;

enum { PING_SENT = 0, PING_OPEN, PING_FAILED };

extern PingPlan gPing;
void hhmm(int m, wchar_t* out, int cap);       /* a minute of the day as "09:05" */
void pingLoad(void);
void pingSave(void);
void pingTidy(PingPlan* p);
int  pingWindows(const PingPlan* p, int withPings, PingWindow* win, int cap, int* opens);
int  pingFreshLimits(const PingPlan* p, int withPings);
/* The next ping after `minute` of `weekday` (0 Monday): its minute of the day, with *inDays
 * how many days ahead (0 today); -1 when none is planned. */
int  pingNext(const PingPlan* p, int weekday, int minute, int* inDays);
/* The badge on the widget: "ping 15:03", "ping Mon 05:00" or "ping off". */
void pingBadge(wchar_t* out, int cap);
void pingSuggest(PingPlan* p);
void pingTaskName(const wchar_t* user, wchar_t* out, int cap);  /* the scheduled task of a user */
int  pingApply(void);                   /* the task follows gPing; 0 when Windows accepted it */
void pingDropRetry(void);               /* removes the extra ping an open window left, if any */
/* Whether one more ping at `minute` of `weekday` (0 Monday), with no window open then, gives the
 * day that follows more fresh limits in the working hours than the plan alone. */
int  pingRetryHelps(const PingPlan* p, int weekday, int minute);
int  pingTaskExists(void);
int  pingLastLine(wchar_t* when, int whenCap, int* what, wchar_t* detail, int detailCap, wchar_t* retry, int retryCap);
int  runPing(void);                     /* faro.exe /ping */

/* ------------------------------------------------------------------ ping_ui.c */

void pingWindow(HWND owner);
void pingWindowClose(void);
int  pingDialogMessage(MSG* m);

/* ------------------------------------------------------------------ faro.c (the widget) */

void measureAll(void);
void applyResult(const ProbeResult* r);
void relayout(void);
void showWidget(int show);
void quitFaro(void);
void openSettings(void);
void applyOnTop(void);
void syncScreens(void);
void resetPosition(void);
/* The first place of a widget, near the top right corner of a work area, at the widget's scale there. */
POINT cornerPosition(const RECT* work, float k);

/* The size of the widget on each screen, in percent of its normal size at that screen's DPI;
 * a screen never set is at 100. */
#define MAX_SCREENS 8
#define SCREEN_SIZE_MIN 50
#define SCREEN_SIZE_MAX 250
/* The screens, each as its rectangle on the desktop (the key of its place and size), and
 * whether it is the main one. Returns how many. */
int  listScreens(RECT* whole, int* primary, int cap);
/* The index in listScreens of the screen the widget stands on; -1 when there is none. */
int  widgetScreen(void);
int  screenSize(const RECT* whole);
/* Keeps the size for that screen and redraws every widget at once. */
void setScreenSize(const RECT* whole, int percent);
void setTheme(int theme);
void restartTimer(void);
void setStatusText(const wchar_t* s);

/* The line under a computer's bars; returns 0 when all is well, 1 for a warning, 2 for a failure. */
int  sourceStatus(int i, wchar_t* out, int cap);
void formatReset(long long t, int weekly, wchar_t* out, int cap);
void describeError(const Usage* u, wchar_t* out, int cap);

/* ------------------------------------------------------------------ draw.c */

/* The handful of GDI+ calls used for the translucent widget. gdiplus.dll is part of every
 * Windows; its flat C API is declared here exactly as the DLL exports it. */
typedef void GpGraphics;
typedef void GpBrush;
typedef void GpPen;
typedef void GpPath;
typedef void GpBitmap;
typedef void GpFont;
typedef void GpFontFamily;
typedef void GpStringFormat;
typedef struct { float X, Y, Width, Height; } GpRectF;
typedef struct { UINT32 GdiplusVersion; void* DebugEventCallback; BOOL SuppressBackgroundThread; BOOL SuppressExternalCodecs; } GpStartupInput;

int  WINAPI GdiplusStartup(ULONG_PTR*, const GpStartupInput*, void*);
void WINAPI GdiplusShutdown(ULONG_PTR);
int  WINAPI GdipCreateBitmapFromScan0(int, int, int, int, BYTE*, GpBitmap**);
int  WINAPI GdipGetImageGraphicsContext(GpBitmap*, GpGraphics**);
int  WINAPI GdipDisposeImage(GpBitmap*);
int  WINAPI GdipDeleteGraphics(GpGraphics*);
int  WINAPI GdipGraphicsClear(GpGraphics*, DWORD);
int  WINAPI GdipSetSmoothingMode(GpGraphics*, int);
int  WINAPI GdipSetPixelOffsetMode(GpGraphics*, int);
int  WINAPI GdipSetTextRenderingHint(GpGraphics*, int);
int  WINAPI GdipCreateSolidFill(DWORD, GpBrush**);
int  WINAPI GdipDeleteBrush(GpBrush*);
int  WINAPI GdipCreatePen1(DWORD, float, int, GpPen**);
int  WINAPI GdipDeletePen(GpPen*);
int  WINAPI GdipSetPenStartCap(GpPen*, int);
int  WINAPI GdipSetPenEndCap(GpPen*, int);
int  WINAPI GdipCreatePath(int, GpPath**);
int  WINAPI GdipDeletePath(GpPath*);
int  WINAPI GdipAddPathArc(GpPath*, float, float, float, float, float, float);
int  WINAPI GdipClosePathFigure(GpPath*);
int  WINAPI GdipFillPath(GpGraphics*, GpBrush*, GpPath*);
int  WINAPI GdipDrawArc(GpGraphics*, GpPen*, float, float, float, float, float, float);
int  WINAPI GdipDrawEllipse(GpGraphics*, GpPen*, float, float, float, float);
int  WINAPI GdipDrawLine(GpGraphics*, GpPen*, float, float, float, float);
int  WINAPI GdipCreateFontFamilyFromName(const WCHAR*, void*, GpFontFamily**);
int  WINAPI GdipDeleteFontFamily(GpFontFamily*);
int  WINAPI GdipCreateFont(const GpFontFamily*, float, int, int, GpFont**);
int  WINAPI GdipDeleteFont(GpFont*);
int  WINAPI GdipCreateStringFormat(int, LANGID, GpStringFormat**);
int  WINAPI GdipDeleteStringFormat(GpStringFormat*);
int  WINAPI GdipSetStringFormatAlign(GpStringFormat*, int);
int  WINAPI GdipSetStringFormatLineAlign(GpStringFormat*, int);
int  WINAPI GdipSetStringFormatTrimming(GpStringFormat*, int);
int  WINAPI GdipSetStringFormatFlags(GpStringFormat*, int);
int  WINAPI GdipDrawString(GpGraphics*, const WCHAR*, int, const GpFont*, const GpRectF*, const GpStringFormat*, const GpBrush*);
int  WINAPI GdipMeasureString(GpGraphics*, const WCHAR*, int, const GpFont*, const GpRectF*, const GpStringFormat*, GpRectF*, int*, int*);
int  WINAPI GdipFillRectangle(GpGraphics*, GpBrush*, float, float, float, float);
int  WINAPI GdipFillEllipse(GpGraphics*, GpBrush*, float, float, float, float);
int  WINAPI GdipCreateFromHDC(HDC, GpGraphics**);
int  WINAPI GdipSaveImageToFile(GpBitmap*, const WCHAR*, const GUID*, const void*);

#define UNIT_PIXEL     2
#define FONT_REGULAR   0
#define FONT_BOLD      1
#define SMOOTH_NONE    3
#define SMOOTH_AA      4
#define TEXT_PIXEL     1               /* SingleBitPerPixelGridFit: the hard pixels of the Retro themes */
#define TEXT_AA        4               /* AntiAliasGridFit: ClearType needs an opaque background */
#define TEXT_CLEAR     5               /* ClearTypeGridFit */
#define CAP_ROUND      2
#define ALIGN_NEAR     0
#define ALIGN_CENTER   1

GpFontFamily* textFamily(void);         /* the font of the interface in the current language; NULL if there is none */

/* The places of the widget a click can land on. */
/* The header buttons run from HIT_REFRESH to HIT_CLOSE; HIT_PINGS is the session pings' badge. */
enum { HIT_NONE = 0, HIT_REFRESH, HIT_SETTINGS, HIT_HIDE, HIT_CLOSE, HIT_PINGS, HIT_COUNT };

extern ULONG_PTR gGdipToken;
extern int gHover;                      /* HIT_* under the mouse */

/* Paints the whole widget for the given scale and pushes it to the layered window. */
void paintWidget(HWND w, float scale);
int  hitTest(int x, int y);             /* client pixels -> HIT_* */
RECT buttonRect(int hit);               /* where a header button of the widget was last painted */
void drawWidgetToPng(const wchar_t* path, float scale);

/* ------------------------------------------------------------------ settings_ui.c */

void settingsWindow(void);              /* made anew, in the same place, when it is already open */
void settingsShow(void);                /* opened, or brought to the front as it is */
void aboutWindow(HWND anchor);
void openPings(void);                   /* Settings, and the Session pings window over it */
int  settingsOpen(void);
void settingsRefresh(void);             /* a measurement changed what the list shows */
void onTestResult(ProbeResult* r);      /* frees r */
int  settingsDialogMessage(MSG* m);     /* keyboard navigation of the settings windows */

/* ------------------------------------------------------------------ update (updui.c) */

typedef struct UpdJob UpdJob;
void checkUpdates(int interactive);
void onUpdateDone(UpdJob* j);
void onUpdateProgress(int pct, ULONGLONG done);
void removeUpdateLeftovers(void);
void askAutoUpdateOnce(int updated);

/* ------------------------------------------------------------------ selftest.c */

int  runSelfTest(const wchar_t* logPath);

#endif
