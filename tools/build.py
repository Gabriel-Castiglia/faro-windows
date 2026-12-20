"""
Faro -- builds build/faro.exe from src/.
Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
Date: December 14, 2026
SPDX-License-Identifier: GPL-2.0-only

    python tools/build.py

Needs mingw-w64 GCC and windres on the PATH (MSYS2 or WinLibs) and nothing else. The
executable is static: it runs on a machine with no runtime installed, from any folder.
"""

import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
BUILD = ROOT / "build"
SOURCES = ["faro.c", "config.c", "probe.c", "draw.c", "settings_ui.c", "ping.c", "ping_ui.c", "layout.c", "json_mini.c", "update.c", "updui.c", "selftest.c"]
LIBS = ["comctl32", "comdlg32", "gdi32", "gdiplus", "shell32", "winhttp", "bcrypt", "advapi32", "user32", "ole32"]


def run(cmd):
    print(" ".join(str(c) for c in cmd))
    if subprocess.run(cmd).returncode:
        sys.exit("BUILD FAILED")


def main():
    BUILD.mkdir(exist_ok=True)
    run(["windres", "-I", SRC, SRC / "app.rc", "-O", "coff", "-o", BUILD / "app.res"])
    # Some mingw-w64 builds (WinLibs) link a default-manifest.o of their own next to ours, and
    # the program ends up with two manifests. An empty one found first (-B) keeps only ours.
    nodef = BUILD / "nodefman"
    nodef.mkdir(exist_ok=True)
    (nodef / "empty.c").write_text("\n", encoding="ascii")
    run(["gcc", "-c", nodef / "empty.c", "-o", nodef / "default-manifest.o"])
    run(["gcc", "-B" + str(nodef) + os.sep, "-std=c11", "-O2", "-Wall", "-Wextra",
         "-municode", "-mwindows", "-static", "-DUNICODE", "-D_UNICODE", "-I", SRC,
         "-o", BUILD / "faro.exe", *[SRC / s for s in SOURCES], BUILD / "app.res", *[f"-l{l}" for l in LIBS], "-lm"])
    print(f"Built: {BUILD / 'faro.exe'}")


if __name__ == "__main__":
    main()
