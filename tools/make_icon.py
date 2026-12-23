"""
Faro -- turns the icon (assets/icon.svg: a lighthouse sending its beam over a rounded tile)
into the program's icons, one for each tile colour of the palette.
Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
Date: December 14, 2026
SPDX-License-Identifier: GPL-2.0-only

    python tools/make_icon.py          (needs Pillow and Microsoft Edge, which Windows has)

The drawing uses the tile colour #3FA9E6 for the tile and the stripes of the tower, and
#9FD4F3 for the beam. For each colour of the palette both are replaced (the beam becomes the
tile colour mixed with white), the SVG is drawn by Edge in headless mode at 1024 px and
reduced, so every size has smooth edges.

Writes:
  assets/app.ico                    the program's icon, on the default tile, 16-256 px
  assets/icons/faro_<key>.ico       the same on each tile colour, for the notification area
                                    and the windows when that colour is chosen
  docs/images/icon_<key>.png        each colour at 256 px, for anyone who wants to use them
  docs/images/icon_palette.png      the whole palette in one picture, for the README
"""

import os
import subprocess
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
TILE, BEAM = "#3FA9E6", "#9FD4F3"

# key, tile colour, beam colour (None: the tile mixed with white); the order is the program's
# (ICON_* in faro.h). On the dark tile a grey beam looks dull: there it is the lamp's yellow, dimmed.
PALETTE = [
    ("night", "#22242C", "#8A7F52"),
    ("blue", "#3FA9E6", None),
    ("teal", "#2A9D8F", None),
    ("amber", "#E09630", None),
    ("red", "#CD4840", None),
    ("purple", "#7E5BD6", None),
]
DEFAULT = "blue"
SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
EDGE = [Path(os.path.expandvars(p)) for p in (r"%ProgramFiles(x86)%\Microsoft\Edge\Application\msedge.exe",
                                               r"%ProgramFiles%\Microsoft\Edge\Application\msedge.exe")]


def mix_white(hex_colour, amount):
    rgb = [int(hex_colour[i:i + 2], 16) for i in (1, 3, 5)]
    return "#" + "".join(f"{round(c + (255 - c) * amount):02X}" for c in rgb)


def render(svg_text, out_png, work):
    """The SVG drawn by headless Edge on a transparent page, 1024 x 1024."""
    edge = next((p for p in EDGE if p.exists()), None)
    if not edge:
        raise SystemExit("Microsoft Edge not found")
    page = work / "icon.html"
    page.write_text("<!doctype html><html><body style='margin:0;background:transparent'>"
                    + svg_text.replace('width="1024" height="1024"', 'width="1024" height="1024" style="display:block"')
                    + "</body></html>", encoding="utf-8")
    subprocess.run([str(edge), "--headless=new", "--disable-gpu", "--no-first-run", "--hide-scrollbars",
                    "--default-background-color=00000000", "--window-size=1024,1024",
                    f"--user-data-dir={work / 'profile'}", f"--screenshot={out_png}", page.as_uri()],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)


def main():
    svg = (ROOT / "assets" / "icon.svg").read_text(encoding="utf-8")
    if TILE not in svg or BEAM not in svg:
        raise SystemExit(f"make_icon.py: the icon no longer uses {TILE} and {BEAM}")
    images = ROOT / "docs" / "images"
    icons = ROOT / "assets" / "icons"
    images.mkdir(parents=True, exist_ok=True)
    icons.mkdir(parents=True, exist_ok=True)
    smalls = []
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        for key, tile, beam in PALETTE:
            png = work / f"{key}.png"
            render(svg.replace(BEAM, beam or mix_white(tile, 0.55)).replace(TILE, tile), png, work)
            big = Image.open(png).convert("RGBA")
            small = big.resize((256, 256), Image.LANCZOS)
            small.save(icons / f"faro_{key}.ico", sizes=[(n, n) for n in SIZES])
            if key == DEFAULT:
                small.save(ROOT / "assets" / "app.ico", sizes=[(n, n) for n in SIZES])
            small.save(images / f"icon_{key}.png")
            smalls.append(small)
    sheet = Image.new("RGBA", (len(smalls) * 276 + 20, 296), (0, 0, 0, 0))
    for i, sm in enumerate(smalls):
        sheet.alpha_composite(sm, (20 + i * 276, 20))
    sheet.save(images / "icon_palette.png")
    print("icons written:", ", ".join(k for k, _, _ in PALETTE))


if __name__ == "__main__":
    main()
