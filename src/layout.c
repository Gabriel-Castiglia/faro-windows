/**
  layout.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  What the windows (Settings, a computer, Session pings, About) share: how they and their
  controls are made, and resizing. Each is laid out at its designed size; that size is also its
  smallest, so no text is ever cut. It grows by a third at most (past that a window is only
  empty space around stretched controls), and never past the work area of the screen it is on: a
  border or a corner dragged past the edge of that screen stops there. When the window grows,
  its controls are spread over the new size: their places and widths follow it, a list, a clock
  or a long text grows with it, and a one-line control keeps its height. A window that moves to a
  screen of another scale takes that scale, with its controls and their fonts.
**/

#include "faro.h"

#define LAYOUT_PROP L"FaroLayout"
#define MAX_KIDS    96
#define GROW_MAX    135             /* the largest size, in percent of the designed one */
#define MAX_DPIS    8               /* scales whose fonts are kept */

enum { KID_LINE = 0, KID_GROW, KID_SQUARE };

typedef struct {
	HWND h;
	RECT r;                             /* where it was put, at the designed size */
	int kind;
} Kid;

typedef struct {
	HWND owner;
	SIZE client;                        /* the designed client size */
	SIZE window;                        /* the same, as a window size: the smallest one */
	int dpi;                            /* the scale all of these are in */
	int n;
	Kid kid[MAX_KIDS];
} Layout;

/* ------------------------------------------------------------------ building blocks */

static int gDpi = 96;                   /* of the window made last */

int monitorInfoOf(HWND w, MONITORINFO* mi)
{
	ZeroMemory(mi, sizeof(*mi));
	mi->cbSize = sizeof(*mi);
	return GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), mi) != 0;
}

static RECT workArea(HWND w)
{
	MONITORINFO mi;

	monitorInfoOf(w, &mi);
	return mi.rcWork;
}

static int dpiOf(HWND w)
{
	int dpi = (int)GetDpiForWindow(w);
	return dpi > 0 ? dpi : 96;
}

/* Made once per scale and kept for the life of the program: windows open at the same time share
 * them, so none can be deleted when another window is made. */
HFONT uiFont(int dpi, int bold)
{
	static struct { int dpi; HFONT font[2]; } made[MAX_DPIS];
	static int n;
	NONCLIENTMETRICSW ncm;
	int i;

	for (i = 0; i < n; i++) if (made[i].dpi == dpi) return made[i].font[bold != 0];
	if (n == MAX_DPIS) return made[0].font[bold != 0];
	ZeroMemory(&ncm, sizeof(ncm));
	ncm.cbSize = sizeof(ncm);
	SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, (UINT)dpi);
	made[n].dpi = dpi;
	made[n].font[0] = CreateFontIndirectW(&ncm.lfMessageFont);
	ncm.lfMessageFont.lfWeight = FW_SEMIBOLD;
	made[n].font[1] = CreateFontIndirectW(&ncm.lfMessageFont);
	return made[n++].font[bold != 0];
}

int px(int v) { return MulDiv(v, gDpi, 96); }

HWND ctl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id)
{
	HWND c = CreateWindowExW(!wcscmp(cls, WC_EDITW) ? WS_EX_CLIENTEDGE : 0, cls, text, WS_CHILD | WS_VISIBLE | style,
	                         px(x), px(y), px(w), px(h), parent, (HMENU)(INT_PTR)id, gInst, NULL);
	SendMessageW(c, WM_SETFONT, (WPARAM)uiFont(gDpi, 0), FALSE);
	return c;
}

static void setIcons(HWND w, int dpi)
{
	SendMessageW(w, WM_SETICON, ICON_BIG, (LPARAM)appIcon(GetSystemMetricsForDpi(SM_CXICON, (UINT)dpi)));
	SendMessageW(w, WM_SETICON, ICON_SMALL, (LPARAM)appIcon(GetSystemMetricsForDpi(SM_CXSMICON, (UINT)dpi)));
}

HWND makeWindow(const wchar_t* cls, const wchar_t* title, HWND owner, HWND anchor, const RECT* at, int cw, int ch)
{
	DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN | WS_THICKFRAME;
	RECT want, r;
	HWND w;
	int x, y, ww, wh;

	gDpi = dpiOf(anchor);
	SetRect(&want, 0, 0, px(cw), px(ch));
	AdjustWindowRectExForDpi(&want, style, FALSE, WS_EX_DLGMODALFRAME, (UINT)gDpi);
	ww = want.right - want.left;
	wh = want.bottom - want.top;
	if (at) { x = at->left; y = at->top; }
	else
	{
		RECT work = workArea(anchor);
		GetWindowRect(anchor, &r);
		x = (r.left + r.right) / 2 - ww / 2;
		y = (r.top + r.bottom) / 2 - wh / 2;
		if (x + ww > work.right) x = work.right - ww;
		if (y + wh > work.bottom) y = work.bottom - wh;
		if (x < work.left) x = work.left;
		if (y < work.top) y = work.top;
	}
	w = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, cls, title, style, x, y, ww, wh, owner, NULL, gInst, NULL);
	if (w) setIcons(w, gDpi);
	return w;
}

void dimText(HWND c) { SetWindowLongPtrW(c, GWLP_USERDATA, 1); }

/* Static texts and check boxes on the window colour, like the rest of the window. */
LRESULT ctlColour(WPARAM wp, LPARAM lp)
{
	HDC dc = (HDC)wp;
	int dim = GetWindowLongPtrW((HWND)lp, GWLP_USERDATA) == 1;

	SetBkColor(dc, GetSysColor(COLOR_WINDOW));
	SetTextColor(dc, GetSysColor(dim ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
	return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
}

/* ------------------------------------------------------------------ resizing */

/* A list, a clock or a text of several lines grows in both directions; the rest keeps its
 * height. */
static int kindOf(HWND c, const RECT* r)
{
	wchar_t cls[32];

	GetClassNameW(c, cls, 32);
	if (!wcscmp(cls, WC_LISTVIEWW) || !wcscmp(cls, WC_LISTBOXW)) return KID_GROW;
	if (!wcscmp(cls, L"FaroPingClock")) return KID_SQUARE;
	if ((!wcscmp(cls, WC_STATICW) || !wcscmp(cls, WC_LINK)) && r->bottom - r->top > MulDiv(36, (int)GetDpiForWindow(c), 96))
		return KID_GROW;
	return KID_LINE;
}

static BOOL CALLBACK rememberKid(HWND c, LPARAM lp)
{
	Layout* l = (Layout*)lp;
	HWND parent = GetParent(c);

	/* the window's own controls only: the parts of a control (a list's header, the arrows of a
	 * time picker) move with it, and moving them on their own would undo the whole move */
	if (l->n >= MAX_KIDS || parent != l->owner) return TRUE;
	GetWindowRect(c, &l->kid[l->n].r);
	MapWindowPoints(NULL, parent, (POINT*)&l->kid[l->n].r, 2);
	l->kid[l->n].h = c;
	l->kid[l->n].kind = kindOf(c, &l->kid[l->n].r);
	l->n++;
	return TRUE;
}

/* The designed layout of w, taken from where its controls are now; call it when they are all
 * made, before the window is shown. The window is made no larger than its screen. */
void layoutRemember(HWND w)
{
	Layout* l = (Layout*)GetPropW(w, LAYOUT_PROP);
	RECT c, win, work;
	int dpi;

	if (!l && (l = (Layout*)calloc(1, sizeof(Layout))) == NULL) return;
	l->n = 0;
	l->owner = w;
	GetClientRect(w, &c);
	GetWindowRect(w, &win);
	l->client.cx = c.right;
	l->client.cy = c.bottom;
	l->window.cx = win.right - win.left;
	l->window.cy = win.bottom - win.top;
	l->dpi = gDpi;
	EnumChildWindows(w, rememberKid, (LPARAM)l);
	SetPropW(w, LAYOUT_PROP, l);
	/* focus marks stay hidden until the keyboard is used, as in the windows of Windows itself */
	SendMessageW(w, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS | UISF_HIDEACCEL), 0);
	/* it may stand on a screen of another scale than the one it was made for */
	dpi = dpiOf(w);
	if (dpi != l->dpi)
	{
		win.right = win.left + MulDiv(l->window.cx, dpi, l->dpi);
		win.bottom = win.top + MulDiv(l->window.cy, dpi, l->dpi);
		SendMessageW(w, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), (LPARAM)&win);
	}
	work = workArea(w);
	if (l->window.cx > work.right - work.left || l->window.cy > work.bottom - work.top)
		SetWindowPos(w, NULL, work.left, work.top, min(l->window.cx, work.right - work.left),
		             min(l->window.cy, work.bottom - work.top), SWP_NOZORDER | SWP_NOACTIVATE);
}

/* A border or corner being dragged (edge is a WMSZ_* value): the sides it moves stay inside the
 * work area, and the window stays between minW x minH and maxW x maxH (no larger than the work
 * area), the difference taken from the side being dragged so the other one stays put. */
void layoutClampSizing(int edge, RECT* r, const RECT* work, int minW, int minH, int maxW, int maxH)
{
	int left = edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT;
	int right = edge == WMSZ_RIGHT || edge == WMSZ_TOPRIGHT || edge == WMSZ_BOTTOMRIGHT;
	int top = edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT;
	int bottom = edge == WMSZ_BOTTOM || edge == WMSZ_BOTTOMLEFT || edge == WMSZ_BOTTOMRIGHT;

	maxW = min(maxW, work->right - work->left);
	maxH = min(maxH, work->bottom - work->top);
	minW = min(minW, maxW);
	minH = min(minH, maxH);
	if (left && r->left < work->left) r->left = work->left;
	if (right && r->right > work->right) r->right = work->right;
	if (top && r->top < work->top) r->top = work->top;
	if (bottom && r->bottom > work->bottom) r->bottom = work->bottom;
	if (r->right - r->left < minW) { if (left) r->left = r->right - minW; else r->right = r->left + minW; }
	if (r->bottom - r->top < minH) { if (top) r->top = r->bottom - minH; else r->bottom = r->top + minH; }
	if (r->right - r->left > maxW) { if (left) r->left = r->right - maxW; else r->right = r->left + maxW; }
	if (r->bottom - r->top > maxH) { if (top) r->top = r->bottom - maxH; else r->bottom = r->top + maxH; }
}

/* The controls spread over the client size cw x ch. */
static void spread(HWND w, const Layout* l, int cw, int ch)
{
	HDWP d = BeginDeferWindowPos(l->n);
	int k;

	for (k = 0; k < l->n; k++)
	{
		const Kid* c = &l->kid[k];
		int x = MulDiv(c->r.left, cw, l->client.cx), wd = MulDiv(c->r.right, cw, l->client.cx) - x;
		int h = c->r.bottom - c->r.top, y;
		if (c->kind == KID_LINE) y = MulDiv(c->r.top + h / 2, ch, l->client.cy) - h / 2;
		else
		{
			y = MulDiv(c->r.top, ch, l->client.cy);
			h = MulDiv(c->r.bottom, ch, l->client.cy) - y;
		}
		if (c->kind == KID_SQUARE)
		{
			int side = min(wd, h);
			x += (wd - side) / 2;
			y += (h - side) / 2;
			wd = h = side;
		}
		if (d) d = DeferWindowPos(d, c->h, NULL, x, y, wd, h, SWP_NOZORDER | SWP_NOACTIVATE);
	}
	if (d) EndDeferWindowPos(d);
	InvalidateRect(w, NULL, TRUE);
}

/* The whole layout at another scale: the designed places and sizes, the fonts and the icons. */
static void rescale(HWND w, Layout* l, int dpi)
{
	HFONT bold = uiFont(l->dpi, 1);
	RECT want;
	int k;

	for (k = 0; k < l->n; k++)
	{
		Kid* c = &l->kid[k];
		c->r.left = MulDiv(c->r.left, dpi, l->dpi);
		c->r.top = MulDiv(c->r.top, dpi, l->dpi);
		c->r.right = MulDiv(c->r.right, dpi, l->dpi);
		c->r.bottom = MulDiv(c->r.bottom, dpi, l->dpi);
		SendMessageW(c->h, WM_SETFONT, (WPARAM)uiFont(dpi, (HFONT)SendMessageW(c->h, WM_GETFONT, 0, 0) == bold), FALSE);
	}
	l->client.cx = MulDiv(l->client.cx, dpi, l->dpi);
	l->client.cy = MulDiv(l->client.cy, dpi, l->dpi);
	SetRect(&want, 0, 0, l->client.cx, l->client.cy);
	AdjustWindowRectExForDpi(&want, (DWORD)GetWindowLongPtrW(w, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(w, GWL_EXSTYLE), (UINT)dpi);
	l->window.cx = want.right - want.left;
	l->window.cy = want.bottom - want.top;
	l->dpi = dpi;
	setIcons(w, dpi);
}

/* The part of a window procedure that resizing needs: 1 (and *result) when it handled msg. */
int layoutMessage(HWND w, UINT msg, WPARAM wp, LPARAM lp, LRESULT* result)
{
	Layout* l = (Layout*)GetPropW(w, LAYOUT_PROP);
	RECT work;

	if (!l) return 0;
	switch (msg)
	{
	case WM_GETMINMAXINFO:
	{
		MINMAXINFO* mm = (MINMAXINFO*)lp;
		work = workArea(w);
		mm->ptMinTrackSize.x = min(l->window.cx, work.right - work.left);
		mm->ptMinTrackSize.y = min(l->window.cy, work.bottom - work.top);
		mm->ptMaxTrackSize.x = min(MulDiv(l->window.cx, GROW_MAX, 100), work.right - work.left);
		mm->ptMaxTrackSize.y = min(MulDiv(l->window.cy, GROW_MAX, 100), work.bottom - work.top);
		*result = 0;
		return 1;
	}
	case WM_SIZING:
		work = workArea(w);
		layoutClampSizing((int)wp, (RECT*)lp, &work, l->window.cx, l->window.cy,
		                  MulDiv(l->window.cx, GROW_MAX, 100), MulDiv(l->window.cy, GROW_MAX, 100));
		*result = TRUE;
		return 1;
	case WM_SIZE:
		if (wp != SIZE_MINIMIZED) spread(w, l, LOWORD(lp), HIWORD(lp));
		return 0;                       /* the window may do more on its own */
	case WM_DPICHANGED:
	{
		const RECT* r = (const RECT*)lp;    /* the place and size Windows suggests at the new scale */
		RECT c;
		rescale(w, l, HIWORD(wp));
		SetWindowPos(w, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
		GetClientRect(w, &c);
		spread(w, l, c.right, c.bottom);   /* also when the window kept its size */
		return 0;                       /* the window may do more on its own */
	}
	case WM_NCDESTROY:
		RemovePropW(w, LAYOUT_PROP);
		free(l);
		return 0;
	}
	return 0;
}
