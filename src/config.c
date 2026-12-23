/**
  config.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The settings file (faro.ini beside the executable for a portable copy, otherwise
  %APPDATA%\Faro), the list of computers kept in it, and starting with Windows.
**/

#include "faro.h"

#define SEC_COMPUTERS L"Computers"
#define RUN_KEY       L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define INI_UPGRADE_MAX (1024 * 1024)   /* far more than any faro.ini holds */

wchar_t gIni[MAX_PATH];
int gDemo;
int gPortable;

int clampInt(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
int clampOpacity(int percent) { return percent ? clampInt(percent, 20, 100) : 0; }

/* An installed copy cannot write to its program folder, so faro.ini goes to %APPDATA%\Faro;
 * a faro.ini found beside the executable means a portable copy and is used where it is. */
void iniPath(void)
{
	wchar_t* slash;
	wchar_t dir[MAX_PATH];
	DWORD n;

	/* a demo keeps its settings in a throw-away file, so the real ones are never touched */
	if (gDemo && (n = GetTempPathW(MAX_PATH, dir)) > 0 && n + 16 < MAX_PATH)
	{
		_snwprintf(gIni, MAX_PATH, L"%lsfaro-demo.ini", dir);
		gIni[MAX_PATH - 1] = 0;
		DeleteFileW(gIni);
		return;
	}
	GetModuleFileNameW(NULL, gIni, MAX_PATH);
	slash = wcsrchr(gIni, L'\\');
	if (slash && (size_t)(slash - gIni) + 10 < MAX_PATH)
	{
		wcscpy(slash + 1, L"faro.ini");
		if (GetFileAttributesW(gIni) != INVALID_FILE_ATTRIBUTES) { gPortable = 1; return; }
	}
	n = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
	if (n == 0 || n + 16 >= MAX_PATH) return;           /* no profile: stay beside the exe */
	wcscat(dir, L"\\Faro");
	CreateDirectoryW(dir, NULL);
	_snwprintf(gIni, MAX_PATH, L"%ls\\faro.ini", dir);
	gIni[MAX_PATH - 1] = 0;
}

/* Every write goes through here. Windows writes an .ini in UTF-16 only when the file already
 * starts with the UTF-16 mark; one it makes itself, or finds empty, it writes in the ANSI code
 * page, which loses the characters that page lacks. A new or empty file gets the mark first. */
void iniWrite(const wchar_t* section, const wchar_t* key, const wchar_t* v)
{
	static const BYTE mark[2] = { 0xFF, 0xFE };
	DWORD n;
	HANDLE h = CreateFileW(gIni, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

	if (h != INVALID_HANDLE_VALUE)
	{
		if (GetFileSize(h, NULL) == 0) WriteFile(h, mark, sizeof(mark), &n, NULL);
		CloseHandle(h);
	}
	WritePrivateProfileStringW(section, key, v, gIni);
}

/* A settings file in the ANSI code page (without the UTF-16 mark) is turned into UTF-16 once,
 * so that what that page lacks can be kept from then on; the file as it was stays beside it as
 * <name>.ansi.bak. Returns 1 when it converted the file. */
int iniUpgrade(const wchar_t* path)
{
	static const BYTE mark[2] = { 0xFF, 0xFE };
	wchar_t bak[MAX_PATH + 16], tmp[MAX_PATH + 16], *text = NULL;
	char* data = NULL;
	DWORD size, got = 0, n;
	int len, ok = 0;
	HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (h == INVALID_HANDLE_VALUE) return 0;
	size = GetFileSize(h, NULL);
	if (size > 0 && size < INI_UPGRADE_MAX && (data = (char*)malloc(size)) != NULL)
		if (!ReadFile(h, data, size, &got, NULL)) got = 0;
	CloseHandle(h);
	if (got != size || !got || (got >= 2 && (BYTE)data[0] == mark[0] && (BYTE)data[1] == mark[1])) { free(data); return 0; }

	_snwprintf(bak, MAX_PATH + 16, L"%ls.ansi.bak", path);
	_snwprintf(tmp, MAX_PATH + 16, L"%ls.new", path);
	bak[MAX_PATH + 15] = tmp[MAX_PATH + 15] = 0;
	len = MultiByteToWideChar(CP_ACP, 0, data, (int)got, NULL, 0);
	if (len > 0 && (text = (wchar_t*)malloc((size_t)len * sizeof(wchar_t))) != NULL &&
	    MultiByteToWideChar(CP_ACP, 0, data, (int)got, text, len) == len && CopyFileW(path, bak, FALSE))
	{
		h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if (h != INVALID_HANDLE_VALUE)
		{
			ok = WriteFile(h, mark, sizeof(mark), &n, NULL) && n == sizeof(mark) &&
			     WriteFile(h, text, (DWORD)len * sizeof(wchar_t), &n, NULL) && n == (DWORD)len * sizeof(wchar_t);
			CloseHandle(h);
			ok = ok && MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
			if (!ok) DeleteFileW(tmp);
		}
	}
	free(text);
	free(data);
	return ok;
}

int iniInt(const wchar_t* section, const wchar_t* key, int def)
{
	wchar_t buf[32];

	GetPrivateProfileStringW(section, key, L"", buf, 32, gIni);
	return buf[0] ? _wtoi(buf) : def;
}

void iniSetInt(const wchar_t* section, const wchar_t* key, int v)
{
	wchar_t buf[32];

	_snwprintf(buf, 32, L"%d", v);
	buf[31] = 0;
	iniWrite(section, key, buf);
}

/* Strings are stored between quotes: the reader trims spaces and strips one pair of outer
 * quotes, so a name that starts or ends with a space or a quote comes back exactly. */
void iniStr(const wchar_t* section, const wchar_t* key, wchar_t* out, int cap)
{
	GetPrivateProfileStringW(section, key, L"", out, (DWORD)cap, gIni);
}

void iniSetStr(const wchar_t* section, const wchar_t* key, const wchar_t* v)
{
	wchar_t buf[MAX_PATH + 4];

	_snwprintf(buf, MAX_PATH + 4, L"\"%ls\"", v);
	buf[MAX_PATH + 3] = 0;
	iniWrite(section, key, buf);
}

int newSourceId(void)
{
	static int next = 1;
	return next++;
}

/* The computer Faro runs on, which is what a first start shows. */
static void defaultSources(void)
{
	DWORD n = 64;

	ZeroMemory(&gSrc[0], sizeof(gSrc[0]));
	gSrc[0].id = newSourceId();
	if (!GetComputerNameW(gSrc[0].name, &n)) lstrcpynW(gSrc[0].name, T(S_THIS_COMPUTER), 64);
	gSrc[0].kind = KIND_LOCAL;
	gSrc[0].port = 22;
	gSrcCount = 1;
}

static void loadSources(void)
{
	int i, n = clampInt(iniInt(SEC_COMPUTERS, L"Count", -1), -1, MAX_SOURCES);

	if (n < 0) { defaultSources(); return; }
	gSrcCount = 0;
	for (i = 0; i < n; i++)
	{
		wchar_t sec[32];
		Source* s = &gSrc[gSrcCount];

		_snwprintf(sec, 32, L"Computer%d", i + 1);
		sec[31] = 0;
		ZeroMemory(s, sizeof(*s));
		iniStr(sec, L"Name", s->name, 64);
		if (!s->name[0]) continue;
		s->id = newSourceId();
		s->kind = clampInt(iniInt(sec, L"Kind", KIND_LOCAL), KIND_LOCAL, KIND_SSH);
		iniStr(sec, L"Host", s->host, 128);
		iniStr(sec, L"User", s->user, 64);
		iniStr(sec, L"Key", s->key, MAX_PATH);
		s->port = clampInt(iniInt(sec, L"Port", 22), 1, 65535);
		s->os = clampInt(iniInt(sec, L"System", OS_AUTO), OS_AUTO, OS_POSIX);
		if (s->kind == KIND_SSH && !s->host[0]) continue;   /* nothing to reach */
		gSrcCount++;
	}
	ZeroMemory(gUse, sizeof(gUse));
}

/* The whole list, rewritten: sections of computers removed from the list are emptied. */
void saveSources(void)
{
	int i;

	for (i = 0; i < MAX_SOURCES; i++)
	{
		wchar_t sec[32];
		const Source* s = &gSrc[i];

		_snwprintf(sec, 32, L"Computer%d", i + 1);
		sec[31] = 0;
		if (i >= gSrcCount) { iniWrite(sec, NULL, NULL); continue; }
		iniSetStr(sec, L"Name", s->name);
		iniSetInt(sec, L"Kind", s->kind);
		iniSetStr(sec, L"Host", s->host);
		iniSetStr(sec, L"User", s->user);
		iniSetStr(sec, L"Key", s->key);
		iniSetInt(sec, L"Port", s->port);
		iniSetInt(sec, L"System", s->os);
	}
	iniSetInt(SEC_COMPUTERS, L"Count", gSrcCount);
}

void saveGeneral(void)
{
	iniSetInt(SEC_GENERAL, L"Language", gLang);
	iniSetInt(SEC_GENERAL, L"Interval", gIntervalMin);
	iniSetInt(SEC_GENERAL, L"AutoStart", gAutoStart);
	iniSetInt(SEC_GENERAL, L"OnTop", gOnTop);
	iniSetInt(SEC_GENERAL, L"EveryScreen", gEveryScreen);
	iniSetInt(SEC_GENERAL, L"CheckUpdates", gAutoUpdate);
	iniSetInt(SEC_GENERAL, L"Theme", gTheme);
	iniSetInt(SEC_GENERAL, L"Opacity", gOpacity);
	iniSetInt(SEC_GENERAL, L"Colours", gPalette);
	iniSetInt(SEC_GENERAL, L"IconColour", gIconColour);
}

/* The language Windows shows its own menus in, for a first start. */
static int systemLanguage(void)
{
	LANGID l = PRIMARYLANGID(GetUserDefaultUILanguage());
	return l == LANG_JAPANESE ? LANG_JP : l == LANG_SPANISH ? LANG_ES : LANG_EN;
}

void loadSettings(void)
{
	gLang        = clampInt(iniInt(SEC_GENERAL, L"Language", systemLanguage()), 0, LANG_COUNT - 1);
	gIntervalMin = clampInt(iniInt(SEC_GENERAL, L"Interval", 5), 1, 60);
	gAutoStart   = iniInt(SEC_GENERAL, L"AutoStart", 1) != 0;
	gOnTop       = iniInt(SEC_GENERAL, L"OnTop", 0) != 0;
	gEveryScreen = iniInt(SEC_GENERAL, L"EveryScreen", 0) != 0;
	gAutoUpdate  = iniInt(SEC_GENERAL, L"CheckUpdates", 1) != 0;
	gTheme       = clampInt(iniInt(SEC_GENERAL, L"Theme", THEME_NIGHT), 0, THEME_COUNT - 1);
	gOpacity     = clampOpacity(iniInt(SEC_GENERAL, L"Opacity", 0));
	gPalette     = clampInt(iniInt(SEC_GENERAL, L"Colours", PALETTE_THEME), 0, PALETTE_COUNT - 1);
	gIconColour  = clampInt(iniInt(SEC_GENERAL, L"IconColour", ICON_BLUE), 0, ICON_COUNT - 1);
	loadSources();
	pingLoad();
}

/* A portable copy never starts with Windows: its drive may not be there, or have another letter.
 * The value it finds may be that of an installed Faro, so it removes only one of its own. */
int autoStartChange(int on, int portable, int mine)
{
	if (portable) return mine ? -1 : 0;
	return on ? 1 : -1;
}

/* Starting with Windows is the Run value of the current user, pointing at this executable. */
void setAutoStart(int on)
{
	HKEY k;
	wchar_t exe[MAX_PATH], cmd[MAX_PATH + 4] = L"", set[MAX_PATH + 4];
	DWORD cb = sizeof(set);
	int change;

	if (gDemo || RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &k) != ERROR_SUCCESS) return;
	if (GetModuleFileNameW(NULL, exe, MAX_PATH) < MAX_PATH)
	{
		_snwprintf(cmd, MAX_PATH + 4, L"\"%ls\"", exe);
		cmd[MAX_PATH + 3] = 0;
	}
	if (RegGetValueW(k, NULL, L"Faro", RRF_RT_REG_SZ, NULL, set, &cb) != ERROR_SUCCESS) set[0] = 0;
	change = autoStartChange(on, gPortable, cmd[0] && !lstrcmpiW(set, cmd));
	if (change > 0 && cmd[0])
		RegSetValueExW(k, L"Faro", 0, REG_SZ, (const BYTE*)cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
	else if (change) RegDeleteValueW(k, L"Faro");
	RegCloseKey(k);
}
