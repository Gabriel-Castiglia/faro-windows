/**
  settings_ui.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The Settings window and the window that adds or edits one computer. Both are made of the
  standard Windows controls in the system's message font, so they follow the keyboard, the
  screen reader and the text size the user chose. Every change applies at once: there is
  nothing to save.
**/

#include "faro.h"

#include <commdlg.h>

#define SETTINGS_CLASS L"FaroSettings"
#define EDITOR_CLASS   L"FaroEditor"
#define ABOUT_CLASS    L"FaroAbout"

enum {
	ID_LIST = 200, ID_ADD, ID_EDIT, ID_REMOVE, ID_UP, ID_DOWN,
	ID_LANG = 210, ID_THEME, ID_ICON, ID_INTERVAL, ID_AUTOSTART, ID_ONTOP, ID_SCREENS, ID_UPDATES, ID_ABOUT, ID_RESETPOS, ID_SCREEN, ID_SIZE, ID_BACK, ID_PALETTE, ID_PINGS,
	ID_NAME = 300, ID_LOCAL, ID_SSH, ID_HOST, ID_USER, ID_PORT, ID_KEY, ID_BROWSE, ID_SYSTEM, ID_TEST, ID_RESULT
};

static const int INTERVALS[] = { 1, 2, 5, 10, 15, 30, 60 };
#define N_INTERVALS ((int)(sizeof(INTERVALS) / sizeof(INTERVALS[0])))
static const int SIZES[] = { 75, 90, 100, 110, 125, 150, 175, 200 };   /* percent, per screen */
#define N_SIZES ((int)(sizeof(SIZES) / sizeof(SIZES[0])))
static const int BACKS[] = { 0, 100, 90, 80, 70, 60, 50, 40, 30 };    /* 0: as the theme; 100: solid */
#define N_BACKS ((int)(sizeof(BACKS) / sizeof(BACKS[0])))
static const int COL_WIDTHS[3] = { 140, 170, 210 };   /* of the list of computers, in DIPs */

static HWND hSet, hEd, hAbout;          /* the windows, when open */
static int gEditIndex;                  /* the computer being edited, -1 for a new one */
static int gTestId;                     /* Source.id of the test running in the editor, 0 = none */
static RECT gScreen[MAX_SCREENS];       /* the screens listed in Settings, as listScreens gave them */
static int gScreens;

static void registerClasses(void);

/* ------------------------------------------------------------------ building blocks */

static HWND label(HWND parent, const wchar_t* text, int x, int y, int w, int h, int bold)
{
	HWND c = ctl(parent, WC_STATICW, text, SS_LEFT | SS_NOPREFIX, x, y, w, h, -1);
	if (bold) SendMessageW(c, WM_SETFONT, (WPARAM)uiFont(px(96), 1), FALSE);
	return c;
}

static HWND button(HWND parent, const wchar_t* text, int x, int y, int w, int id, DWORD style)
{
	return ctl(parent, WC_BUTTONW, text, WS_TABSTOP | style, x, y, w, 28, id);
}

int settingsOpen(void) { return hSet != NULL; }

int settingsDialogMessage(MSG* m)
{
	if (pingDialogMessage(m)) return 1;
	if (hEd && IsDialogMessageW(hEd, m)) return 1;
	if (hAbout && IsDialogMessageW(hAbout, m)) return 1;
	if (hSet && IsWindowEnabled(hSet) && IsDialogMessageW(hSet, m)) return 1;
	return 0;
}

/* ------------------------------------------------------------------ the list of computers */

static void whereText(const Source* s, wchar_t* out, int cap)
{
	if (s->kind == KIND_LOCAL) { lstrcpynW(out, T(S_WHERE_LOCAL), cap); return; }
	if (s->user[0]) _snwprintf(out, cap, s->port != 22 ? L"SSH  %ls@%ls:%d" : L"SSH  %ls@%ls", s->user, s->host, s->port);
	else _snwprintf(out, cap, s->port != 22 ? L"SSH  %ls:%d" : L"SSH  %ls", s->host, s->port);
	out[cap - 1] = 0;
}

static void percent(int has, double v, wchar_t* out, int cap)
{
	if (has) _snwprintf(out, cap, L"%.0f %%", v);
	else lstrcpynW(out, L"\x2014", cap);
	out[cap - 1] = 0;
}

/* " \u00B7 Fable 12 %" for each model limit, after what out already has. */
static void modelsText(int n, const ModelLimit* m, wchar_t* out, int cap)
{
	int k;

	for (k = 0; k < n; k++)
	{
		size_t len = wcslen(out);
		_snwprintf(out + len, (size_t)cap - len, L" \x00B7 %ls %.0f %%", m[k].name, m[k].pct);
		out[cap - 1] = 0;
	}
}

static void stateText(int i, wchar_t* out, int cap)
{
	const Usage* u = &gUse[i];
	wchar_t a[16], b[16];

	if (u->have && !u->errCode)
	{
		percent(u->hasS5h, u->s5h, a, 16);
		percent(u->hasWeek, u->week, b, 16);
		_snwprintf(out, cap, T(S_LIST_STATE), a, b);
		out[cap - 1] = 0;
		modelsText(u->nModels, u->model, out, cap);
	}
	else sourceStatus(i, out, cap);
}

static void fillList(int select)
{
	HWND lv = GetDlgItem(hSet, ID_LIST);
	int i;

	SendMessageW(lv, WM_SETREDRAW, FALSE, 0);
	ListView_DeleteAllItems(lv);
	for (i = 0; i < gSrcCount; i++)
	{
		LVITEMW it;
		wchar_t where[220], state[320];

		ZeroMemory(&it, sizeof(it));
		it.mask = LVIF_TEXT;
		it.iItem = i;
		it.pszText = gSrc[i].name;
		ListView_InsertItem(lv, &it);
		whereText(&gSrc[i], where, 220);
		ListView_SetItemText(lv, i, 1, where);
		stateText(i, state, 320);
		ListView_SetItemText(lv, i, 2, state);
	}
	if (select >= 0 && select < gSrcCount)
	{
		ListView_SetItemState(lv, select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		ListView_EnsureVisible(lv, select, FALSE);
	}
	SendMessageW(lv, WM_SETREDRAW, TRUE, 0);
}

static int selected(void) { return hSet ? ListView_GetNextItem(GetDlgItem(hSet, ID_LIST), -1, LVNI_SELECTED) : -1; }

/* The index of the step nearest to v: faro.ini or the command line may give a number that the
 * window does not offer. */
static int nearest(const int* steps, int n, int v)
{
	int i, best = 0;

	for (i = 1; i < n; i++)
		if (abs(steps[i] - v) < abs(steps[best] - v)) best = i;
	return best;
}

/* The size of the screen chosen in Settings. */
static void showScreenSize(void)
{
	int sc = (int)SendDlgItemMessageW(hSet, ID_SCREEN, CB_GETCURSEL, 0, 0);

	if (sc < 0 || sc >= gScreens) return;
	SendDlgItemMessageW(hSet, ID_SIZE, CB_SETCURSEL, (WPARAM)nearest(SIZES, N_SIZES, screenSize(&gScreen[sc])), 0);
}

/* The buttons that need a selection, or room for one more computer. */
static void enableButtons(void)
{
	int i = selected();

	EnableWindow(GetDlgItem(hSet, ID_ADD), gSrcCount < MAX_SOURCES);
	EnableWindow(GetDlgItem(hSet, ID_EDIT), i >= 0);
	EnableWindow(GetDlgItem(hSet, ID_REMOVE), i >= 0);
	EnableWindow(GetDlgItem(hSet, ID_UP), i > 0);
	EnableWindow(GetDlgItem(hSet, ID_DOWN), i >= 0 && i < gSrcCount - 1);
}

void settingsRefresh(void)
{
	if (!hSet) return;
	SendDlgItemMessageW(hSet, ID_THEME, CB_SETCURSEL, (WPARAM)gTheme, 0);
	fillList(selected());
	enableButtons();
}

/* The list changed: kept in the .ini, shown on the widget and here. */
static void sourcesChanged(int select)
{
	saveSources();
	relayout();
	fillList(select);
	enableButtons();
}

static void moveSource(int from, int to)
{
	Source s = gSrc[from];
	Usage u = gUse[from];

	gSrc[from] = gSrc[to]; gUse[from] = gUse[to];
	gSrc[to] = s; gUse[to] = u;
	sourcesChanged(to);
}

static void removeSource(int i)
{
	wchar_t q[256];

	_snwprintf(q, 256, T(S_CONFIRM_REMOVE), gSrc[i].name);
	q[255] = 0;
	if (MessageBoxW(hSet, q, L"Faro", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
	memmove(&gSrc[i], &gSrc[i + 1], sizeof(Source) * (size_t)(gSrcCount - i - 1));
	memmove(&gUse[i], &gUse[i + 1], sizeof(Usage) * (size_t)(gSrcCount - i - 1));
	gSrcCount--;
	sourcesChanged(i < gSrcCount ? i : gSrcCount - 1);
}

/* ------------------------------------------------------------------ the editor */

static void editorEnable(void)
{
	static const int sshOnly[] = { ID_HOST, ID_USER, ID_PORT, ID_KEY, ID_BROWSE, ID_SYSTEM };
	int ssh = IsDlgButtonChecked(hEd, ID_SSH) == BST_CHECKED;
	size_t k;

	for (k = 0; k < sizeof(sshOnly) / sizeof(sshOnly[0]); k++) EnableWindow(GetDlgItem(hEd, sshOnly[k]), ssh);
}

/* The fields as a Source; 0 (after saying why and putting the cursor there) when one is wrong. */
static int editorRead(Source* s)
{
	wchar_t port[16];

	ZeroMemory(s, sizeof(*s));
	GetDlgItemTextW(hEd, ID_NAME, s->name, 64);
	s->kind = IsDlgButtonChecked(hEd, ID_SSH) == BST_CHECKED ? KIND_SSH : KIND_LOCAL;
	GetDlgItemTextW(hEd, ID_HOST, s->host, 128);
	GetDlgItemTextW(hEd, ID_USER, s->user, 64);
	GetDlgItemTextW(hEd, ID_KEY, s->key, MAX_PATH);
	GetDlgItemTextW(hEd, ID_PORT, port, 16);
	s->port = clampInt(_wtoi(port), 0, 65535);
	s->os = clampInt((int)SendDlgItemMessageW(hEd, ID_SYSTEM, CB_GETCURSEL, 0, 0), OS_AUTO, OS_POSIX);

	if (!s->name[0])
	{
		MessageBoxW(hEd, T(S_ED_NEED_NAME), L"Faro", MB_OK | MB_ICONWARNING);
		SetFocus(GetDlgItem(hEd, ID_NAME));
		return 0;
	}
	if (s->kind == KIND_LOCAL) { s->host[0] = s->user[0] = s->key[0] = 0; s->port = 22; s->os = OS_AUTO; return 1; }
	if (!s->host[0])
	{
		MessageBoxW(hEd, T(S_ED_NEED_HOST), L"Faro", MB_OK | MB_ICONWARNING);
		SetFocus(GetDlgItem(hEd, ID_HOST));
		return 0;
	}
	if (!sshNameValid(s->host, 0) || !sshNameValid(s->user, 1) || wcschr(s->key, L'"'))
	{
		MessageBoxW(hEd, T(S_ED_BAD_NAME), L"Faro", MB_OK | MB_ICONWARNING);
		SetFocus(GetDlgItem(hEd, ID_HOST));
		return 0;
	}
	if (s->port < 1)
	{
		MessageBoxW(hEd, T(S_ED_BAD_PORT), L"Faro", MB_OK | MB_ICONWARNING);
		SetFocus(GetDlgItem(hEd, ID_PORT));
		return 0;
	}
	return 1;
}

/* Whether the editor changed how the computer is reached (its old numbers no longer apply). */
static int sameConnection(const Source* a, const Source* b)
{
	return a->kind == b->kind && !wcscmp(a->host, b->host) && !wcscmp(a->user, b->user) &&
	       !wcscmp(a->key, b->key) && a->port == b->port && a->os == b->os;
}

static void editorClose(void)
{
	gTestId = 0;
	if (hSet) { EnableWindow(hSet, TRUE); SetForegroundWindow(hSet); }
	DestroyWindow(hEd);
	hEd = NULL;
}

static void editorOk(void)
{
	Source s;
	int i = gEditIndex;

	if (!editorRead(&s)) return;
	if (i < 0)
	{
		if (gSrcCount >= MAX_SOURCES) { editorClose(); return; }
		i = gSrcCount++;
		ZeroMemory(&gUse[i], sizeof(gUse[i]));
		s.id = newSourceId();
	}
	else if (!sameConnection(&s, &gSrc[i]))
	{
		ZeroMemory(&gUse[i], sizeof(gUse[i]));
		s.id = newSourceId();           /* a measurement of the old connection still running is ignored */
	}
	else
	{
		s.id = gSrc[i].id;
		s.osFound = gSrc[i].osFound;
	}
	gSrc[i] = s;
	editorClose();
	sourcesChanged(i);
	measureAll();
}

static void editorTest(void)
{
	Source s;

	if (!editorRead(&s)) return;
	s.id = gTestId = newSourceId();
	SetDlgItemTextW(hEd, ID_RESULT, T(S_ED_TESTING));
	EnableWindow(GetDlgItem(hEd, ID_TEST), FALSE);
	if (!probeStart(&s, hMain, WM_APP_TEST))
	{
		gTestId = 0;
		EnableWindow(GetDlgItem(hEd, ID_TEST), TRUE);
		SetDlgItemTextW(hEd, ID_RESULT, T(S_ERR_START));
	}
}

void onTestResult(ProbeResult* r)
{
	wchar_t msg[400], why[260], a[16], b[16];

	if (hEd && r->id == gTestId)
	{
		gTestId = 0;
		EnableWindow(GetDlgItem(hEd, ID_TEST), TRUE);
		if (r->ok)
		{
			percent(r->hasS5h, r->s5h, a, 16);
			percent(r->hasWeek, r->week, b, 16);
			_snwprintf(why, 260, T(S_LIST_STATE), a, b);
			why[259] = 0;
			modelsText(r->nModels, r->model, why, 260);
			_snwprintf(msg, 400, T(S_ED_TEST_OK), r->plan[0] ? r->plan : L"Claude", why);
		}
		else
		{
			Usage u;
			ZeroMemory(&u, sizeof(u));
			u.errCode = r->errCode;
			lstrcpynW(u.errText, r->errText, 200);
			describeError(&u, why, 260);
			_snwprintf(msg, 400, T(S_ED_TEST_FAIL), why);
		}
		msg[399] = 0;
		SetDlgItemTextW(hEd, ID_RESULT, msg);
	}
	free(r);
}

static void editorBrowse(void)
{
	OPENFILENAMEW of;
	wchar_t file[MAX_PATH] = L"", dir[MAX_PATH], filter[128];
	size_t k;

	GetDlgItemTextW(hEd, ID_KEY, file, MAX_PATH);
	if (!ExpandEnvironmentStringsW(L"%USERPROFILE%\\.ssh", dir, MAX_PATH)) dir[0] = 0;
	/* the filter is written with | between its parts; the dialog wants them separated by NULs */
	_snwprintf(filter, 126, L"%ls|*.*|", T(S_KEY_FILTER));
	filter[126] = filter[127] = 0;
	for (k = 0; filter[k]; k++) if (filter[k] == L'|') filter[k] = 0;
	ZeroMemory(&of, sizeof(of));
	of.lStructSize = sizeof(of);
	of.hwndOwner = hEd;
	of.lpstrFilter = filter;
	of.lpstrFile = file;
	of.nMaxFile = MAX_PATH;
	of.lpstrInitialDir = dir[0] ? dir : NULL;
	of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_DONTADDTORECENT | OFN_NOCHANGEDIR;
	if (GetOpenFileNameW(&of)) SetDlgItemTextW(hEd, ID_KEY, file);
}

static LRESULT CALLBACK editorProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
	LRESULT res;

	if (layoutMessage(w, msg, wp, lp, &res)) return res;
	switch (msg)
	{
	case WM_CTLCOLORSTATIC:
		return ctlColour(wp, lp);
	case WM_DPICHANGED:
		return 0;                       /* layoutMessage did it all */
	case WM_COMMAND:
		switch (LOWORD(wp))
		{
		case ID_LOCAL: case ID_SSH: editorEnable(); return 0;
		case ID_BROWSE: editorBrowse(); return 0;
		case ID_TEST: editorTest(); return 0;
		case IDOK: editorOk(); return 0;
		case IDCANCEL: editorClose(); return 0;
		}
		break;
	case WM_CLOSE:
		editorClose();
		return 0;
	}
	return DefWindowProcW(w, msg, wp, lp);
}

static void openEditor(int index)
{
	static const int systems[3] = { S_OS_AUTO, S_OS_WINDOWS, S_OS_POSIX };
	Source s;
	wchar_t port[16];
	HWND c;
	int i;

	if (hEd) { SetForegroundWindow(hEd); return; }
	gEditIndex = index;
	if (index >= 0) s = gSrc[index];
	else
	{
		ZeroMemory(&s, sizeof(s));
		s.kind = KIND_SSH;
		s.port = 22;
	}
	hEd = makeWindow(EDITOR_CLASS, T(index >= 0 ? S_ED_TITLE_EDIT : S_ED_TITLE_ADD), hSet, hSet, NULL, 540, 476);
	if (!hEd) return;

	label(hEd, T(S_ED_NAME), 20, 18, 500, 20, 0);
	ctl(hEd, WC_EDITW, s.name, WS_TABSTOP | ES_AUTOHSCROLL, 20, 40, 300, 26, ID_NAME);
	SendDlgItemMessageW(hEd, ID_NAME, EM_LIMITTEXT, 63, 0);

	label(hEd, T(S_ED_WHERE), 20, 80, 500, 20, 1);
	ctl(hEd, WC_BUTTONW, T(S_ED_LOCAL), WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON, 20, 102, 500, 24, ID_LOCAL);
	ctl(hEd, WC_BUTTONW, T(S_ED_SSH), BS_AUTORADIOBUTTON, 20, 128, 500, 24, ID_SSH);
	CheckRadioButton(hEd, ID_LOCAL, ID_SSH, s.kind == KIND_SSH ? ID_SSH : ID_LOCAL);

	label(hEd, T(S_ED_HOST), 44, 160, 260, 20, 0);
	ctl(hEd, WC_EDITW, s.host, WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL, 44, 182, 250, 26, ID_HOST);
	label(hEd, T(S_ED_USER), 306, 160, 140, 20, 0);
	ctl(hEd, WC_EDITW, s.user, WS_TABSTOP | ES_AUTOHSCROLL, 306, 182, 140, 26, ID_USER);
	label(hEd, T(S_ED_PORT), 458, 160, 62, 20, 0);
	_snwprintf(port, 16, L"%d", s.port ? s.port : 22);
	ctl(hEd, WC_EDITW, port, WS_TABSTOP | ES_NUMBER, 458, 182, 62, 26, ID_PORT);
	SendDlgItemMessageW(hEd, ID_HOST, EM_LIMITTEXT, 127, 0);
	SendDlgItemMessageW(hEd, ID_USER, EM_LIMITTEXT, 63, 0);
	SendDlgItemMessageW(hEd, ID_PORT, EM_LIMITTEXT, 5, 0);

	label(hEd, T(S_ED_KEY), 44, 218, 400, 20, 0);
	ctl(hEd, WC_EDITW, s.key, WS_TABSTOP | ES_AUTOHSCROLL, 44, 240, 360, 26, ID_KEY);
	button(hEd, T(S_ED_BROWSE), 412, 239, 108, ID_BROWSE, BS_PUSHBUTTON);

	label(hEd, T(S_ED_SYSTEM), 44, 278, 140, 20, 0);
	c = ctl(hEd, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 190, 275, 230, 200, ID_SYSTEM);
	for (i = 0; i < 3; i++) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)T(systems[i]));
	SendMessageW(c, CB_SETCURSEL, (WPARAM)s.os, 0);

	dimText(label(hEd, T(S_ED_SSH_HELP), 44, 310, 476, 66, 0));

	button(hEd, T(S_ED_TEST), 20, 386, 108, ID_TEST, BS_PUSHBUTTON);
	ctl(hEd, WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, 138, 384, 382, 40, ID_RESULT);

	button(hEd, T(S_BTN_OK), 316, 436, 100, IDOK, BS_DEFPUSHBUTTON);
	button(hEd, T(S_BTN_CANCEL), 420, 436, 100, IDCANCEL, BS_PUSHBUTTON);

	editorEnable();
	layoutRemember(hEd);
	EnableWindow(hSet, FALSE);
	ShowWindow(hEd, SW_SHOW);
	SetFocus(GetDlgItem(hEd, ID_NAME));
	SendDlgItemMessageW(hEd, ID_NAME, EM_SETSEL, 0, -1);
}

/* ------------------------------------------------------------------ the Settings window */

static void onSettingsCommand(int id, int code)
{
	int i = selected();

	switch (id)
	{
	case ID_ADD: openEditor(-1); break;
	case ID_EDIT: if (i >= 0) openEditor(i); break;
	case ID_REMOVE: if (i >= 0) removeSource(i); break;
	case ID_UP: if (i > 0) moveSource(i, i - 1); break;
	case ID_DOWN: if (i >= 0 && i < gSrcCount - 1) moveSource(i, i + 1); break;
	case ID_LANG:
		if (code == CBN_SELCHANGE)
		{
			int lang = (int)SendDlgItemMessageW(hSet, ID_LANG, CB_GETCURSEL, 0, 0);
			if (lang >= 0 && lang < LANG_COUNT) PostMessageW(hMain, WM_COMMAND, (WPARAM)(IDM_LANG_EN + lang), 0);
		}
		break;
	case ID_THEME:
		if (code == CBN_SELCHANGE) setTheme((int)SendDlgItemMessageW(hSet, ID_THEME, CB_GETCURSEL, 0, 0));
		break;
	case ID_ICON:
		if (code == CBN_SELCHANGE) PostMessageW(hMain, WM_COMMAND, (WPARAM)(IDM_ICON_FIRST +
		                                        (int)SendDlgItemMessageW(hSet, ID_ICON, CB_GETCURSEL, 0, 0)), 0);
		break;
	case ID_INTERVAL:
		if (code == CBN_SELCHANGE)
		{
			int k = (int)SendDlgItemMessageW(hSet, ID_INTERVAL, CB_GETCURSEL, 0, 0);
			if (k >= 0 && k < N_INTERVALS) { gIntervalMin = INTERVALS[k]; saveGeneral(); restartTimer(); }
		}
		break;
	case ID_BACK:
		if (code == CBN_SELCHANGE)
		{
			int k = (int)SendDlgItemMessageW(hSet, ID_BACK, CB_GETCURSEL, 0, 0);
			if (k >= 0 && k < N_BACKS) setOpacity(BACKS[k]);
		}
		break;
	case ID_PALETTE:
		if (code == CBN_SELCHANGE) setPalette((int)SendDlgItemMessageW(hSet, ID_PALETTE, CB_GETCURSEL, 0, 0));
		break;
	case ID_SCREEN:
		if (code == CBN_SELCHANGE) showScreenSize();
		break;
	case ID_SIZE:
		if (code == CBN_SELCHANGE)
		{
			int k = (int)SendDlgItemMessageW(hSet, ID_SIZE, CB_GETCURSEL, 0, 0);
			int sc = (int)SendDlgItemMessageW(hSet, ID_SCREEN, CB_GETCURSEL, 0, 0);
			if (k >= 0 && k < N_SIZES && sc >= 0 && sc < gScreens) setScreenSize(&gScreen[sc], SIZES[k]);
		}
		break;
	case ID_AUTOSTART:
		gAutoStart = IsDlgButtonChecked(hSet, ID_AUTOSTART) == BST_CHECKED;
		saveGeneral();
		setAutoStart(gAutoStart);
		break;
	case ID_ONTOP:
		gOnTop = IsDlgButtonChecked(hSet, ID_ONTOP) == BST_CHECKED;
		saveGeneral();
		applyOnTop();
		break;
	case ID_SCREENS:
		gEveryScreen = IsDlgButtonChecked(hSet, ID_SCREENS) == BST_CHECKED;
		saveGeneral();
		syncScreens();
		break;
	case ID_UPDATES:
		gAutoUpdate = IsDlgButtonChecked(hSet, ID_UPDATES) == BST_CHECKED;
		saveGeneral();
		break;
	case ID_ABOUT: aboutWindow(hSet); break;
	case ID_PINGS: pingWindow(hSet); break;
	case ID_RESETPOS: resetPosition(); break;
	case IDCANCEL: DestroyWindow(hSet); break;
	}
}

static LRESULT CALLBACK settingsProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
	LRESULT res;

	if (layoutMessage(w, msg, wp, lp, &res)) return res;
	switch (msg)
	{
	case WM_SIZE:
		/* the last column takes the room the list gained */
		ListView_SetColumnWidth(GetDlgItem(w, ID_LIST), 2, LVSCW_AUTOSIZE_USEHEADER);
		return 0;
	case WM_CTLCOLORSTATIC:
		return ctlColour(wp, lp);
	case WM_COMMAND:
		onSettingsCommand(LOWORD(wp), HIWORD(wp));
		return 0;
	case WM_NOTIFY:
	{
		NMHDR* h = (NMHDR*)lp;
		if (h->idFrom != ID_LIST) break;
		if (h->code == LVN_ITEMCHANGED) enableButtons();
		else if (h->code == NM_DBLCLK && selected() >= 0) openEditor(selected());
		else if (h->code == LVN_KEYDOWN)
		{
			WORD k = ((NMLVKEYDOWN*)lp)->wVKey;
			if (k == VK_DELETE && selected() >= 0) removeSource(selected());
			else if (k == VK_RETURN && selected() >= 0) openEditor(selected());
		}
		return 0;
	}
	case WM_DPICHANGED:
	{
		HWND lv = GetDlgItem(w, ID_LIST);
		int i;
		for (i = 0; i < 2; i++) ListView_SetColumnWidth(lv, i, MulDiv(COL_WIDTHS[i], HIWORD(wp), 96));
		ListView_SetColumnWidth(lv, 2, LVSCW_AUTOSIZE_USEHEADER);
		return 0;
	}
	case WM_CLOSE:
		DestroyWindow(w);
		return 0;
	case WM_DESTROY:
		if (hEd) { DestroyWindow(hEd); hEd = NULL; gTestId = 0; }
		pingWindowClose();
		hSet = NULL;
		return 0;
	}
	return DefWindowProcW(w, msg, wp, lp);
}

/* ------------------------------------------------------------------ About */

static LRESULT CALLBACK aboutProc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
	LRESULT res;

	if (layoutMessage(w, msg, wp, lp, &res)) return res;
	switch (msg)
	{
	case WM_CTLCOLORSTATIC:
		return ctlColour(wp, lp);
	case WM_DPICHANGED:
		return 0;                       /* layoutMessage did it all */
	case WM_NOTIFY:
	{
		NMLINK* nl = (NMLINK*)lp;
		if (nl->hdr.code == NM_CLICK || nl->hdr.code == NM_RETURN)
			ShellExecuteW(NULL, L"open", nl->item.szUrl, NULL, NULL, SW_SHOWNORMAL);
		return 0;
	}
	case WM_COMMAND:
		if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) DestroyWindow(w);
		return 0;
	case WM_CLOSE:
		DestroyWindow(w);
		return 0;
	case WM_DESTROY:
		hAbout = NULL;
		return 0;
	}
	return DefWindowProcW(w, msg, wp, lp);
}

void aboutWindow(HWND anchor)
{
	wchar_t head[64], body[1024];
	HWND c;

	if (hAbout) { SetForegroundWindow(hAbout); return; }
	registerClasses();
	if (!IsWindowVisible(anchor)) anchor = GetDesktopWindow();
	hAbout = makeWindow(ABOUT_CLASS, T(S_MENU_ABOUT), NULL, hSet ? hSet : anchor, NULL, 520, 320);
	if (!hAbout) return;
	c = ctl(hAbout, WC_STATICW, L"", SS_ICON | SS_REALSIZECONTROL, 20, 20, 48, 48, -1);
	SendMessageW(c, STM_SETICON, (WPARAM)appIcon(px(48)), 0);
	_snwprintf(head, 64, L"Faro %ls", APP_VERSION);
	head[63] = 0;
	label(hAbout, head, 86, 22, 414, 24, 1);
	_snwprintf(body, 1024, T(S_ABOUT_BODY), L"<a href=\"https://" APP_REPO L"\">" APP_REPO L"</a>");
	body[1023] = 0;
	ctl(hAbout, WC_LINK, body, WS_TABSTOP, 86, 54, 414, 206, -1);
	button(hAbout, T(S_BTN_OK), 400, 276, 100, IDOK, BS_DEFPUSHBUTTON);
	layoutRemember(hAbout);
	ShowWindow(hAbout, SW_SHOW);
	SetForegroundWindow(hAbout);
	SetFocus(GetDlgItem(hAbout, IDOK));
}

static void registerClasses(void)
{
	static int done;
	WNDCLASSEXW wc;

	if (done) return;
	done = 1;
	ZeroMemory(&wc, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.hInstance = gInst;
	wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
	wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
	wc.lpfnWndProc = settingsProc;
	wc.lpszClassName = SETTINGS_CLASS;
	RegisterClassExW(&wc);
	wc.lpfnWndProc = editorProc;
	wc.lpszClassName = EDITOR_CLASS;
	RegisterClassExW(&wc);
	wc.lpfnWndProc = aboutProc;
	wc.lpszClassName = ABOUT_CLASS;
	RegisterClassExW(&wc);
}

void openPings(void)
{
	if (!hSet) settingsWindow();
	if (hSet) pingWindow(hSet);
}

void settingsShow(void)
{
	/* a window over it (a computer, Session pings) has what is being written: it comes first */
	if (hSet) SetForegroundWindow(GetLastActivePopup(hSet));
	else settingsWindow();
}

void settingsWindow(void)
{
	static const int cols[3] = { S_COL_NAME, S_COL_WHERE, S_COL_STATE };
	HWND lv, c, w, old = hSet;
	RECT keep = { 0, 0, 0, 0 };
	const int more = gPortable ? 24 : 0;    /* the line of a portable copy under Start with Windows */
	int i;

	registerClasses();
	if (old)
	{
		/* asked again: made anew in its place and at its scale (a new language or icon), and only
		 * then is the old one closed */
		GetWindowRect(old, &keep);
		w = makeWindow(SETTINGS_CLASS, T(S_SET_TITLE), NULL, old, &keep, 680, 688 + more);
		DestroyWindow(old);
	}
	else w = makeWindow(SETTINGS_CLASS, T(S_SET_TITLE), NULL, IsWindowVisible(hMain) ? hMain : GetDesktopWindow(), NULL, 680, 688 + more);
	hSet = w;
	if (!hSet) return;

	label(hSet, T(S_SET_COMPUTERS), 20, 16, 520, 20, 1);
	lv = ctl(hSet, WC_LISTVIEWW, L"", WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
	         20, 40, 524, 230, ID_LIST);
	ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
	for (i = 0; i < 3; i++)
	{
		LVCOLUMNW col;
		ZeroMemory(&col, sizeof(col));
		col.mask = LVCF_TEXT | LVCF_WIDTH;
		col.cx = px(COL_WIDTHS[i]);
		col.pszText = (LPWSTR)T(cols[i]);
		ListView_InsertColumn(lv, i, &col);
	}
	button(hSet, T(S_BTN_ADD), 556, 40, 104, ID_ADD, BS_PUSHBUTTON);
	button(hSet, T(S_BTN_EDIT), 556, 74, 104, ID_EDIT, BS_PUSHBUTTON);
	button(hSet, T(S_BTN_REMOVE), 556, 108, 104, ID_REMOVE, BS_PUSHBUTTON);
	button(hSet, T(S_BTN_UP), 556, 162, 104, ID_UP, BS_PUSHBUTTON);
	button(hSet, T(S_BTN_DOWN), 556, 196, 104, ID_DOWN, BS_PUSHBUTTON);
	dimText(label(hSet, T(S_SET_ORDER_HINT), 20, 274, 524, 20, 0));

	label(hSet, T(S_SET_GENERAL), 20, 306, 520, 20, 1);
	label(hSet, T(S_SET_LANGUAGE), 20, 335, 170, 20, 0);
	c = ctl(hSet, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 196, 331, 200, 200, ID_LANG);
	SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"English");
	SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"\x65E5\x672C\x8A9E");
	SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Espa\x00F1ol");
	SendMessageW(c, CB_SETCURSEL, (WPARAM)gLang, 0);

	label(hSet, T(S_SET_THEME), 416, 335, 70, 20, 0);
	c = ctl(hSet, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 490, 331, 170, 200, ID_THEME);
	for (i = 0; i < THEME_COUNT; i++) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)T(S_THEME_NIGHT + i));
	SendMessageW(c, CB_SETCURSEL, (WPARAM)gTheme, 0);

	label(hSet, T(S_SET_INTERVAL), 20, 369, 170, 20, 0);
	c = ctl(hSet, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 196, 365, 200, 240, ID_INTERVAL);
	for (i = 0; i < N_INTERVALS; i++)
	{
		wchar_t t[32];
		_snwprintf(t, 32, T(S_MINUTES), INTERVALS[i]);
		t[31] = 0;
		SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)t);
	}
	SendMessageW(c, CB_SETCURSEL, (WPARAM)nearest(INTERVALS, N_INTERVALS, gIntervalMin), 0);

	label(hSet, T(S_SET_ICON), 416, 369, 70, 20, 0);
	c = ctl(hSet, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 490, 365, 170, 240, ID_ICON);
	for (i = 0; i < ICON_COUNT; i++) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)T(S_ICON_NIGHT + i));
	SendMessageW(c, CB_SETCURSEL, (WPARAM)gIconColour, 0);

	/* the size is chosen per screen: the screen first (the widget's own, to begin with), then its size */
	label(hSet, T(S_SET_SCREEN), 20, 403, 170, 20, 0);
	c = ctl(hSet, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 196, 399, 200, 240, ID_SCREEN);
	{
		int primary[MAX_SCREENS], at = widgetScreen();
		gScreens = listScreens(gScreen, primary, MAX_SCREENS);
		for (i = 0; i < gScreens; i++)
		{
			wchar_t t[80];
			_snwprintf(t, 80, L"%d \x00B7 %ld \x00D7 %ld%ls", i + 1, gScreen[i].right - gScreen[i].left,
			           gScreen[i].bottom - gScreen[i].top, primary[i] ? T(S_SCREEN_MAIN) : L"");
			t[79] = 0;
			SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)t);
		}
		SendMessageW(c, CB_SETCURSEL, (WPARAM)(at >= 0 ? at : 0), 0);
	}
	label(hSet, T(S_SET_SIZE), 416, 403, 70, 20, 0);
	c = ctl(hSet, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 490, 399, 170, 240, ID_SIZE);
	for (i = 0; i < N_SIZES; i++)
	{
		wchar_t t[16];
		_snwprintf(t, 16, L"%d %%", SIZES[i]);
		t[15] = 0;
		SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)t);
	}
	showScreenSize();

	label(hSet, T(S_SET_BACK), 20, 437, 170, 20, 0);
	c = ctl(hSet, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 196, 433, 200, 240, ID_BACK);
	for (i = 0; i < N_BACKS; i++)
	{
		wchar_t t[16];
		if (BACKS[i] == 0 || BACKS[i] == 100) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)T(BACKS[i] ? S_BACK_SOLID : S_BACK_THEME));
		else
		{
			_snwprintf(t, 16, L"%d %%", BACKS[i]);
			t[15] = 0;
			SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)t);
		}
	}
	SendMessageW(c, CB_SETCURSEL, (WPARAM)nearest(BACKS, N_BACKS, gOpacity), 0);

	label(hSet, T(S_SET_PALETTE), 20, 471, 170, 20, 0);
	c = ctl(hSet, WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 196, 467, 200, 260, ID_PALETTE);
	SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)T(S_BACK_THEME));
	for (i = 0; i < PALETTE_COUNT - 1; i++) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)T(S_PAL_GYR + i));
	SendMessageW(c, CB_SETCURSEL, (WPARAM)gPalette, 0);

	ctl(hSet, WC_BUTTONW, T(S_SET_AUTOSTART), WS_TABSTOP | BS_AUTOCHECKBOX, 20, 504, 640, 24, ID_AUTOSTART);
	if (gPortable) dimText(label(hSet, T(S_SET_PORTABLE), 38, 528, 622, 20, 0));
	ctl(hSet, WC_BUTTONW, T(S_SET_ONTOP), WS_TABSTOP | BS_AUTOCHECKBOX, 20, 530 + more, 640, 24, ID_ONTOP);
	ctl(hSet, WC_BUTTONW, T(S_SET_SCREENS), WS_TABSTOP | BS_AUTOCHECKBOX, 20, 556 + more, 640, 24, ID_SCREENS);
	ctl(hSet, WC_BUTTONW, T(S_SET_UPDATES), WS_TABSTOP | BS_AUTOCHECKBOX, 20, 582 + more, 640, 24, ID_UPDATES);
	CheckDlgButton(hSet, ID_AUTOSTART, gAutoStart && !gPortable ? BST_CHECKED : BST_UNCHECKED);
	EnableWindow(GetDlgItem(hSet, ID_AUTOSTART), !gPortable);
	CheckDlgButton(hSet, ID_ONTOP, gOnTop ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(hSet, ID_SCREENS, gEveryScreen ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(hSet, ID_UPDATES, gAutoUpdate ? BST_CHECKED : BST_UNCHECKED);

	dimText(label(hSet, T(S_SET_NOTE), 20, 612 + more, 640, 34, 0));
	button(hSet, T(S_MENU_ABOUT), 20, 650 + more, 150, ID_ABOUT, BS_PUSHBUTTON);
	button(hSet, T(S_MENU_RESETPOS), 180, 650 + more, 190, ID_RESETPOS, BS_PUSHBUTTON);
	button(hSet, T(S_SET_PINGS), 380, 650 + more, 170, ID_PINGS, BS_PUSHBUTTON);
	button(hSet, T(S_CLOSE), 560, 650 + more, 100, IDCANCEL, BS_DEFPUSHBUTTON);

	fillList(gSrcCount ? 0 : -1);
	enableButtons();
	layoutRemember(hSet);
	ShowWindow(hSet, SW_SHOW);
	SetForegroundWindow(hSet);
	SetFocus(lv);
}
