/**
  json_mini.h
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 16, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The little JSON the program reads: the line the probes print and GitHub's release data. Both
  are looked up by key, without building a tree.
**/

#ifndef FARO_JSON_MINI_H
#define FARO_JSON_MINI_H

#include <stddef.h>

/* JSON white space. */
int isWs(char c);

/* The value of the next "key": from p on, or NULL. */
const char* jsonAt(const char* p, const char* key);

/* The JSON string whose opening quote p points at, into out (always terminated). Line breaks and
 * tabs become spaces, and a \uXXXX becomes '?'. Returns what follows the string, or NULL when it
 * is not a string or has no end. *cut (when given) says whether it was too long for out. */
const char* jsonString(const char* p, char* out, size_t cap, int* cut);

#endif
