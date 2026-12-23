"""
Faro -- builds the program and its setup, out/Faro-Setup-<version>.exe.
Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
Date: December 14, 2026
SPDX-License-Identifier: GPL-2.0-only

    python tools/make_installer.py

Needs what tools/build.py needs and Inno Setup 6 (winget install JRSoftware.InnoSetup). The
version comes from src/version.h, the only place it is written.
"""

import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ISCC = [Path(os.path.expandvars(p)) for p in (r"%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe",
                                               r"%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe")]


def main():
    version = re.search(r'#define FARO_VERSION_STR\s+"([\d.]+)"', (ROOT / "src" / "version.h").read_text(encoding="utf-8")).group(1)
    if subprocess.run([sys.executable, str(ROOT / "tools" / "build.py")]).returncode:
        sys.exit("build failed")
    iscc = next((p for p in ISCC if p.exists()), None)
    if not iscc:
        sys.exit("Inno Setup 6 not found (winget install JRSoftware.InnoSetup)")
    if subprocess.run([str(iscc), "/Q", f"/DAppVersion={version}", str(ROOT / "installer" / "Faro.iss")]).returncode:
        sys.exit("ISCC failed")
    print(f"Built: {ROOT / 'out' / f'Faro-Setup-{version}.exe'}")


if __name__ == "__main__":
    main()
