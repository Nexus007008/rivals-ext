#!/usr/bin/env python3
"""check_panel.py — prueft panel_preview.png rechnerisch:
   Panel-Rahmen, Zeilenhoehen, jedes Icon-Feld gefuellt, jeder Name gesetzt.
"""
import os
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
im = np.asarray(Image.open(os.path.join(ROOT, "panel_preview.png")).convert("RGB")).astype(np.int16)

BG = np.array([10, 10, 10])
frame = np.abs(im - np.array([0, 200, 120])).sum(axis=2) < 40
ys, xs = np.nonzero(frame)
if len(xs) == 0:
    raise SystemExit("kein Panel-Rahmen gefunden")
x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
print(f"Panel-Rahmen: x {x0}..{x1}  y {y0}..{y1}  ({x1-x0+1} x {y1-y0+1})")

body = im[y0:y1, x0:x1]
ink = np.abs(body - BG).sum(axis=2) > 24
print(f"Inhalt: {ink.mean()*100:.1f}% der Panel-Flaeche")

# erwartete Bloecke: 6 Gegner, Icons 34px in 2 Spalten, Zeilen 38px
W = x1 - x0 + 1
pad, icon, itemh, headh, blockh = 10, 34, 38, 22, 6
colw = (W - 2 * pad) // 2
fakes = [2, 3, 2, 4, 1, 2]

cy = headh + blockh
ok = True
for i, n in enumerate(fakes):
    rows = (n + 1) // 2
    for j in range(n):
        cx = pad + (j % 2) * colw
        yy = cy + headh + (j // 2) * itemh
        box = ink[yy + 2:yy + icon, cx + 2:cx + icon]
        fill = box.mean() * 100 if box.size else 0
        lab = ink[yy:yy + icon, cx + icon + 5:cx + colw - 4]
        labfill = lab.mean() * 100 if lab.size else 0
        state = "ok" if fill > 1.5 and labfill > 2.0 else "LEER"
        if state != "ok":
            ok = False
        print(f"  Gegner {i+1} Waffe {j+1}: Icon {fill:5.1f}%  Name {labfill:5.1f}%  {state}")
    cy += headh + rows * itemh + 4
print("-> alle Felder gefuellt" if ok else "-> FEHLER: leere Felder")
