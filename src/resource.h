/**
  resource.h
  Faro: how much of your Claude plan is left, on every computer you use.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 14, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Resource and command identifiers, shared by app.rc and the C files.
**/

#ifndef FARO_RESOURCE_H
#define FARO_RESOURCE_H

#define IDI_APP             1
#define IDI_TILE_FIRST      11      /* the icon on each tile colour, in the order of ICON_* */
#define IDR_PROBE_WINDOWS   101
#define IDR_PROBE_POSIX     102

#define IDM_REFRESH         1001
#define IDM_SETTINGS        1002
#define IDM_SHOWHIDE        1003
#define IDM_ABOUT           1004
#define IDM_UPDATES         1005
#define IDM_EXIT            1006
#define IDM_RESETPOS        1007
#define IDM_LANG_EN         1010
#define IDM_LANG_JP         1011
#define IDM_LANG_ES         1012
#define IDM_THEME_FIRST     1020    /* one per theme, in the order of THEME_* */
#define IDM_ICON_FIRST      1030    /* one per icon colour, in the order of ICON_* */

#endif
