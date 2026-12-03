#!/usr/bin/env python3
"""verify_icons.py — prueft die erzeugten Overlay-Bitmaps.

* liegt die Waffe nach der Rotation auf dem festen Winkel (-38 Grad)?
* zeigt die Spitze nach rechts-oben?
* ist der Kasten gefuellt (nicht leer, nicht am Rand abgeschnitten)?

Aufruf: python tools\\verify_icons.py
"""
import math
import os
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ICONS = os.path.join(ROOT, "icons")
BG = (10, 10, 10)
TARGET = -38.0


def stats(path):
    im = Image.open(path).convert("RGB")
    a = np.asarray(im)
    mask = (np.abs(a.astype(np.int16) - np.array(BG)).sum(axis=2) > 26)
    ys, xs = np.nonzero(mask)
    if len(xs) < 30:
        return None
    cx, cy = xs.mean(), ys.mean()
    dx, dy = xs - cx, ys - cy
    cxx, cyy, cxy = (dx * dx).mean(), (dy * dy).mean(), (dx * dy).mean()
    tr, det = cxx + cyy, cxx * cyy - cxy * cxy
    lam = tr / 2 + math.sqrt(max(tr * tr / 4 - det, 0.0))
    vx, vy = (cxy, lam - cxx) if abs(cxy) > 1e-9 else (1.0, 0.0)
    ang = math.degrees(math.atan2(vy, vx))
    # Spitze = Punkt mit groesster Projektion auf die Hauptachse
    ax, ay = math.cos(math.radians(ang)), math.sin(math.radians(ang))
    proj = dx * ax + dy * ay
    i = int(np.argmax(np.abs(proj)))
    tipx, tipy = xs[i] - cx, ys[i] - cy
    tip_ang = math.degrees(math.atan2(tipy, tipx))
    # Winkel der Hauptachse auf -180..180 um die Zielachse gelegt
    d = (ang - TARGET + 90) % 180 - 90
    cover = mask.sum() / float(mask.size)
    bbox = im.getchannel("R").point(lambda v: 255 if abs(v - BG[0]) > 8 else 0).getbbox()
    return d, tip_ang, cover, bbox, im.size


def main():
    bad = []
    files = sorted(f for f in os.listdir(ICONS) if f.lower().endswith(".bmp"))
    for f in files:
        r = stats(os.path.join(ICONS, f))
        if not r:
            bad.append((f, "leer"))
            continue
        d, tip, cover, bbox, size = r
        if abs(d) > 6.0:
            bad.append((f, f"Achse {d:+.1f} Grad"))
        if not (-95.0 < tip < -8.0):
            bad.append((f, f"Spitze {tip:+.0f} Grad"))
        if cover < 0.05:
            bad.append((f, f"nur {cover*100:.0f}% Flaeche"))
        if bbox and (bbox[0] < 2 or bbox[1] < 2 or bbox[2] > size[0] - 2 or bbox[3] > size[1] - 2):
            bad.append((f, "am Rand abgeschnitten"))
    print(f"{len(files)} Bitmaps geprueft, {len(bad)} auffaellig")
    for f, why in bad:
        print(f"  {f:<34} {why}")


if __name__ == "__main__":
    main()
