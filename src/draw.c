/**
  draw.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Painting the widget. It is drawn with GDI+ into a 32-bit bitmap with an alpha channel and
  handed to a layered window, so its rounded corners and its text blend with whatever is
  behind it. One block per computer: the name and the plan, a bar for the 5-hour session and
  one for the week, a line saying how fresh the numbers are, and a two-ring gauge (the week
  outside, the session inside).
**/

#include "faro.h"

#include <math.h>

#define PARGB32        0x000E200B      /* PixelFormat32bppPARGB */
#define TRIM_ELLIPSIS  3
#define NO_WRAP        0x00001000

/* The colours of each theme, as ARGB: dark (Night, Ocean, Retro dark, High contrast black) and light
 * (Paper, Sand, Retro light, High contrast white). The green, amber and red of the light ones are darker,
 * so they read on a light background. The two Retro themes are drawn like an old handheld's screen: hard
 * pixels, no smoothing, a monospaced font, square corners, a framed panel, and bars and rings made of
 * blocks. The two High contrast themes are solid black or white, with every text at full strength and
 * colours bright enough to stand out on them. */
typedef struct { DWORD back, text, dim, track, green, amber, red, hover; int pixel; } Theme;

static const Theme THEMES[THEME_COUNT] = {
	{ 0xDE181A20, 0xFFE8EAED, 0xFFAEB4BF, 0xFF3A3F4A, 0xFF5CC98A, 0xFFF2B84B, 0xFFFF6B6B, 0x30FFFFFF, 0 },   /* Night */
	{ 0xE60F1E2E, 0xFFE6F0FA, 0xFF9FB3C8, 0xFF2A3F55, 0xFF4FD1A5, 0xFFF5C04A, 0xFFFF7A7A, 0x30FFFFFF, 0 },   /* Ocean */
	{ 0xF2FAFAF7, 0xFF1F2328, 0xFF5F6670, 0xFFDADDE2, 0xFF2E9E62, 0xFFB57B06, 0xFFD64545, 0x18000000, 0 },   /* Paper */
	{ 0xF2F4EBDD, 0xFF3A2E22, 0xFF7A6A58, 0xFFE0D3BF, 0xFF3C8F5A, 0xFFAD6F0C, 0xFFC44536, 0x18000000, 0 },   /* Sand */
	{ 0xFF0E1A12, 0xFFB8F0A0, 0xFF6E9E62, 0xFF24402A, 0xFF7EE070, 0xFFF0C850, 0xFFF06048, 0x3058F070, 1 },   /* Retro dark: tinted by the highlight colour, blue unless another is chosen */
	{ 0xFFF8F8F0, 0xFF282830, 0xFF686878, 0xFFD8D8D0, 0xFF30A048, 0xFFD08818, 0xFFD83830, 0x20282830, 1 },   /* Retro light */
	{ 0xFF000000, 0xFFFFFFFF, 0xFFE0E0E0, 0xFF5C5C5C, 0xFF3CFF78, 0xFFFFD600, 0xFFFF5A5A, 0x50FFFFFF, 0 },   /* High contrast black */
	{ 0xFFFFFFFF, 0xFF000000, 0xFF242424, 0xFFA8A8A8, 0xFF006B2C, 0xFF8A5800, 0xFFB0001E, 0x30000000, 0 },   /* High contrast white */
};


/* The colour sets chosen in Settings (gPalette; 0: the theme's own): low, middle and high use,
 * each for a dark and for a light background. Retro dark takes its tint from the low colour, and
 * uses Blue, yellow, red unless another set is chosen. */
enum { TINT_GREEN, TINT_BLUE, TINT_CYAN, TINT_TEAL, TINT_PURPLE };
typedef struct { DWORD low[2], mid[2], high[2]; int tint; } Palette;

static const Palette PALETTES[PALETTE_COUNT] = {
	{ { 0, 0 }, { 0, 0 }, { 0, 0 }, TINT_BLUE },                                                       /* the theme's */
	{ { 0xFF5CC98A, 0xFF2E9E62 }, { 0xFFF2B84B, 0xFFB57B06 }, { 0xFFFF6B6B, 0xFFD64545 }, TINT_GREEN },    /* green, yellow, red */
	{ { 0xFF5AA8FF, 0xFF2F6FD0 }, { 0xFFF2B84B, 0xFFB57B06 }, { 0xFFFF6B6B, 0xFFD64545 }, TINT_BLUE },     /* blue, yellow, red */
	{ { 0xFF5AA8FF, 0xFF2F6FD0 }, { 0xFFFF9040, 0xFFD06010 }, { 0xFFFF6B6B, 0xFFD64545 }, TINT_BLUE },     /* blue, orange, red */
	{ { 0xFF5AD8F0, 0xFF1A8CAA }, { 0xFFF2D04B, 0xFFA88A06 }, { 0xFFF070D0, 0xFFB03090 }, TINT_CYAN },     /* cyan, yellow, magenta */
	{ { 0xFF3CC8B0, 0xFF16907E }, { 0xFFFF9040, 0xFFD06010 }, { 0xFFFF7EB6, 0xFFC8407E }, TINT_TEAL },     /* teal, orange, pink */
	{ { 0xFFB48CFF, 0xFF7A4CC8 }, { 0xFFFF9040, 0xFFD06010 }, { 0xFFFF6B6B, 0xFFD64545 }, TINT_PURPLE },   /* purple, orange, red */
};

/* Retro dark in each tint: back, text, dim, track. */
static const DWORD TINTS[][4] = {
	{ 0xFF0E1A12, 0xFFB8F0A0, 0xFF6E9E62, 0xFF24402A },   /* green */
	{ 0xFF0C1428, 0xFFB0D4FF, 0xFF6C8CC0, 0xFF1E2E50 },   /* blue */
	{ 0xFF0A1A20, 0xFFA8ECF8, 0xFF5E9EAE, 0xFF1A3A44 },   /* cyan */
	{ 0xFF0A1A18, 0xFFA0F0E0, 0xFF5EA096, 0xFF1A3C38 },   /* teal */
	{ 0xFF160E24, 0xFFD8C4FF, 0xFF8C78B8, 0xFF30244A },   /* purple */
};

/* The theme as drawn now: its own colours, with the colour set and the tint chosen in Settings. */
static const Theme* themeNow(void)
{
	static Theme now;
	int t = gTheme >= 0 && gTheme < THEME_COUNT ? gTheme : 0, pal = gPalette > 0 && gPalette < PALETTE_COUNT ? gPalette : 0;
	DWORD b;
	int light;

	now = THEMES[t];
	b = now.back;
	light = ((b >> 16) & 255) + ((b >> 8) & 255) + (b & 255) > 384;
	if (pal == 0 && t == THEME_RETRO_DARK) pal = 2;
	if (pal > 0)
	{
		now.green = PALETTES[pal].low[light];
		now.amber = PALETTES[pal].mid[light];
		now.red = PALETTES[pal].high[light];
		now.hover = (now.green & 0x00FFFFFF) | (light ? 0x28000000 : 0x30000000);
	}
	if (t == THEME_RETRO_DARK)
	{
		const DWORD* c = TINTS[PALETTES[pal].tint];
		now.back = c[0]; now.text = c[1]; now.dim = c[2]; now.track = c[3];
	}
	return &now;
}

#define TH        (themeNow())
#define C_BACK    (backColour())
#define C_TEXT    (TH->text)
#define C_DIM     (TH->dim)
#define C_TRACK   (TH->track)
#define C_GREEN   (TH->green)
#define C_AMBER   (TH->amber)
#define C_RED     (TH->red)
#define C_HOVER   (TH->hover)
#define PIXEL     (TH->pixel)
#define MONO_SHRINK 0.86f          /* the monospaced font is wider: a little smaller, so the lines fit */

/* The panel's colour: the theme's, at the opacity chosen in Settings (0: the theme's own). */
static DWORD backColour(void)
{
	DWORD c = TH->back;
	return gOpacity > 0 ? (c & 0x00FFFFFF) | ((DWORD)(gOpacity * 255 / 100) << 24) : c;
}

/* layout, in device-independent pixels */
#define W_WIDTH    460
#define PAD_X      14
#define HEAD_H     30
#define BLOCK_H    78               /* a block with the session and the week; each model adds a row */
#define ROW_H      19
#define BLOCK_GAP  10
#define BAR_W      110
#define RING       76
#define BTN        24

ULONG_PTR gGdipToken;
int gHover = HIT_NONE;
static RECT gBtn[HIT_COUNT];            /* where the header buttons of the widget (not its copies) were last painted */

/* ------------------------------------------------------------------ small helpers */

typedef struct {
	GpGraphics* g;
	float s;                            /* scale: pixels per device-independent pixel */
	GpFontFamily *text, *icons;
	int keep;                           /* the places of the buttons are kept in gBtn */
} Painter;

/* A button of the header, in DIPs. */
static void placeButton(const Painter* p, int hit, float x, float w)
{
	if (p->keep) SetRect(&gBtn[hit], (int)(x * p->s), (int)(6 * p->s), (int)((x + w) * p->s), (int)((6 + BTN) * p->s));
}

/* While the block of a computer that is switched off is painted, every colour is the theme's grey
 * at part of its strength. */
static int gFaded;

static DWORD shade(DWORD c) { return gFaded ? (C_DIM & 0x00FFFFFF) | 0x90000000 : c; }

static DWORD colourFor(double p) { return shade(p >= 80 ? C_RED : p >= 50 ? C_AMBER : C_GREEN); }

/* A filled rectangle on whole pixels; in DIPs. */
static void fillRect(Painter* p, float x, float y, float w, float h, DWORD c)
{
	GpBrush* b = NULL;
	float x0 = floorf(x * p->s + 0.5f), y0 = floorf(y * p->s + 0.5f);

	if (GdipCreateSolidFill(c, &b)) return;
	GdipFillRectangle(p->g, b, x0, y0, floorf((x + w) * p->s + 0.5f) - x0, floorf((y + h) * p->s + 0.5f) - y0);
	GdipDeleteBrush(b);
}

/* A filled rectangle with round corners of radius r (square in the Retro themes); all in DIPs. */
static void fillRound(Painter* p, float x, float y, float w, float h, float r, DWORD c)
{
	GpPath* path = NULL;
	GpBrush* b = NULL;
	float d = 2 * r;

	if (PIXEL) { fillRect(p, x, y, w, h, c); return; }
	x *= p->s; y *= p->s; w *= p->s; h *= p->s; d *= p->s;
	if (GdipCreatePath(0, &path) || GdipCreateSolidFill(c, &b)) goto done;
	if (d > h) d = h;
	if (d > w) d = w;
	GdipAddPathArc(path, x, y, d, d, 180, 90);
	GdipAddPathArc(path, x + w - d, y, d, d, 270, 90);
	GdipAddPathArc(path, x + w - d, y + h - d, d, d, 0, 90);
	GdipAddPathArc(path, x, y + h - d, d, d, 90, 90);
	GdipClosePathFigure(path);
	GdipFillPath(p->g, b, path);
done:
	if (b) GdipDeleteBrush(b);
	if (path) GdipDeletePath(path);
}

/* Text in a box: one line, cut with an ellipsis when it does not fit. size is in DIPs. */
static void text(Painter* p, const wchar_t* t, float x, float y, float w, float h, float size, int bold,
                 DWORD c, int align, GpFontFamily* family)
{
	GpFont* f = NULL;
	GpBrush* b = NULL;
	GpStringFormat* fmt = NULL;
	GpRectF r;

	if (!t || !*t) return;
	if (PIXEL && !family) size *= MONO_SHRINK;
	if (GdipCreateFont(family ? family : p->text, size * p->s, bold ? FONT_BOLD : FONT_REGULAR, UNIT_PIXEL, &f)) return;
	if (!GdipCreateSolidFill(c, &b) && !GdipCreateStringFormat(NO_WRAP, LANG_NEUTRAL, &fmt))
	{
		GdipSetStringFormatAlign(fmt, align);
		GdipSetStringFormatLineAlign(fmt, ALIGN_CENTER);
		GdipSetStringFormatTrimming(fmt, TRIM_ELLIPSIS);
		r.X = x * p->s; r.Y = y * p->s; r.Width = w * p->s; r.Height = h * p->s;
		GdipDrawString(p->g, t, -1, f, &r, fmt, b);
	}
	if (fmt) GdipDeleteStringFormat(fmt);
	if (b) GdipDeleteBrush(b);
	GdipDeleteFont(f);
}

/* The width a line of text takes, in DIPs. */
static float textWidth(Painter* p, const wchar_t* t, float size, int bold)
{
	GpFont* f = NULL;
	GpStringFormat* fmt = NULL;
	GpRectF lay = { 0, 0, 10000, 1000 }, got = { 0, 0, 0, 0 };

	if (PIXEL) size *= MONO_SHRINK;
	if (GdipCreateFont(p->text, size * p->s, bold ? FONT_BOLD : FONT_REGULAR, UNIT_PIXEL, &f)) return 0;
	if (!GdipCreateStringFormat(NO_WRAP, LANG_NEUTRAL, &fmt))
		GdipMeasureString(p->g, t, -1, f, &lay, fmt, &got, NULL, NULL);
	if (fmt) GdipDeleteStringFormat(fmt);
	GdipDeleteFont(f);
	return got.Width / p->s;
}

/* A ring around (cx, cy): the grey track, and the arc of the percentage from the top, clockwise. */
static void ring(Painter* p, float cx, float cy, float radius, float width, int has, double pct)
{
	GpPen* pen = NULL;
	float r = (radius - width / 2) * p->s, x = cx * p->s - r, y = cy * p->s - r;

	if (PIXEL)
	{
		/* 24 blocks of 15 degrees, as many lit as the percentage reaches */
		int k, lit = has && pct > 0 ? (int)ceil((pct > 100 ? 100 : pct) * 24 / 100) : 0;
		for (k = 0; k < 24; k++)
			if (!GdipCreatePen1(k < lit ? colourFor(pct) : C_TRACK, width * p->s, UNIT_PIXEL, &pen))
			{
				GdipDrawArc(p->g, pen, x, y, 2 * r, 2 * r, -90 + k * 15.0f + 1.5f, 12);
				GdipDeletePen(pen);
			}
		return;
	}
	if (!GdipCreatePen1(C_TRACK, width * p->s, UNIT_PIXEL, &pen))
	{
		GdipDrawEllipse(p->g, pen, x, y, 2 * r, 2 * r);
		GdipDeletePen(pen);
	}
	if (!has || pct <= 0) return;
	if (pct > 100) pct = 100;
	if (!GdipCreatePen1(colourFor(pct), width * p->s, UNIT_PIXEL, &pen))
	{
		GdipSetPenStartCap(pen, CAP_ROUND);
		GdipSetPenEndCap(pen, CAP_ROUND);
		GdipDrawArc(p->g, pen, x, y, 2 * r, 2 * r, -90, (float)(pct * 3.6 > 359.9 ? 359.9 : pct * 3.6));
		GdipDeletePen(pen);
	}
}

/* One bar row: a label, the bar, and "NN %   resets ...". */
static void barRow(Painter* p, float x, float y, float labelW, const wchar_t* label, int has, double pct,
                   long long reset, int weekly)
{
	wchar_t right[96], when[64];
	float bx = x + labelW + 8;
	double v = has ? (pct < 0 ? 0 : pct > 100 ? 100 : pct) : 0;

	text(p, label, x, y, labelW, 18, 11, 0, shade(C_DIM), ALIGN_NEAR, NULL);
	if (PIXEL)
	{
		/* 11 blocks of 10 DIPs, as many lit as the percentage reaches */
		int k, lit = v > 0 ? (int)ceil(v * 11 / 100) : 0;
		for (k = 0; k < 11; k++) fillRect(p, bx + k * 10.0f, y + 4, 8, 10, k < lit ? colourFor(v) : C_TRACK);
	}
	else
	{
		fillRound(p, bx, y + 5.5f, BAR_W, 7, 3.5f, C_TRACK);
		if (v > 0) fillRound(p, bx, y + 5.5f, (float)(BAR_W * v / 100), 7, 3.5f, colourFor(v));
	}
	formatReset(reset, weekly, when, 64);
	if (has) _snwprintf(right, 96, L"%.0f %%   %ls", pct, when);
	else lstrcpynW(right, T(weekly ? S_NO_DATA : S_NO_SESSION), 96);
	right[95] = 0;
	text(p, right, bx + BAR_W + 8, y, W_WIDTH - PAD_X - RING - 12 - (bx + BAR_W + 8), 18, 11, 0, shade(C_TEXT), ALIGN_NEAR, NULL);
}

/* ------------------------------------------------------------------ the widget */

static void header(Painter* p)
{
	static const wchar_t* glyph[HIT_PINGS] = { L"", L"\xE72C", L"\xE713", L"\xE921", L"\xE8BB" };
	float x = W_WIDTH - PAD_X - 4 * BTN, titleW = textWidth(p, T(S_WINDOW_TITLE), 14, 1), badgeW, bx;
	wchar_t badge[64];
	int i, on = gPing.enabled && gPing.n && gPing.days;

	/* the session pings' badge, just before the buttons: a dot (filled when they are on) and the
	 * time of the next one */
	pingBadge(badge, 64);
	badgeW = textWidth(p, badge, 10, 0) + 22;
	bx = x - badgeW - 6;
	placeButton(p, HIT_PINGS, bx, badgeW);
	if (gHover == HIT_PINGS) fillRound(p, bx, 6, badgeW, BTN, 5, C_HOVER);
	fillRound(p, bx + 6, 14, 8, 8, 4, on ? C_GREEN : C_TRACK);
	text(p, badge, bx + 18, 8, badgeW - 18, 20, 10, 0, on ? C_TEXT : C_DIM, ALIGN_NEAR, NULL);

	text(p, T(S_WINDOW_TITLE), PAD_X, 8, 120, 20, 14, 1, C_TEXT, ALIGN_NEAR, NULL);
	text(p, T(S_RING_LEGEND), PAD_X + titleW + 10, 8, bx - PAD_X - titleW - 14, 20, 10, 0, C_DIM, ALIGN_NEAR, NULL);
	for (i = HIT_REFRESH; i < HIT_PINGS; i++, x += BTN)
	{
		placeButton(p, i, x, BTN);
		if (gHover == i) fillRound(p, x, 6, BTN, BTN, 5, C_HOVER);
		text(p, glyph[i], x, 6, BTN, BTN, 10, 0, i == HIT_CLOSE && gHover == i ? C_RED : C_DIM, ALIGN_CENTER, p->icons);
	}
}

static float blockHeight(int i) { return BLOCK_H + ROW_H * (float)gUse[i].nModels; }

static void block(Painter* p, int i, float y)
{
	const Source* s = &gSrc[i];
	const Usage* u = &gUse[i];
	wchar_t line[320];
	float nameW, labelW, rowY, cx = W_WIDTH - PAD_X - RING / 2.0f, cy = y + blockHeight(i) / 2.0f;
	DWORD c;
	int sev, k;

	gFaded = u->off;
	nameW = textWidth(p, s->name, 12, 1);
	if (nameW > 220) nameW = 220;
	text(p, s->name, PAD_X, y, nameW + 2, 20, 12, 1, shade(C_TEXT), ALIGN_NEAR, NULL);
	if (u->plan[0]) text(p, u->plan, PAD_X + nameW + 8, y, 160, 20, 11, 0, shade(C_DIM), ALIGN_NEAR, NULL);

	/* the labels share one width: the widest of them */
	labelW = textWidth(p, T(S_ROW_SESSION), 11, 0);
	if (textWidth(p, T(S_ROW_WEEK), 11, 0) > labelW) labelW = textWidth(p, T(S_ROW_WEEK), 11, 0);
	for (k = 0; k < u->nModels; k++)
		if (textWidth(p, u->model[k].name, 11, 0) > labelW) labelW = textWidth(p, u->model[k].name, 11, 0);
	labelW = labelW < 64 ? 64 : labelW > 110 ? 110 : labelW + 2;
	barRow(p, PAD_X, y + 21, labelW, T(S_ROW_SESSION), u->hasS5h, u->s5h, u->s5hReset, 0);
	barRow(p, PAD_X, y + 21 + ROW_H, labelW, T(S_ROW_WEEK), u->hasWeek, u->week, u->weekReset, 1);
	rowY = y + 21 + 2 * ROW_H;
	for (k = 0; k < u->nModels; k++, rowY += ROW_H)
		barRow(p, PAD_X, rowY, labelW, u->model[k].name, 1, u->model[k].pct, u->model[k].reset, 1);

	sev = sourceStatus(i, line, 320);
	c = sev == 2 ? C_RED : sev == 1 ? C_AMBER : shade(C_DIM);
	text(p, line, PAD_X, rowY + 1, W_WIDTH - 2 * PAD_X - RING - 8, 16, 10, 0, c, ALIGN_NEAR, NULL);

	ring(p, cx, cy, RING / 2.0f - 1, 9, u->hasWeek, u->week);
	ring(p, cx, cy, RING / 2.0f - 13, 8, u->hasS5h, u->s5h);
	if (u->hasS5h) _snwprintf(line, 32, L"%.0f%%", u->s5h);
	else lstrcpyW(line, L"\x2014");
	text(p, line, cx - 25, cy - 9, 50, 18, 10, 1, shade(C_TEXT), ALIGN_CENTER, NULL);
	gFaded = 0;
}

static wchar_t gStatus[200];          /* a line under the header: an update being downloaded */

static float statusHeight(void) { return gStatus[0] ? 20.0f : 0.0f; }

void setStatusText(const wchar_t* s)
{
	lstrcpynW(gStatus, s ? s : L"", 200);
	relayout();
}

/* The whole height, in DIPs. */
static float layoutHeight(void)
{
	float h = HEAD_H + 6 + statusHeight();
	int i;

	if (gSrcCount == 0) return h + 30;
	for (i = 0; i < gSrcCount; i++) h += blockHeight(i) + BLOCK_GAP;
	return h - BLOCK_GAP + 12;
}

/* The face of the widget into a ready-made graphics. */
static void paintAll(Painter* p)
{
	float y = HEAD_H + 6, h = layoutHeight();
	int i;

	GdipGraphicsClear(p->g, 0);
	fillRound(p, 0, 0, W_WIDTH, h, 12, C_BACK);
	if (PIXEL)
	{
		/* the frame of an old dialog box: a thick line, and a thin one inside it */
		DWORD a = (C_BACK & 0xFF000000) | (C_TEXT & 0x00FFFFFF);
		fillRect(p, 2, 2, W_WIDTH - 4, 3, a);
		fillRect(p, 2, h - 5, W_WIDTH - 4, 3, a);
		fillRect(p, 2, 2, 3, h - 4, a);
		fillRect(p, W_WIDTH - 5, 2, 3, h - 4, a);
		a = (C_BACK & 0xFF000000) | (C_DIM & 0x00FFFFFF);
		fillRect(p, 7, 7, W_WIDTH - 14, 1, a);
		fillRect(p, 7, h - 8, W_WIDTH - 14, 1, a);
		fillRect(p, 7, 7, 1, h - 14, a);
		fillRect(p, W_WIDTH - 8, 7, 1, h - 14, a);
	}
	header(p);
	if (gStatus[0]) { text(p, gStatus, PAD_X, y - 4, W_WIDTH - 2 * PAD_X, 18, 10, 0, C_AMBER, ALIGN_NEAR, NULL); y += statusHeight(); }
	if (gSrcCount == 0) text(p, T(S_EMPTY), PAD_X, y, W_WIDTH - 2 * PAD_X, 22, 11, 0, C_DIM, ALIGN_NEAR, NULL);
	for (i = 0; i < gSrcCount; y += blockHeight(i) + BLOCK_GAP, i++) block(p, i, y);
}

static GpFontFamily* family(const wchar_t* const* names)
{
	GpFontFamily* f = NULL;

	for (; *names; names++)
		if (!GdipCreateFontFamilyFromName(*names, NULL, &f)) return f;
	return NULL;
}

GpFontFamily* textFamily(void)
{
	static const wchar_t* const latin[] = { L"Segoe UI", L"Tahoma", NULL };
	static const wchar_t* const japanese[] = { L"Yu Gothic UI", L"Meiryo UI", L"Segoe UI", NULL };

	return family(gLang == LANG_JP ? japanese : latin);
}

static void painterClose(Painter* p, GpBitmap* bmp)
{
	if (p->text) GdipDeleteFontFamily(p->text);
	if (p->icons) GdipDeleteFontFamily(p->icons);
	if (p->g) GdipDeleteGraphics(p->g);
	GdipDisposeImage(bmp);
}

/* A painter over a fresh bitmap of w x h pixels whose memory is `bits` (top-down PARGB). */
static int painterOpen(Painter* p, GpBitmap** bmp, int w, int h, BYTE* bits, float scale)
{
	static const wchar_t* const icons[] = { L"Segoe Fluent Icons", L"Segoe MDL2 Assets", NULL };
	static const wchar_t* const mono[] = { L"Consolas", L"Lucida Console", L"Courier New", NULL };
	static const wchar_t* const monoJapanese[] = { L"MS UI Gothic", L"MS Gothic", NULL };   /* narrower: the lines fit */

	ZeroMemory(p, sizeof(*p));
	p->s = scale;
	if (GdipCreateBitmapFromScan0(w, h, w * 4, PARGB32, bits, bmp)) return 0;
	if (GdipGetImageGraphicsContext(*bmp, &p->g)) { GdipDisposeImage(*bmp); return 0; }
	GdipSetSmoothingMode(p->g, PIXEL ? SMOOTH_NONE : SMOOTH_AA);
	GdipSetTextRenderingHint(p->g, PIXEL ? TEXT_PIXEL : TEXT_AA);
	if (PIXEL) p->text = family(gLang == LANG_JP ? monoJapanese : mono);
	else p->text = textFamily();
	p->icons = family(icons);
	if (!p->text) { painterClose(p, *bmp); return 0; }
	return 1;
}

void paintWidget(HWND w, float scale)
{
	int pw = (int)ceilf(W_WIDTH * scale), ph = (int)ceilf(layoutHeight() * scale);
	BITMAPINFO bi;
	BYTE* bits = NULL;
	HDC screen, mem;
	HBITMAP dib;
	HGDIOBJ old;
	Painter p;
	GpBitmap* bmp;

	ZeroMemory(&bi, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = pw;
	bi.bmiHeader.biHeight = -ph;        /* top-down, as GDI+ expects the rows */
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	screen = GetDC(NULL);
	mem = CreateCompatibleDC(screen);
	dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
	if (dib && bits)
	{
		old = SelectObject(mem, dib);
		if (painterOpen(&p, &bmp, pw, ph, bits, scale))
		{
			POINT src = { 0, 0 };
			SIZE size = { pw, ph };
			BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
			RECT r;

			p.keep = w == hMain;        /* clicks are looked up in the widget's own places */
			paintAll(&p);
			painterClose(&p, bmp);
			GetWindowRect(w, &r);
			{
				POINT at = { r.left, r.top };
				UpdateLayeredWindow(w, screen, &at, &size, mem, &src, 0, &bf, ULW_ALPHA);
			}
		}
		SelectObject(mem, old);
	}
	if (dib) DeleteObject(dib);
	DeleteDC(mem);
	ReleaseDC(NULL, screen);
}

RECT buttonRect(int hit) { return gBtn[hit]; }

int hitTest(int x, int y)
{
	POINT pt = { x, y };
	int i;

	for (i = HIT_REFRESH; i < HIT_COUNT; i++)
		if (PtInRect(&gBtn[i], pt)) return i;
	return HIT_NONE;
}

/* The widget as a PNG, for the user guide: drawn off screen, without the hover marks. */
void drawWidgetToPng(const wchar_t* path, float scale)
{
	static const GUID png = { 0x557CF406, 0x1A04, 0x11D3, { 0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E } };
	int pw = (int)ceilf(W_WIDTH * scale), ph = (int)ceilf(layoutHeight() * scale);
	BYTE* bits = (BYTE*)calloc((size_t)pw * ph, 4);
	Painter p;
	GpBitmap* bmp;

	if (!bits) return;
	gHover = HIT_NONE;
	if (painterOpen(&p, &bmp, pw, ph, bits, scale))
	{
		paintAll(&p);
		GdipSaveImageToFile(bmp, path, &png, NULL);
		painterClose(&p, bmp);
	}
	free(bits);
}
