/**
  update.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The parts of the self-installing update that do not touch the window (see update.h).
  upd_is_newer compares 2 to 4 dotted numbers, the missing ones zero.
**/

#include "update.h"
#include "json_mini.h"

#include <winhttp.h>
#include <bcrypt.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif

/* the AppId of installer/Faro.iss, as the setup writes it under Uninstall */
#define UPD_UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{18FF5D40-2647-4180-BB70-663454F528BC}_is1"

/* ------------------------------------------------------------------ versions */

/* An optional v, then two to four numbers of up to nine digits with dots between them; the
 * missing ones are zero, so a version with two numbers equals the same one with a third zero.
 * Faro for Linux reads versions by the same rule. */
static int parseVersion(const wchar_t* s, long v[4])
{
	int n = 0;

	v[0] = v[1] = v[2] = v[3] = 0;
	if (*s == L'v' || *s == L'V') s++;
	for (;;)
	{
		long x = 0;
		int digits = 0;
		while (*s >= L'0' && *s <= L'9' && digits < 9)
		{
			x = x * 10 + (*s++ - L'0');
			digits++;
		}
		if (!digits || (*s >= L'0' && *s <= L'9') || n == 4) return 0;
		v[n++] = x;
		if (*s == 0) break;
		if (*s++ != L'.') return 0;
	}
	return n >= 2;
}

int upd_is_newer(const wchar_t* tag, const wchar_t* mine)
{
	long a[4], b[4];
	int i;

	if (!tag || !mine) return 0;
	if (!parseVersion(tag, a) || !parseVersion(mine, b)) return 0;
	for (i = 0; i < 4; i++)
		if (a[i] != b[i]) return a[i] > b[i];
	return 0;
}

/* ------------------------------------------------------------------ the release JSON */

/* The next "key": "value" from p on, into out. Returns what follows it, or NULL when there is none
 * or it is longer than anything we expect. */
static const char* jsonValue(const char* p, const char* key, char* out, size_t cap)
{
	int cut;

	while ((p = jsonAt(p, key)) != NULL)
	{
		if (*p != '"') continue;
		p = jsonString(p, out, cap, &cut);
		return cut ? NULL : p;
	}
	return NULL;
}

/* A file name the setup can be saved under: letters, digits, dot, hyphen, underscore. */
static int safeName(const char* s)
{
	if (!*s || *s == '.') return 0;
	for (; *s; s++)
		if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
		      *s == '.' || *s == '-' || *s == '_')) return 0;
	return 1;
}

int upd_parse_release(const char* json, UpdRelease* r)
{
	const char* p;
	char url[1024];

	memset(r, 0, sizeof(*r));
	if (!json || !jsonValue(json, "tag_name", r->tag, sizeof(r->tag))) return 0;

	/* every asset: its download address ends with its file name */
	p = json;
	while ((p = jsonValue(p, "browser_download_url", url, sizeof(url))) != NULL)
	{
		const char* name = strrchr(url, '/');
		size_t n;

		if (strncmp(url, "https://", 8) || !name) continue;
		name++;
		n = strlen(name);
		if (!_strnicmp(name, UPD_SETUP_PREFIX, strlen(UPD_SETUP_PREFIX)) && n > 4 &&
		    !_stricmp(name + n - 4, ".exe") && safeName(name) && n < sizeof(r->setupName))
		{
			strcpy(r->setupUrl, url);
			strcpy(r->setupName, name);
		}
	}
	/* the setup's signature: "<setup>.sigv2", once the setup is known (the assets come in any order) */
	if (r->setupName[0])
	{
		char want[160];
		_snprintf(want, sizeof(want), "%s" UPD_SIG_SUFFIX, r->setupName);
		want[sizeof(want) - 1] = 0;
		for (p = json; (p = jsonValue(p, "browser_download_url", url, sizeof(url))) != NULL;)
		{
			const char* name = strrchr(url, '/');
			if (!strncmp(url, "https://", 8) && name && !_stricmp(name + 1, want)) strcpy(r->setupSigUrl, url);
		}
	}
	return r->tag[0] != 0;
}

/* ------------------------------------------------------------------ HTTPS */

DWORD upd_http_get(const wchar_t* url, const wchar_t* agent, const wchar_t* accept, DWORD timeoutMs,
                   UpdSink sink, void* ctx)
{
	URL_COMPONENTS u;
	wchar_t host[256], path[2048], extra[1024], full[3072], hdr[256];
	HINTERNET s = NULL, c = NULL, rq = NULL;
	DWORD err = 0, status = 0, len, got, clen = 0;
	ULONGLONG done = 0, total = 0;
	const DWORD cap = 65536;
	BYTE* buf = NULL;

	ZeroMemory(&u, sizeof(u));
	u.dwStructSize = sizeof(u);
	u.lpszHostName = host;  u.dwHostNameLength = 256;
	u.lpszUrlPath = path;   u.dwUrlPathLength = 2048;
	u.lpszExtraInfo = extra; u.dwExtraInfoLength = 1024;
	if (!WinHttpCrackUrl(url, 0, 0, &u)) return GetLastError();
	if (u.nScheme != INTERNET_SCHEME_HTTPS) return ERROR_INVALID_PARAMETER;
	_snwprintf(full, 3072, L"%ls%ls", path, extra);
	full[3071] = 0;

	s = WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!s) s = WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!s) return GetLastError();
	WinHttpSetTimeouts(s, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);

	c = WinHttpConnect(s, host, u.nPort, 0);
	if (c) rq = WinHttpOpenRequest(c, L"GET", full, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
	if (!rq) { err = GetLastError(); goto done; }

	hdr[0] = 0;
	if (accept) { _snwprintf(hdr, 256, L"Accept: %ls\r\n", accept); hdr[255] = 0; }
	if (!WinHttpSendRequest(rq, hdr[0] ? hdr : WINHTTP_NO_ADDITIONAL_HEADERS, hdr[0] ? (DWORD)-1L : 0,
	                        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
	    !WinHttpReceiveResponse(rq, NULL)) { err = GetLastError(); goto done; }

	len = sizeof(status);
	if (!WinHttpQueryHeaders(rq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
	                         &status, &len, WINHTTP_NO_HEADER_INDEX)) { err = GetLastError(); goto done; }
	if (status != 200) { err = status; goto done; }
	len = sizeof(clen);
	if (WinHttpQueryHeaders(rq, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
	                        &clen, &len, WINHTTP_NO_HEADER_INDEX)) total = clen;

	buf = (BYTE*)malloc(cap);
	if (!buf) { err = ERROR_OUTOFMEMORY; goto done; }
	for (;;)
	{
		if (!WinHttpReadData(rq, buf, cap, &got)) { err = GetLastError(); break; }
		if (got == 0) break;
		done += got;
		if (!sink(ctx, buf, got, done, total)) { err = ERROR_CANCELLED; break; }
	}

done:
	free(buf);
	if (rq) WinHttpCloseHandle(rq);
	if (c) WinHttpCloseHandle(c);
	WinHttpCloseHandle(s);
	return err;
}

/* ------------------------------------------------------------------ SHA-256 */

typedef struct { BCRYPT_ALG_HANDLE alg; BCRYPT_HASH_HANDLE h; } Sha;

static int shaOpen(Sha* s)
{
	s->alg = NULL; s->h = NULL;
	if (BCryptOpenAlgorithmProvider(&s->alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0) return 0;
	if (BCryptCreateHash(s->alg, &s->h, NULL, 0, NULL, 0, 0) != 0) { BCryptCloseAlgorithmProvider(s->alg, 0); return 0; }
	return 1;
}

static int shaClose(Sha* s, BYTE out[32])
{
	int ok = BCryptFinishHash(s->h, out, 32, 0) == 0;
	BCryptDestroyHash(s->h);
	BCryptCloseAlgorithmProvider(s->alg, 0);
	return ok;
}

int upd_sha256(const void* data, size_t n, BYTE out[32])
{
	Sha s;
	int ok;

	if (!shaOpen(&s)) return 0;
	ok = BCryptHashData(s.h, (PUCHAR)data, (ULONG)n, 0) == 0;
	return shaClose(&s, out) && ok;
}

/* ------------------------------------------------------------------ installed or portable */

int upd_installed_copy(void)
{
	static const HKEY roots[2] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
	wchar_t exe[MAX_PATH], loc[MAX_PATH + 2], *slash;
	DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
	int i;

	if (n == 0 || n >= MAX_PATH) return 0;
	slash = wcsrchr(exe, L'\\');
	if (!slash) return 0;
	slash[1] = 0;                       /* the folder, with its backslash */

	for (i = 0; i < 2; i++)
	{
		DWORD cb = sizeof(wchar_t) * MAX_PATH;
		size_t k;
		if (RegGetValueW(roots[i], UPD_UNINSTALL_KEY, L"InstallLocation", RRF_RT_REG_SZ, NULL, loc, &cb) != ERROR_SUCCESS)
			continue;
		loc[MAX_PATH - 1] = 0;
		k = wcslen(loc);
		if (k && loc[k - 1] != L'\\') { loc[k] = L'\\'; loc[k + 1] = 0; }
		if (!lstrcmpiW(loc, exe)) return 1;
	}
	return 0;
}

/* ------------------------------------------------------------------ the author's signature */

/* X||Y of the two release keys (P-256, public), in base64. */
static const char* const RELEASE_KEYS[] = {
	"A6RpVoY34Wts4tIWkpmbD8BsdZrjb8GXnlS79HO90GfcAPr+dCWy96twq4qxdU8uWPDcJmgyp1UJIc2hLUbEiw==",
	"NE/n9pyImBDUa2NzbD1Yj1H8sVFtEyS4ohI5rWthYucqnl/jJLAin9GpIB6+HC0LCNDGPLx4CF8Crp77+6123g==",
};

/* Base64 into out (at most cap bytes); spaces and line breaks around it are ignored. The number of
 * bytes, or -1 for anything that is not base64 or does not fit. */
static int unbase64(const char* s, BYTE* out, int cap)
{
	int n = 0, bits = 0, pad = 0;
	unsigned acc = 0;

	while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
	for (; *s; s++)
	{
		int v;
		char ch = *s;
		if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') break;
		if (ch == '=') { pad++; continue; }
		if (pad) return -1;                         /* nothing after the padding */
		if (ch >= 'A' && ch <= 'Z') v = ch - 'A';
		else if (ch >= 'a' && ch <= 'z') v = ch - 'a' + 26;
		else if (ch >= '0' && ch <= '9') v = ch - '0' + 52;
		else if (ch == '+') v = 62;
		else if (ch == '/') v = 63;
		else return -1;
		acc = (acc << 6) | (unsigned)v;
		bits += 6;
		if (bits >= 8)
		{
			bits -= 8;
			if (n >= cap) return -1;
			out[n++] = (BYTE)(acc >> bits);
		}
	}
	for (; *s; s++) if (*s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') return -1;
	if (pad > 2) return -1;
	return n;
}

static int verifyWithKey(const BYTE hash[32], const BYTE sig[64], const char* keyB64)
{
	BCRYPT_ALG_HANDLE alg = NULL;
	BCRYPT_KEY_HANDLE key = NULL;
	BYTE blob[sizeof(BCRYPT_ECCKEY_BLOB) + 64];
	BCRYPT_ECCKEY_BLOB* head = (BCRYPT_ECCKEY_BLOB*)blob;
	int ok = 0;

	if (unbase64(keyB64, blob + sizeof(BCRYPT_ECCKEY_BLOB), 64) != 64) return 0;
	head->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
	head->cbKey = 32;
	if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, NULL, 0) != 0) return 0;
	if (BCryptImportKeyPair(alg, NULL, BCRYPT_ECCPUBLIC_BLOB, &key, blob, sizeof(blob), 0) == 0)
	{
		/* CNG takes an ECDSA signature as r||s, which is what the signature file holds */
		ok = BCryptVerifySignature(key, NULL, (PUCHAR)hash, 32, (PUCHAR)sig, 64, 0) == 0;
		BCryptDestroyKey(key);
	}
	BCryptCloseAlgorithmProvider(alg, 0);
	return ok;
}

/* Whether `sig` is the signature of exactly the n bytes of `data` by one of the release keys. */
static int signatureValid(const void* data, size_t n, const char* sig)
{
	BYTE s[64], hash[32];
	size_t k;

	if (!data || !sig || unbase64(sig, s, sizeof(s)) != 64) return 0;
	if (!upd_sha256(data, n, hash)) return 0;
	for (k = 0; k < sizeof(RELEASE_KEYS) / sizeof(RELEASE_KEYS[0]); k++)
		if (verifyWithKey(hash, s, RELEASE_KEYS[k])) return 1;
	return 0;
}

int upd_release_signed(const char* id, const char* version, const void* data, size_t n, const char* sig)
{
	char line[256], hex[65];
	BYTE hash[32];
	int i, len;

	if (!data || !upd_sha256(data, n, hash)) return 0;
	for (i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", hash[i]);
	while (*version == 'v' || *version == 'V') version++;
	len = _snprintf(line, sizeof(line), "%s %s %s", id, version, hex);
	if (len < 0 || len >= (int)sizeof(line)) return 0;
	return signatureValid(line, (size_t)len, sig);
}

/* ------------------------------------------------------------------ known answers */

void upd_selftest(FILE* log)
{
	static const char json[] =
		"{\"url\":\"https://api.github.com/x\",\"html_url\":\"https://github.com/o/r/releases/tag/v9.9.9\","
		"\"tag_name\": \"v9.9.9\",\"assets\":[{\"name\":\"Faro-Setup-9.9.9.exe\","
		"\"browser_download_url\": \"https://github.com/o/r/releases/download/v9.9.9/Faro-Setup-9.9.9.exe\"},"
		"{\"name\":\"Faro-Setup-9.9.9.exe.sigv2\",\"browser_download_url\":\"https://github.com/o/r/releases/download/v9.9.9/Faro-Setup-9.9.9.exe.sigv2\"},"
		"{\"name\":\"Faro-Setup-9.9.9.exe.sig\",\"browser_download_url\":\"https://github.com/o/r/releases/download/v9.9.9/Faro-Setup-9.9.9.exe.sig\"},"
		"{\"name\":\"bad\",\"browser_download_url\":\"https://github.com/o/r/releases/download/v9.9.9/Faro-Setup-..%5c.exe\"}]}";
	static const char unsignedJson[] =
		"{\"tag_name\": \"v9.9.9\",\"assets\":["
		"{\"browser_download_url\": \"https://github.com/o/r/releases/download/v9.9.9/Faro-Setup-9.9.9.exe\"},"
		"{\"browser_download_url\": \"https://github.com/o/r/releases/download/v9.9.9/Faro-Setup-9.9.9.exe.sig\"}]}";
	static const BYTE abc[32] = { 0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
	                              0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad };
	BYTE d[32];
	UpdRelease r;

	/* the same checks as in Faro for Linux */
	expect(log, upd_is_newer(L"v2.1.0", L"2.0.2"), "versions: v2.1.0 is newer than 2.0.2");
	expect(log, upd_is_newer(L"2.0.10", L"2.0.9"), "versions: 2.0.10 is newer than 2.0.9 (numbers, not text)");
	expect(log, upd_is_newer(L"V3.0", L"2.9.9"), "versions: V3.0 is newer than 2.9.9");
	expect(log, upd_is_newer(L"1.2.3.4", L"1.2.3"), "versions: four parts, the fourth counts");
	expect(log, !upd_is_newer(L"2.1.0", L"2.1") && !upd_is_newer(L"2.1", L"2.1.0"), "versions: 2.1 and 2.1.0 are the same (a missing part is zero)");
	expect(log, !upd_is_newer(L"v2.1.0", L"2.1.0"), "versions: the same version is not newer");
	expect(log, !upd_is_newer(L"v2.0.2", L"2.1.0"), "versions: an older version is not newer");
	expect(log, !upd_is_newer(L"v2.2.0-beta", L"2.1.0"), "versions: a tag with a suffix is not a version");
	expect(log, !upd_is_newer(L"3", L"2.1.0"), "versions: a single number is not a version");
	expect(log, !upd_is_newer(L"", L"2.1.0") && !upd_is_newer(L"garbage", L"2.1.0"), "versions: an empty tag or a word is not a version");
	expect(log, !upd_is_newer(L"1.2.3.4.5", L"1.0"), "versions: five parts are not a version");
	expect(log, !upd_is_newer(L"1.1234567890", L"1.0") && !upd_is_newer(L"2.", L"1.0"), "versions: a number of ten digits, or a dot at the end, is not a version");

	expect(log, upd_parse_release(json, &r) && !strcmp(r.tag, "v9.9.9"), "release JSON: tag_name");
	expect(log, !strcmp(r.setupName, "Faro-Setup-9.9.9.exe") &&
	            !strcmp(r.setupUrl, "https://github.com/o/r/releases/download/v9.9.9/Faro-Setup-9.9.9.exe"),
	            "release JSON: the setup asset (an unsafe file name is ignored)");
	expect(log, !strcmp(r.setupSigUrl, "https://github.com/o/r/releases/download/v9.9.9/Faro-Setup-9.9.9.exe.sigv2"),
	       "release JSON: the setup's signature");
	expect(log, upd_parse_release(unsignedJson, &r) && r.setupUrl[0] && !r.setupSigUrl[0],
	       "release JSON: a setup without its .sigv2 has no signature");
	expect(log, !upd_parse_release("{\"message\":\"Not Found\"}", &r), "release JSON: no tag, no release");

	expect(log, upd_sha256("abc", 3, d) && !memcmp(d, abc, 32), "SHA-256 of \"abc\" (FIPS 180-2 example)");

	/* real signatures by the first release key: fixed test vectors, whose texts must stay exactly as
	 * they were signed */
	{
		static const char text[] = "release signature self-test";
		static const char textSig[] = "HaLluI+PRtEKtKsdaz1kJSJrVOsOJ60e+t56kN1xFf+7WCYqiqP9QxSjo5hc6QY8LYybYEDxsqvATYyZVw3gJQ==\n";
		static const char setup[] = "selftest\n";
		static const char setupSig[] = "2PZkm9lYztqX/+aBE5PEuWBqXGW+yzTWFnwF6vaowrYRTNFhufhNbP9Sx8pqqqeHsivpOzO46VuT2e9QARpUOA==";
		char changed[sizeof(text)];
		size_t n = sizeof(text) - 1, m = sizeof(setup) - 1;

		memcpy(changed, text, sizeof(text));
		changed[0] ^= 1;
		expect(log, signatureValid(text, n, textSig), "signature: a known one");
		expect(log, !signatureValid(changed, n, textSig), "signature: one byte changed is refused");
		expect(log, !signatureValid(text, n, "") && !signatureValid(text, n, "not base64!")
		            && !signatureValid(text, n, "QUJD"), "signature: empty, not base64 or too short is refused");
		expect(log, upd_release_signed(UPD_ID, "0.0.1", setup, m, setupSig) && upd_release_signed(UPD_ID, "v0.0.1", setup, m, setupSig),
		       "signed release: this program, this version, this setup");
		expect(log, !upd_release_signed("faro-linux", "0.0.1", setup, m, setupSig), "signed release: another program is refused");
		expect(log, !upd_release_signed(UPD_ID, "0.0.2", setup, m, setupSig), "signed release: another version is refused");
		expect(log, !upd_release_signed(UPD_ID, "0.0.1", setup, m - 1, setupSig), "signed release: another setup is refused");
		expect(log, !upd_release_signed(UPD_ID, "0.0.1", setup, m, textSig) && !upd_release_signed(UPD_ID, "0.0.1", setup, m, ""),
		       "signed release: another signature, or none, is refused");
	}
}
