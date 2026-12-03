#!/usr/bin/env python3
"""panel_preview.py — schneidet das Panel aus panel_test.bmp und baut
               zusaetzlich einen Kontaktabzug aller Waffen-Icons.

  panel_preview.png   Panel oben rechts, 1:1
  icons/_sheet.png    alle 83 Icons als Raster mit Namen (Rotations-Kontrolle)
"""
import os
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "panel_test.bmp")
ICON_DIR = os.path.join(ROOT, "icons")


def crop_panel():
    im = Image.open(SRC).convert("RGB")
    w, h = im.size
    # Panel sitzt rechts oben, 430 px breit (ui = h/1080), Start y = 110
    ui = max(1, int(h / 1080.0 + 0.5))
    pw = 430 * ui
    x = w - pw - 20 * ui
    box = (x - 6, 100 * ui, w - 10 * ui, min(h, 100 * ui + 780 * ui))
    out = im.crop(box)
    out.save(os.path.join(ROOT, "panel_preview.png"))
    return out


def sheet():
    entries = []
    with open(os.path.join(ICON_DIR, "index.txt"), encoding="utf-8") as f:
        for ln in f:
            if ln.startswith("#") or "\t" not in ln:
                continue
            key, disp, fn = ln.rstrip("\n").split("\t")[:3]
            entries.append((disp, fn))
    cell, cols = 104, 8
    rows = (len(entries) + cols - 1) // cols
    out = Image.new("RGB", (cols * cell, rows * (cell + 16)), (10, 10, 10))
    dr = ImageDraw.Draw(out)
    for i, (disp, fn) in enumerate(entries):
        x = (i % cols) * cell
        y = (i // cols) * (cell + 16)
        ic = Image.open(os.path.join(ICON_DIR, fn)).convert("RGB")
        out.paste(ic, (x + (cell - ic.width) // 2, y + 8))
        dr.text((x + 4, y + cell + 2), disp[:16], fill=(200, 200, 200))
    out.save(os.path.join(ICON_DIR, "_sheet.png"))
    return len(entries)


if __name__ == "__main__":
    p = crop_panel()
    n = sheet()
    print(f"panel_preview.png {p.size}   _sheet.png {n} Icons")
