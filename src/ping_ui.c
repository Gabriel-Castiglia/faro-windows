/**
  ping_ui.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The Session pings window: the days, the working hours and the times of the pings, and a
  24-hour clock that draws what they do. Around the clock runs the working day (green), and
  inside it the 5-hour windows of a day, each in its own colour, bright where it covers the
  working hours. The dots are the pings and can be dragged; so can the ends of the green band.
  Nothing is kept until OK, which also schedules the task.
**/

#include "faro.h"

#include <math.h>

#define PING_CLASS  L"FaroPings"
#define CLOCK_CLASS L"FaroPingClock"

enum {
	ID_P_ON = 400, ID_P_DAY0, ID_P_FROM = ID_P_DAY0 + 7, ID_P_TO, ID_P_LIST, ID_P_TIME, ID_P_ADD, ID_P_REMOVE,
	ID_P_SUGGEST, ID_P_CLOCK, ID_P_STATUS
};

/* The colours of the windows opened by pings, in turn, and the rest of the clock. */
static const DWORD WIN_COLOURS[4] = { 0xFF3B82F6, 0xFF8B5CF6, 0xFF14B8A6, 0xFFF59E0B };
#define C_OWN      0xFF9CA3AF           /* a window opened by the user's own first message */
#define C_WORK     0xFF22A55B
#define C_FACE     0xFFF3F5F8
#define C_TICK     0xFFB8C0CC
#define C_NOW      0xFFE5484D
#define FADE(c)    (((c) & 0x00FFFFFF) | 0x50000000)
#define FAINT(c)   (((c) & 0x00FFFFFF) | 0x26000000)

static HWND hPing, hClock;
static PingPlan gEdit;                  /* what the window shows; gPing only changes on OK */
static int gSel = -1;                   /* the selected ping */
static int gDrag;                       /* what the mouse holds: 0 nothing, 1 a ping, 2 the start, 3 the end of the hours */

/* DIPs -> pixels at the window's own scale, which another window may not share. */
static int S(int v) { return MulDiv(v, (int)GetDpiForWindow(hPing), 96); }

/* ------------------------------------------------------------------ small helpers */

static void duration(int min, wchar_t* out, int cap)
{
	if (min % 60) _snwprintf(out, cap, T(S_DUR_HM), min / 60, min % 60);
	else _snwprintf(out, cap, T(S_DUR_H), min / 60);
	out[cap - 1] = 0;
}

/* The colour of a window, by the order of the windows the pings open. */
static DWORD windowColour(const PingWindow* w, int k)
{
	int j, nth = 0;

	if (w[k].ping < 0) return C_OWN;
	for (j = 0; j < k; j++) if (w[j].ping >= 0) nth++;
	return WIN_COLOURS[nth % 4];
}

static void boldLabel(const wchar_t* text, int x, int y, int w)
{
	HWND c = ctl(hPing, WC_STATICW, text, SS_LEFT | SS_NOPREFIX, x, y, w, 20, -1);
	SendMessageW(c, WM_SETFONT, (WPARAM)uiFont(px(96), 1), FALSE);
}

/* A time picker showing hours and minutes only. */
static HWND timePicker(int x, int y, int id)
{
	HWND c = ctl(hPing, DATETIMEPICK_CLASSW, L"", WS_TABSTOP | DTS_TIMEFORMAT | DTS_UPDOWN, x, y, 88, 26, id);
	SendMessageW(c, DTM_SETFORMATW, 0, (LPARAM)L"HH':'mm");
	return c;
}

static void setPicker(int id, int minutes)
{
	SYSTEMTIME st;

	GetLocalTime(&st);
	st.wHour = (WORD)((minutes / 60) % 24);
	st.wMinute = (WORD)(minutes % 60);
	st.wSecond = st.wMilliseconds = 0;
	SendDlgItemMessageW(hPing, id, DTM_SETSYSTEMTIME, GDT_VALID, (LPARAM)&st);
}

static int getPicker(int id)
{
	SYSTEMTIME st;

	if (SendDlgItemMessageW(hPing, id, DTM_GETSYSTEMTIME, 0, (LPARAM)&st) != GDT_VALID) return 0;
	return st.wHour * 60 + st.wMinute;
}

/* ------------------------------------------------------------------ the state shown */

/* The list, the pickers, the buttons and the clock, from gEdit. */
static void refresh(void)
{
	HWND lb = GetDlgItem(hPing, ID_P_LIST);
	int i;

	SendMessageW(lb, WM_SETREDRAW, FALSE, 0);
	SendMessageW(lb, LB_RESETCONTENT, 0, 0);
	for (i = 0; i < gEdit.n; i++) SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)i);
	if (gSel >= gEdit.n) gSel = gEdit.n - 1;
	SendMessageW(lb, LB_SETCURSEL, (WPARAM)gSel, 0);
	SendMessageW(lb, WM_SETREDRAW, TRUE, 0);
	InvalidateRect(lb, NULL, TRUE);
	if (gSel >= 0) setPicker(ID_P_TIME, gEdit.at[gSel]);
	EnableWindow(GetDlgItem(hPing, ID_P_TIME), gSel >= 0);
	EnableWindow(GetDlgItem(hPing, ID_P_REMOVE), gSel >= 0);
	EnableWindow(GetDlgItem(hPing, ID_P_ADD), gEdit.n < MAX_PINGS);
	InvalidateRect(hClock, NULL, FALSE);
}

/* After a time changed: sorted again, and the ping that moved stays selected. */
static void retidy(int keepMinute)
{
	int i;

	pingTidy(&gEdit);
	gSel = -1;
	for (i = 0; i < gEdit.n; i++) if (gEdit.at[i] == keepMinute) gSel = i;
	refresh();
}

/* Moves the selected ping; refused when another ping is already at that minute. A ping put
 * exactly on the hour a window ends goes one minute later, after the reset. */
static void movePing(int minute)
{
	PingWindow w[MAX_WINDOWS];
	int i, k, n;

	if (gSel < 0) return;
	minute = ((minute % DAY_MIN) + DAY_MIN) % DAY_MIN;
	n = pingWindows(&gEdit, 1, w, MAX_WINDOWS, NULL);
	for (k = 0; k < n; k++)
		if (w[k].ping != gSel && w[k].end % DAY_MIN == minute) minute++;
	for (i = 0; i < gEdit.n; i++) if (i != gSel && gEdit.at[i] == minute) return;
	gEdit.at[gSel] = minute;
	retidy(minute);
}

static void addPing(int minute)
{
	int i;

	if (gEdit.n >= MAX_PINGS) return;
	minute = ((minute % DAY_MIN) + DAY_MIN) % DAY_MIN;
	for (i = 0; i < gEdit.n; i++) if (gEdit.at[i] == minute) return;
	gEdit.at[gEdit.n++] = minute;
	retidy(minute);
}

static void statusText(int taskCode)
{
	wchar_t a[200], b[300], when[32], detail[200], retry[16];
	int what;

	if (taskCode) _snwprintf(a, 200, T(S_PING_TASK_FAIL), taskCode);
	else lstrcpynW(a, T(pingTaskExists() ? S_PING_TASK_ON : S_PING_TASK_OFF), 200);
	a[199] = 0;
	if (!pingLastLine(when, 32, &what, detail, 200, retry, 16)) lstrcpynW(b, T(S_PING_NONE), 300);
	else if (what == PING_SENT) _snwprintf(b, 300, T(S_PING_LAST_SENT), when);
	else if (what == PING_OPEN && retry[0]) _snwprintf(b, 300, T(S_PING_LAST_RETRY), when, detail, retry);
	else if (what == PING_OPEN) _snwprintf(b, 300, T(S_PING_LAST_OPEN), when, detail);
	else _snwprintf(b, 300, T(S_PING_LAST_FAIL), when, detail);
	b[299] = 0;
	{
		wchar_t both[520];
		_snwprintf(both, 520, L"%ls  %ls", a, b);
		both[519] = 0;
		SetDlgItemTextW(hPing, ID_P_STATUS, both);
	}
}

/* ------------------------------------------------------------------ the clock */

typedef struct {
	float cx, cy, rOuter, rWork, rWin;
} Dial;

static Dial dialOf(HWND w)
{
	RECT rc;
	Dial d;
	float size;

	GetClientRect(w, &rc);
	size = (float)(rc.right < rc.bottom ? rc.right : rc.bottom);
	d.cx = rc.right / 2.0f;
	d.cy = rc.bottom / 2.0f;
	d.rOuter = size / 2 - S(2);
	d.rWork = d.rOuter - S(40);
	d.rWin = d.rOuter - S(70);
	return d;
}

static float angleOf(int minute) { return minute * 360.0f / DAY_MIN - 90.0f; }

static void pointAt(const Dial* d, int minute, float r, float* x, float* y)
{
	double a = angleOf(minute) * 3.14159265358979 / 180.0;
	*x = d->cx + (float)(r * cos(a));
	*y = d->cy + (float)(r * sin(a));
}

static void arc(GpGraphics* g, const Dial* d, float r, float width, DWORD colour, int from, int to, int round)
{
	GpPen* pen = NULL;

	if (to <= from) return;
	if (GdipCreatePen1(colour, width, UNIT_PIXEL, &pen)) return;
	if (round) { GdipSetPenStartCap(pen, CAP_ROUND); GdipSetPenEndCap(pen, CAP_ROUND); }
	GdipDrawArc(g, pen, d->cx - r, d->cy - r, 2 * r, 2 * r, angleOf(from), (to - from) * 360.0f / DAY_MIN);
	GdipDeletePen(pen);
}

static void dot(GpGraphics* g, float x, float y, float r, DWORD fill, DWORD ring, float ringWidth)
{
	GpBrush* b = NULL;
	GpPen* pen = NULL;

	if (!GdipCreateSolidFill(fill, &b)) { GdipFillEllipse(g, b, x - r, y - r, 2 * r, 2 * r); GdipDeleteBrush(b); }
	if (ringWidth > 0 && !GdipCreatePen1(ring, ringWidth, UNIT_PIXEL, &pen))
	{
		GdipDrawEllipse(g, pen, x - r, y - r, 2 * r, 2 * r);
		GdipDeletePen(pen);
	}
}

static void label(GpGraphics* g, GpFontFamily* fam, const wchar_t* t, float x, float y, float w, float h, float size, int bold, DWORD c)
{
	GpFont* f = NULL;
	GpBrush* b = NULL;
	GpStringFormat* fmt = NULL;
	GpRectF r = { x, y, w, h };

	if (!fam || GdipCreateFont(fam, size, bold ? FONT_BOLD : 0, UNIT_PIXEL, &f)) return;
	if (!GdipCreateSolidFill(c, &b) && !GdipCreateStringFormat(0, LANG_NEUTRAL, &fmt))
	{
		GdipSetStringFormatAlign(fmt, ALIGN_CENTER);
		GdipSetStringFormatLineAlign(fmt, ALIGN_CENTER);
		GdipDrawString(g, t, -1, f, &r, fmt, b);
	}
	if (fmt) GdipDeleteStringFormat(fmt);
	if (b) GdipDeleteBrush(b);
	GdipDeleteFont(f);
}

static DWORD argb(COLORREF c) { return 0xFF000000 | ((DWORD)GetRValue(c) << 16) | ((DWORD)GetGValue(c) << 8) | GetBValue(c); }

/* An arc of [from, to) minutes that may pass midnight, cut where it does. */
static void dayArc(GpGraphics* g, const Dial* d, float r, float width, DWORD colour, int from, int to)
{
	int k;

	for (k = -1; k <= 1; k++)
	{
		int a = from + k * DAY_MIN, b = to + k * DAY_MIN;
		arc(g, d, r, width, colour, a < 0 ? 0 : a, b > DAY_MIN ? DAY_MIN : b, 0);
	}
}

static void paintClock(HWND w, HDC dc)
{
	PingWindow win[MAX_WINDOWS];
	int opens[MAX_PINGS];
	GpGraphics* g = NULL;
	GpFontFamily* fam = NULL;
	Dial d = dialOf(w);
	DWORD text = argb(GetSysColor(COLOR_WINDOWTEXT)), dim = argb(GetSysColor(COLOR_GRAYTEXT));
	int n, k, h, fresh, without;
	float band = (float)S(22);

	if (GdipCreateFromHDC(dc, &g)) return;
	GdipSetSmoothingMode(g, SMOOTH_AA);
	GdipSetTextRenderingHint(g, TEXT_CLEAR);   /* ClearType: the clock is painted on an opaque background */
	fam = textFamily();
	GdipGraphicsClear(g, argb(GetSysColor(COLOR_WINDOW)));

	/* the face, the hours and their numbers */
	dot(g, d.cx, d.cy, d.rOuter, C_FACE, 0, 0);
	for (h = 0; h < 24; h++)
	{
		float x1, y1, x2, y2;
		GpPen* pen = NULL;
		pointAt(&d, h * 60, d.rOuter - S(4), &x1, &y1);
		pointAt(&d, h * 60, d.rOuter - S(h % 3 ? 8 : 11), &x2, &y2);
		if (!GdipCreatePen1(C_TICK, (float)S(h % 3 ? 1 : 2), UNIT_PIXEL, &pen)) { GdipDrawLine(g, pen, x1, y1, x2, y2); GdipDeletePen(pen); }
		if (h % 3 == 0)
		{
			wchar_t t[4];
			_snwprintf(t, 4, L"%d", h);
			t[3] = 0;
			pointAt(&d, h * 60, d.rOuter - S(22), &x1, &y1);
			label(g, fam, t, x1 - S(14), y1 - S(10), (float)S(28), (float)S(20), (float)S(12), h % 6 == 0, dim);
		}
	}

	/* the working hours: a green band with a handle at each end */
	arc(g, &d, d.rWork, (float)S(8), FAINT(C_WORK), 0, DAY_MIN, 0);
	arc(g, &d, d.rWork, (float)S(8), C_WORK, gEdit.workFrom, gEdit.workTo, 1);

	/* the windows: faint all along, bright over the working hours, a gap at each reset */
	n = gEdit.enabled ? pingWindows(&gEdit, 1, win, MAX_WINDOWS, opens) : pingWindows(&gEdit, 0, win, MAX_WINDOWS, NULL);
	for (k = 0; k < n; k++)
	{
		DWORD c = windowColour(win, k);
		int s = win[k].start + 2, e = win[k].end - 2, day;
		dayArc(g, &d, d.rWin, band, FADE(c), s, e);
		for (day = -1; day <= 1; day++)
		{
			int a = gEdit.workFrom + day * DAY_MIN, b = gEdit.workTo + day * DAY_MIN;
			int lo = s > a ? s : a, hi = e < b ? e : b;
			if (hi > lo) dayArc(g, &d, d.rWin, band, c, lo, hi);
		}
	}
	for (h = 0; h < 2; h++)
	{
		int m = h ? gEdit.workTo : gEdit.workFrom;
		float x, y;
		pointAt(&d, m, d.rWork, &x, &y);
		dot(g, x, y, (float)S(7), 0xFFFFFFFF, C_WORK, (float)S(2));
	}

	/* the pings */
	if (gEdit.enabled)
		for (k = 0; k < gEdit.n; k++)
		{
			float x, y;
			DWORD c = opens[k] >= 0 ? windowColour(win, opens[k]) : C_OWN;
			pointAt(&d, gEdit.at[k], d.rWin, &x, &y);
			dot(g, x, y, (float)S(k == gSel ? 10 : 8), c, 0xFFFFFFFF, (float)S(k == gSel ? 3 : 2));
		}

	/* now */
	{
		SYSTEMTIME st;
		float x1, y1, x2, y2;
		GpPen* pen = NULL;
		GetLocalTime(&st);
		pointAt(&d, st.wHour * 60 + st.wMinute, d.rWin - band / 2 - S(4), &x1, &y1);
		pointAt(&d, st.wHour * 60 + st.wMinute, d.rOuter - S(2), &x2, &y2);
		if (!GdipCreatePen1(C_NOW, (float)S(2), UNIT_PIXEL, &pen))
		{
			GdipSetPenStartCap(pen, CAP_ROUND);
			GdipSetPenEndCap(pen, CAP_ROUND);
			GdipDrawLine(g, pen, x1, y1, x2, y2);
			GdipDeletePen(pen);
		}
	}

	/* the middle: how many fresh limits the working day sees */
	fresh = pingFreshLimits(&gEdit, gEdit.enabled);
	without = pingFreshLimits(&gEdit, 0);
	{
		wchar_t t[64];
		float r = d.rWin - band / 2 - S(6);
		_snwprintf(t, 64, L"%d", fresh);
		t[63] = 0;
		label(g, fam, t, d.cx - r, d.cy - S(66), 2 * r, (float)S(52), (float)S(44), 1,
		      fresh > without ? C_WORK : text);
		label(g, fam, T(S_PING_FRESH), d.cx - r, d.cy - S(12), 2 * r, (float)S(38), (float)S(12), 0, text);
		_snwprintf(t, 64, T(S_PING_WITHOUT), without);
		t[63] = 0;
		label(g, fam, t, d.cx - r, d.cy + S(26), 2 * r, (float)S(20), (float)S(11), 0, dim);
		{
			/* the time of this computer, which the pings and the hand of the clock follow */
			SYSTEMTIME st;
			wchar_t hm[8];
			GetLocalTime(&st);
			hhmm(st.wHour * 60 + st.wMinute, hm, 8);
			_snwprintf(t, 64, T(S_PING_NOW), hm);
			t[63] = 0;
			label(g, fam, t, d.cx - r, d.cy + S(46), 2 * r, (float)S(20), (float)S(11), 1, C_NOW);
		}
	}
	if (fam) GdipDeleteFontFamily(fam);
	GdipDeleteGraphics(g);
}

/* The minute of the day under a point, and its distance from the centre. */
static int minuteAt(const Dial* d, int x, int y, float* dist)
{
	double dx = x - d->cx, dy = y - d->cy, a = atan2(dy, dx) * 180.0 / 3.14159265358979 + 90.0;

	if (a < 0) a += 360.0;
	*dist = (float)sqrt(dx * dx + dy * dy);
	return (int)(a * DAY_MIN / 360.0 + 0.5) % DAY_MIN;
}

static int closeTo(const Dial* d, int minute, float r, int x, int y, int reach)
{
	float px, py;

	pointAt(d, minute, r, &px, &py);
	return (px - x) * (px - x) + (py - y) * (py - y) <= (float)(reach * reach);
}

static int snap(int m, int step) { return ((m + step / 2) / step * step) % DAY_MIN; }

static void clockPress(HWND w, int x, int y, int dbl)
{
	Dial d = dialOf(w);
	float dist;
	int k, m = minuteAt(&d, x, y, &dist);

	SetFocus(GetDlgItem(hPing, ID_P_LIST));
	if (closeTo(&d, gEdit.workFrom, d.rWork, x, y, S(12))) gDrag = 2;
	else if (closeTo(&d, gEdit.workTo % DAY_MIN, d.rWork, x, y, S(12))) gDrag = 3;
	else if (gEdit.enabled)
	{
		for (k = 0; k < gEdit.n; k++)
			if (closeTo(&d, gEdit.at[k], d.rWin, x, y, S(13))) { gSel = k; gDrag = 1; refresh(); break; }
		if (!gDrag && dbl && dist > d.rWin - S(24) && dist < d.rWork + S(12)) addPing(snap(m, 5));
	}
	if (gDrag) SetCapture(w);
}

static void clockDrag(HWND w, int x, int y)
{
	Dial d = dialOf(w);
	float dist;
	int m = minuteAt(&d, x, y, &dist);

	if (gDrag == 1) { if (gSel >= 0 && snap(m, 5) != gEdit.at[gSel]) movePing(snap(m, 5)); return; }
	m = snap(m, 15);
	if (gDrag == 2 && m < gEdit.workTo - 15) { gEdit.workFrom = m; setPicker(ID_P_FROM, m); }
	else if (gDrag == 3)
	{
		if (m == 0) m = DAY_MIN;
		if (m > gEdit.workFrom + 15) { gEdit.workTo = m; setPicker(ID_P_TO, m); }
	}
	InvalidateRect(hClock, NULL, FALSE);
	InvalidateRect(GetDlgItem(hPing, ID_P_LIST), NULL, TRUE);
}

static LRESULT CALLBACK clockProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT:
	{
		PAINTSTRUCT ps;
		RECT rc;
		HDC dc = BeginPaint(w, &ps), mem = CreateCompatibleDC(dc);
		HBITMAP bmp, old;
		GetClientRect(w, &rc);
		bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
		old = (HBITMAP)SelectObject(mem, bmp);
		paintClock(w, mem);
		BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
		SelectObject(mem, old);
		DeleteObject(bmp);
		DeleteDC(mem);
		EndPaint(w, &ps);
		return 0;
	}
	case WM_LBUTTONDOWN:
	case WM_LBUTTONDBLCLK:
		clockPress(w, (short)LOWORD(lp), (short)HIWORD(lp), msg == WM_LBUTTONDBLCLK);
		return 0;
	case WM_MOUSEMOVE:
		if (gDrag) clockDrag(w, (short)LOWORD(lp), (short)HIWORD(lp));
		return 0;
	case WM_LBUTTONUP:
	case WM_CAPTURECHANGED:
		if (gDrag) { gDrag = 0; ReleaseCapture(); refresh(); }
		return 0;
	}
	return DefWindowProcW(w, msg, wp, lp);
}

/* ------------------------------------------------------------------ the list */

static void drawItem(const DRAWITEMSTRUCT* di)
{
	PingWindow win[MAX_WINDOWS];
	int opens[MAX_PINGS], k = (int)di->itemID, sel = (di->itemState & ODS_SELECTED) != 0;
	wchar_t at[8], a[8], b[8], dur[32], line[200];
	RECT r = di->rcItem, sw;
	HBRUSH br;
	int dpi = (int)GetDpiForWindow(hPing);
	DWORD c;

	FillRect(di->hDC, &r, GetSysColorBrush(sel ? COLOR_HIGHLIGHT : COLOR_WINDOW));
	if (k < 0 || k >= gEdit.n) return;
	pingWindows(&gEdit, 1, win, MAX_WINDOWS, opens);
	c = opens[k] >= 0 ? windowColour(win, opens[k]) : C_OWN;
	SetRect(&sw, r.left + S(6), r.top + S(7), r.left + S(18), r.bottom - S(7));
	br = CreateSolidBrush(RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF));
	FillRect(di->hDC, &sw, br);
	DeleteObject(br);

	hhmm(gEdit.at[k], at, 8);
	if (opens[k] >= 0)
	{
		const PingWindow* pw = &win[opens[k]];
		hhmm(pw->start, a, 8);
		hhmm(pw->end, b, 8);
		duration(pw->work, dur, 32);
		_snwprintf(line, 200, T(S_PING_ITEM), a, b, dur);
	}
	else lstrcpynW(line, T(S_PING_IDLE), 200);
	line[199] = 0;
	SetBkMode(di->hDC, TRANSPARENT);
	SetTextColor(di->hDC, GetSysColor(sel ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
	SelectObject(di->hDC, uiFont(dpi, 1));
	r.left += S(26);
	DrawTextW(di->hDC, at, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
	SelectObject(di->hDC, uiFont(dpi, 0));
	r.left += S(52);
	if (!sel) SetTextColor(di->hDC, GetSysColor(opens[k] >= 0 ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
	DrawTextW(di->hDC, line, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
	if (di->itemState & ODS_FOCUS) DrawFocusRect(di->hDC, &di->rcItem);
}

/* ------------------------------------------------------------------ the window */

static void enableAll(void)
{
	static const int ids[] = { ID_P_LIST, ID_P_TIME, ID_P_ADD, ID_P_REMOVE, ID_P_SUGGEST };
	size_t k;
	int d;

	for (k = 0; k < sizeof(ids) / sizeof(ids[0]); k++) EnableWindow(GetDlgItem(hPing, ids[k]), gEdit.enabled);
	for (d = 0; d < 7; d++) EnableWindow(GetDlgItem(hPing, ID_P_DAY0 + d), gEdit.enabled);
	if (gEdit.enabled) refresh();
	InvalidateRect(hClock, NULL, FALSE);
}

/* The schedule first: the plan is kept, and shown on the widget, only once Windows accepted it. */
static void pingOk(void)
{
	PingPlan before = gPing;
	int code;

	if (gEdit.enabled && !gEdit.days) { MessageBoxW(hPing, T(S_PING_NEED_DAY), L"Faro", MB_OK | MB_ICONWARNING); return; }
	if (gEdit.enabled && !gEdit.n) { MessageBoxW(hPing, T(S_PING_NEED_TIME), L"Faro", MB_OK | MB_ICONWARNING); return; }
	gPing = gEdit;
	code = pingApply();
	if (code)
	{
		gPing = before;
		statusText(code);
		return;                         /* stays open, saying why */
	}
	if (memcmp(&before, &gPing, sizeof(gPing))) pingDropRetry();   /* it was worked out from the old plan */
	pingSave();
	relayout();                         /* the badge on the widget */
	pingWindowClose();
}

static void onCommand(int id, int code)
{
	if (id >= ID_P_DAY0 && id < ID_P_DAY0 + 7)
	{
		int bit = 1 << (id - ID_P_DAY0);
		gEdit.days = IsDlgButtonChecked(hPing, id) == BST_CHECKED ? gEdit.days | bit : gEdit.days & ~bit;
		return;
	}
	switch (id)
	{
	case ID_P_ON:
		gEdit.enabled = IsDlgButtonChecked(hPing, ID_P_ON) == BST_CHECKED;
		if (gEdit.enabled && !gEdit.n) { pingSuggest(&gEdit); gSel = 0; }
		enableAll();
		break;
	case ID_P_LIST:
		if (code == LBN_SELCHANGE) { gSel = (int)SendDlgItemMessageW(hPing, ID_P_LIST, LB_GETCURSEL, 0, 0); refresh(); }
		break;
	case ID_P_ADD:
		addPing(gSel >= 0 ? gEdit.at[gSel] + 60 : gEdit.workFrom);
		break;
	case ID_P_REMOVE:
		if (gSel >= 0)
		{
			memmove(&gEdit.at[gSel], &gEdit.at[gSel + 1], sizeof(int) * (size_t)(gEdit.n - gSel - 1));
			gEdit.n--;
			refresh();
		}
		break;
	case ID_P_SUGGEST:
		pingSuggest(&gEdit);
		gSel = 0;
		refresh();
		break;
	case IDOK: pingOk(); break;
	case IDCANCEL: pingWindowClose(); break;
	}
}

static void onPickerChanged(int id)
{
	int m = getPicker(id);

	if (id == ID_P_TIME) { if (gSel >= 0 && m != gEdit.at[gSel]) movePing(m); return; }
	if (id == ID_P_FROM) gEdit.workFrom = m;
	else gEdit.workTo = m ? m : DAY_MIN;
	if (gEdit.workTo <= gEdit.workFrom)
	{
		gEdit.workTo = gEdit.workFrom + 15 > DAY_MIN ? DAY_MIN : gEdit.workFrom + 15;
		setPicker(ID_P_TO, gEdit.workTo % DAY_MIN);
	}
	InvalidateRect(hClock, NULL, FALSE);
	InvalidateRect(GetDlgItem(hPing, ID_P_LIST), NULL, TRUE);
}

static LRESULT CALLBACK pingProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
	LRESULT res;

	if (layoutMessage(w, msg, wp, lp, &res)) return res;
	switch (msg)
	{
	case WM_CTLCOLORSTATIC:
		return ctlColour(wp, lp);
	case WM_DPICHANGED:
		SendDlgItemMessageW(w, ID_P_LIST, LB_SETITEMHEIGHT, 0, S(28));
		return 0;
	case WM_COMMAND:
		onCommand(LOWORD(wp), HIWORD(wp));
		return 0;
	case WM_NOTIFY:
	{
		NMHDR* h = (NMHDR*)lp;
		if (h->code == DTN_DATETIMECHANGE) onPickerChanged((int)h->idFrom);
		return 0;
	}
	case WM_MEASUREITEM:
		((MEASUREITEMSTRUCT*)lp)->itemHeight = (UINT)S(28);
		return TRUE;
	case WM_DRAWITEM:
		drawItem((const DRAWITEMSTRUCT*)lp);
		return TRUE;
	case WM_TIMER:
		InvalidateRect(hClock, NULL, FALSE);   /* the hand of the clock */
		return 0;
	case WM_CLOSE:
		pingWindowClose();
		return 0;
	}
	return DefWindowProcW(w, msg, wp, lp);
}

void pingWindowClose(void)
{
	HWND owner;

	if (!hPing) return;
	owner = GetWindow(hPing, GW_OWNER);
	if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
	DestroyWindow(hPing);
	hPing = hClock = NULL;
}

int pingDialogMessage(MSG* m)
{
	return hPing && IsDialogMessageW(hPing, m);
}

void pingWindow(HWND owner)
{
	static int registered;
	int d;

	if (hPing) { SetForegroundWindow(hPing); return; }
	if (!registered)
	{
		WNDCLASSEXW wc;
		ZeroMemory(&wc, sizeof(wc));
		wc.cbSize = sizeof(wc);
		wc.hInstance = gInst;
		wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
		wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
		wc.lpfnWndProc = pingProc;
		wc.lpszClassName = PING_CLASS;
		RegisterClassExW(&wc);
		wc.style = CS_DBLCLKS;
		wc.lpfnWndProc = clockProc;
		wc.lpszClassName = CLOCK_CLASS;
		RegisterClassExW(&wc);
		registered = 1;
	}
	gEdit = gPing;
	gSel = gEdit.n ? 0 : -1;
	gDrag = 0;

	hPing = makeWindow(PING_CLASS, T(S_PING_TITLE), owner, owner, NULL, 760, 604);
	if (!hPing) return;

	ctl(hPing, WC_BUTTONW, T(S_PING_ON), WS_TABSTOP | BS_AUTOCHECKBOX, 20, 14, 720, 24, ID_P_ON);
	CheckDlgButton(hPing, ID_P_ON, gEdit.enabled ? BST_CHECKED : BST_UNCHECKED);
	hClock = ctl(hPing, CLOCK_CLASS, L"", 0, 20, 50, 330, 330, ID_P_CLOCK);

	boldLabel(T(S_PING_DAYS), 372, 50, 360);
	for (d = 0; d < 7; d++)
	{
		ctl(hPing, WC_BUTTONW, T(S_DAY_MON + d), WS_TABSTOP | BS_AUTOCHECKBOX | (d ? 0 : WS_GROUP), 372 + d * 53, 74, 52, 24, ID_P_DAY0 + d);
		CheckDlgButton(hPing, ID_P_DAY0 + d, (gEdit.days >> d) & 1 ? BST_CHECKED : BST_UNCHECKED);
	}

	boldLabel(T(S_PING_HOURS), 372, 112, 360);
	timePicker(372, 134, ID_P_FROM);
	ctl(hPing, WC_STATICW, T(S_PING_TO), SS_CENTER | SS_NOPREFIX, 462, 138, 30, 20, -1);
	timePicker(494, 134, ID_P_TO);
	setPicker(ID_P_FROM, gEdit.workFrom);
	setPicker(ID_P_TO, gEdit.workTo % DAY_MIN);

	boldLabel(T(S_PING_TIMES), 372, 174, 360);
	ctl(hPing, WC_LISTBOXW, L"", WS_TABSTOP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
	    372, 196, 368, 148, ID_P_LIST);
	timePicker(372, 352, ID_P_TIME);
	ctl(hPing, WC_BUTTONW, T(S_PING_ADD), WS_TABSTOP | BS_PUSHBUTTON, 466, 351, 88, 28, ID_P_ADD);
	ctl(hPing, WC_BUTTONW, T(S_BTN_REMOVE), WS_TABSTOP | BS_PUSHBUTTON, 559, 351, 88, 28, ID_P_REMOVE);
	ctl(hPing, WC_BUTTONW, T(S_PING_SUGGEST), WS_TABSTOP | BS_PUSHBUTTON, 652, 351, 88, 28, ID_P_SUGGEST);

	dimText(ctl(hPing, WC_STATICW, T(S_PING_HELP), SS_LEFT | SS_NOPREFIX, 20, 396, 720, 96, -1));
	ctl(hPing, WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, 20, 498, 720, 44, ID_P_STATUS);
	statusText(0);

	ctl(hPing, WC_BUTTONW, T(S_BTN_OK), WS_TABSTOP | BS_DEFPUSHBUTTON, 536, 560, 100, 28, IDOK);
	ctl(hPing, WC_BUTTONW, T(S_BTN_CANCEL), WS_TABSTOP | BS_PUSHBUTTON, 640, 560, 100, 28, IDCANCEL);

	refresh();
	enableAll();
	SetTimer(hPing, 1, 60000, NULL);
	layoutRemember(hPing);
	EnableWindow(owner, FALSE);
	ShowWindow(hPing, SW_SHOW);
	SetFocus(GetDlgItem(hPing, ID_P_ON));
}
