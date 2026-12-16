/**
  update.h
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Updates that install themselves: the parts that do not touch the window. The flow (one
  question, download, signature, silent setup, start again) lives in updui.c; this file has
  the pure functions it relies on, the HTTPS client (WinHTTP), SHA-256 and the author's
  signature of a release (BCrypt), and the test of whether this copy is the installed one.
**/

#ifndef FARO_UPDATE_H
#define FARO_UPDATE_H

#include <windows.h>
#include <stdio.h>

#include "version.h"

#define UPD_API_URL      L"https://api.github.com/repos/" FARO_REPO_PATH L"/releases/latest"
#define UPD_SETUP_PREFIX "Faro-Setup-"
#define UPD_SIG_SUFFIX   ".sigv2"
#define UPD_ID           "faro-windows"  /* this program, in what the author signs */

/* What the latest release offers. Empty strings for what it lacks. */
typedef struct {
	char tag[64];                       /* as published, e.g. "v1.0.0" */
	char setupUrl[1024], setupName[128];
	char setupSigUrl[1024];             /* <setup>.sigv2: the author's signature (upd_release_signed) */
} UpdRelease;

/* Receives the body of a download, piece by piece; returns 0 to stop. */
typedef int (*UpdSink)(void* ctx, const BYTE* data, DWORD n, ULONGLONG done, ULONGLONG total);

/* 1 when the tag (a leading v or V is ignored) is a newer version than mine. Both must be
 * 2 to 4 numbers separated by dots; a missing part counts as lower than 0, so 2.1 < 2.1.0. */
int upd_is_newer(const wchar_t* tag, const wchar_t* mine);

/* The latest release out of the GitHub API's JSON. 1 if a tag was found. */
int upd_parse_release(const char* json, UpdRelease* r);

/* An HTTPS GET; redirections are followed. 0 when the whole body was delivered, otherwise
 * a Win32 / WinHTTP error code, or the HTTP status when it is not 200. */
DWORD upd_http_get(const wchar_t* url, const wchar_t* agent, const wchar_t* accept, DWORD timeoutMs,
                   UpdSink sink, void* ctx);

/* SHA-256 of a buffer (32 bytes out). 1 = done. */
int upd_sha256(const void* data, size_t n, BYTE out[32]);

/* 1 when `sig` (base64 of r||s, 64 bytes) is a valid ECDSA P-256 / SHA-256 signature, by one of the
 * author's two release keys, of the line "<id> <version> <sha256>": the program, the version (a
 * leading v or V is ignored) and the SHA-256, in lower-case hexadecimal, of the n bytes of `data`.
 * An update runs only when its setup passes this with UPD_ID and the version that was offered, so
 * neither another program's setup nor another version's can take its place. */
int upd_release_signed(const char* id, const char* version, const void* data, size_t n, const char* sig);

/* 1 when this executable is the one the setup installed (its folder is the InstallLocation
 * the setup recorded), 0 for a portable copy, which cannot update itself. */
int upd_installed_copy(void);

/* Known answers for the pure functions above, written to log through expect. */
void upd_selftest(FILE* log);

/* selftest.c: writes one known answer to log, and counts it when it failed. */
void expect(FILE* log, int ok, const char* what);

#endif
