/**
  json_mini.c
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 16, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The little JSON the program reads (see json_mini.h).
**/

#include "json_mini.h"

#include <stdio.h>
#include <string.h>

int isWs(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

const char* jsonAt(const char* p, const char* key)
{
	char pat[64];

	_snprintf(pat, sizeof(pat), "\"%s\"", key);
	pat[sizeof(pat) - 1] = 0;
	while ((p = strstr(p, pat)) != NULL)
	{
		p += strlen(pat);
		while (isWs(*p)) p++;
		if (*p != ':') continue;
		p++;
		while (isWs(*p)) p++;
		return p;
	}
	return NULL;
}

const char* jsonString(const char* p, char* out, size_t cap, int* cut)
{
	size_t n = 0;

	out[0] = 0;
	if (cut) *cut = 0;
	if (*p != '"') return NULL;
	for (p++; *p && *p != '"';)
	{
		char c = *p++;
		if (c == '\\')
		{
			c = *p;
			if (!c) break;
			p++;
			if (c == 'n' || c == 't' || c == 'r') c = ' ';
			else if (c == 'u') { int k; for (k = 0; k < 4 && *p && *p != '"'; k++) p++; c = '?'; }
			else if (c != '"' && c != '\\' && c != '/') c = '?';
		}
		if (n + 1 < cap) out[n++] = c;
		else if (cut) *cut = 1;
	}
	out[n] = 0;
	return *p == '"' ? p + 1 : NULL;
}
