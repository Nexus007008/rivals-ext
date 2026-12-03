import math, os, sys
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAW = os.path.join(ROOT, "art_wiki", "raw")


def angle_of(im):
    a = np.asarray(im.convert("RGBA").getchannel("A")) if "A" in im.mode or im.mode == "RGBA" else None
    rgba = im.convert("RGBA")
    a = np.asarray(rgba.getchannel("A"))
    if (a > 12).sum() < 50:
        rgb = np.asarray(rgba.convert("RGB")).astype(np.int16)
        # weisser Hintergrund?
        m = (np.abs(rgb - 255).sum(axis=2) > 40)
    else:
        m = a > 12
    ys, xs = np.nonzero(m)
    cx, cy = xs.mean(), ys.mean()
    dx, dy = xs - cx, ys - cy
    cxx, cyy, cxy = (dx * dx).mean(), (dy * dy).mean(), (dx * dy).mean()
    tr, det = cxx + cyy, cxx * cyy - cxy * cxy
    lam = tr / 2 + math.sqrt(max(tr * tr / 4 - det, 0.0))
    vx, vy = (cxy, lam - cxx) if abs(cxy) > 1e-12 else (1.0, 0.0)
    return math.degrees(math.atan2(vy, vx)), len(xs)


angs = []
for f in sorted(os.listdir(RAW)):
    if not f.endswith(".png"):
        continue
    with Image.open(os.path.join(RAW, f)) as im:
        ang, n = angle_of(im)
        mode = im.mode
    angs.append((f[:-4], ang, n, mode))

print(f"{len(angs)} Bilder")
for n, a, c, m in angs:
    print(f"  {n:<22} {a:+8.2f}  px={c:6}  mode={m}")

vals = np.array([a for _, a, _, _ in angs])
# Winkel sind mod 180 zu vergleichen
rel = ((vals - np.median(vals) + 90) % 180) - 90
print(f"\nStreuung: median={np.median(vals):+.1f}  |abw|<=10: {(abs(rel)<=10).sum()}/{len(vals)}"
      f"  <=20: {(abs(rel)<=20).sum()}  max={abs(rel).max():.1f}")
