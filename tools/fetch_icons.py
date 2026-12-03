#!/usr/bin/env python3
"""
fetch_icons.py — zieht die Waffen-Icons aus
  https://github.com/AbegAshford/fleasion-rivals-configs  (Ordner preview/*_Icon.webp)

und macht daraus fertige Overlay-Bitmaps:

  * freistellen (Alpha-Bounding-Box)
  * Rotation normalisieren: Hauptachse des Umrisses (PCA) wird auf einen festen
    Winkel gedreht, Spitze/Muendung zeigt immer nach rechts-oben (-38 Grad).
    Damit liegen alle Waffen gleich im Kasten.
  * auf 128x128 einpassen, auf Panel-Hintergrund (10,10,10) komponiert
  * 24-bit BMP -> im Overlay per BitBlt zeichenbar, ohne GDI+/Alpha

Ausgabe:
  rivals-ext/icons/<Key>.bmp
  rivals-ext/icons/index.txt    Key <TAB> Anzeigename <TAB> Datei
  rivals-ext/icons/alias.txt    Alias   <TAB> Key        (Basiswaffen -> Skin-Icon)

Aufruf:
  python tools\\fetch_icons.py            # nutzt Cache in art_src/
  python tools\\fetch_icons.py --refresh  # laedt neu aus dem Netz
"""
import io
import json
import math
import os
import re
import sys
import urllib.parse
import urllib.request

import numpy as np
from PIL import Image

REPO = "AbegAshford/fleasion-rivals-configs"
BRANCH = "main"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.path.join(ROOT, "art_src")
OUT = os.path.join(ROOT, "icons")

CANVAS = 128
PAD = 6
TARGET_DEG = -38.0          # Zielrichtung der Waffenspitze (Bildschirmkoordinaten, y nach unten)
BG = (10, 10, 10)           # Panel-Hintergrund im Overlay

# Anzeigenamen, die sich nicht sauber aus dem Dateinamen ableiten lassen.
PRETTY = {
    "AK-47": "AK-47", "AKEY-47": "AKey-47", "AUG": "AUG", "Aces": "Aces",
    "AirHorn": "Air Horn", "Anchor": "Anchor", "ArchCrossbow": "Arch Crossbow",
    "ArchKatana": "Arch Katana", "ArchMolotov": "Arch Molotov",
    "Armature001": "Armature", "BalloonShotgun": "Balloon Shotgun",
    "BanHammer": "Ban Hammer", "BatBow": "Bat Bow", "BatDaggers": "Bat Daggers",
    "BatScythe": "Bat Scythe", "BoneclawHorn": "Boneclaw Horn",
    "BoneclawRevolver": "Boneclaw Revolver", "BoneclawRifle": "Boneclaw Rifle",
    "BounceHouse": "Bounce House", "BrassKnuckles": "Brass Knuckles",
    "BugNet": "Bug Net", "Buzzsaw": "Buzzsaw", "Caladbolg": "Caladbolg",
    "CandyCane": "Candy Cane", "CryoScythe": "Cryo Scythe",
    "CrystalDaggers": "Crystal Daggers", "CrystalKatana": "Crystal Katana",
    "CrystalScythe": "Crystal Scythe", "DontPress": "Do Not Press",
    "DreamBow": "Dream Bow", "Dynamite": "Dynamite",
    "EnergyShield": "Energy Shield", "EventHorizon": "Event Horizon",
    "EyethingSniper": "Eye Thing Sniper", "FighterJet": "Fighter Jet",
    "FrostbiteBow": "Frostbite Bow", "GingerbreadAUG": "Gingerbread AUG",
    "GumballHandgun": "Gumball Handgun", "HyperlaserGuns": "Hyperlaser",
    "KeyBow": "Key Bow", "KeySpray": "Key Spray", "Keylisong": "Keylisong",
    "Keynade": "Keynade", "Keynais": "Keynais", "Keyper": "Keyper",
    "Keyrambit": "Keyrambit", "Keyshot": "Keyshot", "KeystRifle": "Keyst Rifle",
    "Keytana": "Keytana", "Keythe": "Keythe", "KeyttleAxe": "Keyttle Axe",
    "Keyvolver": "Keyvolver", "Keyzi": "Keyzi", "KrakenSniper": "Kraken Sniper",
    "LinkedSword": "Linked Sword", "MammothHorn": "Mammoth Horn",
    "Megaphone": "Megaphone", "MidnightFestiveExogun": "Midnight Exogun",
    "NordicAxe": "Nordic Axe", "NotebookSatchel": "Notebook Satchel",
    "PalmScythe": "Palm Scythe", "PearlExogun": "Pearl Exogun",
    "PearlRifle": "Pearl Rifle", "Pencil": "Pencil", "PixelBurst": "Pixel Burst",
    "PixelHandgun": "Pixel Handgun", "PixelSniper": "Pixel Sniper",
    "PumpkinClaws": "Pumpkin Claws", "RPKEY": "RPKey",
    "RiptideKatana": "Riptide Katana", "Saber": "Saber",
    "SakuraScythe": "Sakura Scythe", "Singularity": "Singularity",
    "SnowballGun": "Snowball Gun", "SprayBottle": "Spray Bottle",
    "Spring": "Spring", "StealthHandgun": "Stealth Handgun",
    "StudioLight": "Studio Light", "TommyGun": "Tommy Gun",
    "Trumpet": "Trumpet", "VexedCandle": "Vexed Candle",
    "VoidPistols": "Void Pistols", "WaterBalloon": "Water Balloon",
}

# Basiswaffen-Kategorien: der Anzeigename im Panel ist die WAFFE, nicht der
# Skin. Quelle ist die Ordnerstruktur im Repo (README verlinkt jedes Icon auf
# seinen skins/<Gruppe>/<Waffe>/...-Pfad).
CATEGORY_FIX = {
    "Assult Rifle": "Assault Rifle",
    "Hand gun": "Handgun",
    "Energy pistols": "Energy Pistols",
    "Greanade": "Grenade",
    "Mototv": "Molotov",
    "Jumppad": "Jump Pad",
    "WarHorn": "War Horn",
    "Warpstone": "Warp Stone",
    "subspacetripmine": "Trip Mine",
    "GunBlade": "Gunblade",
}

# Icons ohne README-Verknuepfung -> Waffe (bewusst leer, wenn unklar).
CATEGORY_MANUAL = {
    "Keyshot": "",
    "StudioLight": "",
    "BoneclawHorn": "War Horn",
}

def category_of(key, preview_to_weapon):
    if key in CATEGORY_MANUAL and CATEGORY_MANUAL[key]:
        return CATEGORY_MANUAL[key]
    w = preview_to_weapon.get(key, "")
    return CATEGORY_FIX.get(w, w)


def weapon_map():
    """preview-Key -> Waffenname (aus den skins/-Pfaden im README)."""
    try:
        raw = http_bytes(
            f"https://raw.githubusercontent.com/{REPO}/{BRANCH}/README.md")
    except Exception as e:  # noqa: BLE001
        print(f"  !! README nicht lesbar: {e}")
        return {}
    text = raw.decode("utf-8", "replace")
    out = {}
    for path, img in re.findall(
            r'<a href="(skins/[^"]+\.json)"[^>]*><img src="preview/([^"]+)_Icon\.webp"',
            text):
        seg = path.split("/")
        if len(seg) < 4:
            continue
        out[key_of(urllib.parse.unquote(os.path.basename(img)) + ".webp")] = \
            urllib.parse.unquote(seg[2])
    return out
# Wird nur benutzt, wenn der Tool-Name des Gegners keinen eigenen Treffer hat.
# Bewusst nur Zuordnungen, bei denen das Icon dieselbe WAFFE zeigt — kein
# Slingshot->Bow, kein Medkit->Satchel: da lieber gar kein Bild als die
# falsche Waffe.
ALIASES = {
    "assaultrifle": "AK-47", "rifle": "AK-47", "ak47": "AK-47", "ak": "AK-47",
    "aug": "AUG", "g36": "AUG",
    "burst": "PixelBurst", "burstrifle": "PixelBurst",
    "bow": "DreamBow", "crossbow": "ArchCrossbow",
    "minigun": "FighterJet",
    "paintball": "SnowballGun", "rpg": "RPKEY", "rocket": "RPKEY",
    "shotgun": "BalloonShotgun", "sniper": "KrakenSniper",
    "battleaxe": "NordicAxe", "axe": "NordicAxe",
    "chainsaw": "Buzzsaw", "fist": "BrassKnuckles", "boxing": "BrassKnuckles",
    "maul": "BanHammer", "hammer": "BanHammer",
    "riot": "EnergyShield", "shield": "EnergyShield",
    "scythe": "PalmScythe",
    "katana": "CrystalKatana", "sword": "LinkedSword",
    "knife": "Caladbolg", "dagger": "CrystalDaggers", "daggers": "CrystalDaggers",
    "balisong": "Keylisong",
    "energypistol": "VoidPistols", "energypistols": "VoidPistols",
    "exo": "PearlExogun", "exogun": "PearlExogun",
    "handgun": "GumballHandgun", "pistol": "GumballHandgun",
    "revolver": "BoneclawRevolver", "uzi": "Keyzi", "smg": "Keyzi",
    "spray": "SprayBottle", "grenade": "Dynamite", "nade": "Dynamite",
    "jumppad": "BounceHouse", "trampoline": "BounceHouse",
    "satchel": "NotebookSatchel",
    "molotov": "ArchMolotov", "mototv": "ArchMolotov",
    "warhorn": "AirHorn", "horn": "AirHorn",
    "tripmine": "DontPress", "mine": "DontPress", "trip": "DontPress",
    "knuckles": "BrassKnuckles",
}


def http_json(url):
    req = urllib.request.Request(url, headers={"User-Agent": "rivals-ext"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.loads(r.read().decode("utf-8"))


def http_bytes(url):
    req = urllib.request.Request(url, headers={"User-Agent": "rivals-ext"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def key_of(fname):
    """'ArchKatana_Icon.webp' -> 'ArchKatana'"""
    k = fname[:-len(".webp")] if fname.lower().endswith(".webp") else fname
    if k.endswith("_Icon"):
        k = k[:-len("_Icon")]
    k = k.replace("'", "").replace(" ", "").replace(".", "")
    return k


def display_of(key):
    if key in PRETTY:
        return PRETTY[key]
    out = []
    for i, ch in enumerate(key):
        if i and ch.isupper() and (key[i - 1].islower() or key[i - 1].isdigit()):
            out.append(" ")
        out.append(ch)
    return "".join(out)


def fetch_all(refresh=False):
    os.makedirs(CACHE, exist_ok=True)
    listing = http_json(
        f"https://api.github.com/repos/{REPO}/git/trees/{BRANCH}?recursive=1")
    files = [t["path"] for t in listing["tree"]
             if t["type"] == "blob"
             and t["path"].startswith("preview/")
             and t["path"].lower().endswith("_icon.webp")]
    if not files:
        sys.exit("keine Icons im Repo gefunden")

    got = []
    for path in sorted(files):
        name = path.split("/", 1)[1]
        dst = os.path.join(CACHE, name)
        if refresh or not os.path.exists(dst) or os.path.getsize(dst) < 200:
            url = (f"https://raw.githubusercontent.com/{REPO}/{BRANCH}/"
                   + urllib.parse.quote(path))
            try:
                data = http_bytes(url)
            except Exception as e:  # noqa: BLE001
                print(f"  !! {name}: {e}")
                continue
            with open(dst, "wb") as f:
                f.write(data)
        got.append(name)
    print(f"{len(got)} Icons im Cache ({CACHE})")
    return got


def opaque_points(im, thr=40):
    a = np.asarray(im.getchannel("A"), dtype=np.uint8)
    ys, xs = np.nonzero(a > thr)
    if len(xs) < 200:                       # sehr kleine/weiche Icons
        ys, xs = np.nonzero(a > 12)
    return xs.astype(np.float64), ys.astype(np.float64), a


def principal_angle(xs, ys):
    """Winkel der Hauptachse in Grad (0 = waagerecht, positiv = im Uhrzeigersinn)."""
    cx, cy = xs.mean(), ys.mean()
    dx, dy = xs - cx, ys - cy
    cov_xx = float((dx * dx).mean())
    cov_yy = float((dy * dy).mean())
    cov_xy = float((dx * dy).mean())
    # Eigenvektor zum groessten Eigenwert
    tr = cov_xx + cov_yy
    det = cov_xx * cov_yy - cov_xy * cov_xy
    lam = tr * 0.5 + math.sqrt(max(tr * tr * 0.25 - det, 0.0))
    vx, vy = (lam - cov_yy + 1e-12), (cov_xy + 1e-12)
    if abs(cov_xy) > 1e-9:
        vx, vy = cov_xy, lam - cov_xx
    if abs(vx) < 1e-9 and abs(vy) < 1e-9:
        vx, vy = 1.0, 0.0
    return math.degrees(math.atan2(float(vy), float(vx))), (float(cx), float(cy))


def normalize(img):
    """Freistellen + Rotation auf TARGET_DEG + quadratisch einpassen."""
    rgba = img.convert("RGBA")
    bbox = rgba.getchannel("A").getbbox()
    if bbox:
        rgba = rgba.crop(bbox)
    w, h = rgba.size
    if w < 4 or h < 4:
        return None

    xs, ys, _ = opaque_points(rgba)
    if len(xs) < 20:
        return None
    ang, (cx, cy) = principal_angle(xs, ys)

    # Spitze = die duennere Seite (Muendung, Klinge) — nicht die laengere:
    # bei Gewehren ist der Schaft laenger als der Lauf.
    ax, ay = math.cos(math.radians(ang)), math.sin(math.radians(ang))
    proj = (xs - cx) * ax + (ys - cy) * ay
    hi = float(np.percentile(proj, 99.0))
    lo = float(np.percentile(proj, 1.0))
    n_pos = float((proj > 0.0).sum())
    n_neg = float((proj < 0.0).sum())
    d_pos = n_pos / max(hi, 1e-6)
    d_neg = n_neg / max(-lo, 1e-6)
    dmax = max(d_pos, d_neg)
    if dmax > 0.0 and abs(d_pos - d_neg) / dmax > 0.10:
        flip = d_neg < d_pos          # duenne Seite nach vorne
    else:
        flip = abs(lo) > abs(hi)      # sonst die laengere Seite
    if flip:
        ang += 180.0

    rot = TARGET_DEG - ang
    # Pillow dreht gegen den Uhrzeigersinn bei positivem Winkel
    big = rgba.rotate(-rot, resample=Image.BICUBIC, expand=True)

    bb = big.getchannel("A").getbbox()
    if bb:
        big = big.crop(bb)

    side = max(big.size)
    sq = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    sq.paste(big, ((side - big.size[0]) // 2, (side - big.size[1]) // 2), big)

    inner = CANVAS - 2 * PAD
    scale = min(inner / sq.size[0], inner / sq.size[1])
    nw, nh = max(1, int(round(sq.size[0] * scale))), max(1, int(round(sq.size[1] * scale)))
    sq = sq.resize((nw, nh), Image.LANCZOS)

    canvas = Image.new("RGB", (CANVAS, CANVAS), BG)
    px = (CANVAS - nw) // 2
    py = (CANVAS - nh) // 2

    # dezenter Rand, damit die Waffe auch auf dunklem Panel Kontur hat
    glow = sq.getchannel("A").point(lambda v: 70 if v > 8 else 0)
    glow_im = Image.new("RGB", (nw, nh), (0, 120, 80))
    canvas.paste(glow_im, (px, py), glow)
    canvas.paste(sq, (px, py), sq)
    return canvas


def main():
    refresh = "--refresh" in sys.argv
    files = fetch_all(refresh)
    wmap = weapon_map()

    os.makedirs(OUT, exist_ok=True)
    index, seen = [], set()
    missing_cat = []
    for name in files:
        key = key_of(name)
        if key in seen:
            continue
        src = os.path.join(CACHE, name)
        try:
            with Image.open(src) as im:
                out = normalize(im)
        except Exception as e:  # noqa: BLE001
            print(f"  !! {name}: {e}")
            continue
        if out is None:
            print(f"  !! {name}: leer")
            continue
        seen.add(key)
        fname = key + ".bmp"
        out.save(os.path.join(OUT, fname), "BMP")
        weapon = category_of(key, wmap)
        if not weapon:
            missing_cat.append(key)
        index.append((key, display_of(key), fname, weapon))

    index.sort(key=lambda t: t[0].lower())
    with open(os.path.join(OUT, "index.txt"), "w", encoding="utf-8") as f:
        f.write("# key\tdisplay\tfile\tweapon\n")
        for key, disp, fname, weapon in index:
            f.write(f"{key}\t{disp}\t{fname}\t{weapon}\n")

    keys = {k for k, _, _, _ in index}
    with open(os.path.join(OUT, "alias.txt"), "w", encoding="utf-8") as f:
        f.write("# alias\tkey\n")
        for alias in sorted(ALIASES):
            k = ALIASES[alias]
            if k in keys:
                f.write(f"{alias}\t{k}\n")

    print(f"{len(index)} Bitmaps -> {OUT}")
    if missing_cat:
        print("  ohne Waffennamen: " + ", ".join(missing_cat))


if __name__ == "__main__":
    main()
