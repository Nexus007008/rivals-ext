#!/usr/bin/env python3
"""
fetch_wiki.py — holt alle WAFFEN (nicht Skins) samt Bildern aus dem Rivals-Wiki
  https://robloxrivals.fandom.com/wiki/Weapons

Ergebnis wie bei fetch_icons.py: fertige 24-bit BMPs in rivals-ext/icons/
plus index.txt / alias.txt fuer das Overlay.

  * Bilder werden freigestellt, auf einen festen Winkel gedreht, 128x128,
    auf Panel-Hintergrund (10,10,10) komponiert.
  * Anzeigename = Waffenname aus dem Wiki ("Assault Rifle", "Katana", ...).

Aufruf:
  python tools\\fetch_wiki.py            # nutzt Cache art_wiki/
  python tools\\fetch_wiki.py --refresh  # Seite und Bilder neu laden
"""
import html
import os
import re
import sys
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fetch_icons as fi  # normalize(), key_of(), http_bytes()

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.path.join(ROOT, "art_wiki")
OUT = os.path.join(ROOT, "icons")
API = ("https://robloxrivals.fandom.com/api.php?action=parse&page=Weapons"
       "&prop=text&format=json&formatversion=2")

# Namen, die im Spiel anders stehen als im Wiki.
ALIASES = {
    "fist": "Fists", "boxing": "Fists", "knuckles": "Fists",
    "exo": "Exogun", "exogun": "Exogun", "exo gun": "Exogun",
    "paintball": "Paintball Gun", "paintballgun": "Paintball Gun",
    "riot": "Riot Shield", "shield": "Riot Shield", "riotsheld": "Riot Shield",
    "tripmine": "Subspace Tripmine", "subspace": "Subspace Tripmine",
    "subspacetripmine": "Subspace Tripmine", "mine": "Subspace Tripmine",
    "jumppad": "Jump Pad", "trampoline": "Jump Pad",
    "warhorn": "War Horn", "horn": "War Horn",
    "smg": "Uzi", "pistol": "Handgun", "hand gun": "Handgun",
    "energy pistol": "Energy Pistols", "energypistols": "Energy Pistols",
    "nade": "Grenade", "grenade": "Grenade",
    "molotov": "Molotov", "mototv": "Molotov",
    "ak": "Assault Rifle", "ak47": "Assault Rifle", "rifle": "Assault Rifle",
    "assaultrifle": "Assault Rifle",
    "burstrifle": "Burst Rifle", "sniperrifle": "Sniper",
    "glasscannon": "Glass Cannon", "flaregun": "Flare Gun",
    "freezeray": "Freeze Ray", "smokegrenade": "Smoke Grenade",
    "rngdice": "RNG Dice", "glastshard": "Glast Shard",
    "glastshardknife": "Glast Shard", "energyrifle": "Energy Rifle",
    "grenadelauncher": "Grenade Launcher", "battleaxe": "Battle Axe",
    "axe": "Battle Axe", "scythe": "Scythe", "katana": "Katana",
    "sword": "Katana", "knife": "Knife", "dagger": "Daggers",
    "daggers": "Daggers", "spear": "Spear", "maul": "Maul",
    "hammer": "Maul", "chainsaw": "Chainsaw", "bow": "Bow",
    "crossbow": "Crossbow", "minigun": "Minigun", "rpg": "RPG",
    "rocket": "RPG", "shotgun": "Shotgun", "uzi": "Uzi",
    "revolver": "Revolver", "spray": "Spray", "satchel": "Satchel",
    "medkit": "Medkit", "grappler": "Grappler", "flashbang": "Flashbang",
    "holodome": "Holodome", "elixir": "Elixir", "warper": "Warper",
    "gunblade": "Gunblade", "wildcat": "Wildcat", "scepter": "Scepter",
    "shorty": "Shorty", "trowel": "Trowel", "distortion": "Distortion",
    "permafrost": "Permafrost", "flamethrower": "Flamethrower",
    "slingshot": "Slingshot",
}


def page_html(refresh=False):
    os.makedirs(CACHE, exist_ok=True)
    p = os.path.join(CACHE, "page.html")
    if refresh or not os.path.exists(p) or os.path.getsize(p) < 1000:
        data = fi.http_bytes(API)
        import json
        txt = json.loads(data.decode("utf-8", "replace"))["parse"]["text"]
        with open(p, "w", encoding="utf-8") as f:
            f.write(txt)
    return open(p, encoding="utf-8").read()


def tiles(text):
    heads = [(m.start(), m.group(1)) for m in re.finditer(
        r'<span class="mw-headline" id="(Primary|Secondary|Melee|Utility)">', text)]

    def cat_of(pos):
        c = ""
        for q, n in heads:
            if q < pos:
                c = n
        return c

    out = []
    for m in re.finditer(r'<div class="gallery-image-wrapper accent" id="([^"]+)"', text):
        pos = m.start()
        block = text[pos:pos + 4000]
        img = re.search(r'<noscript><img[^>]*?src="([^"]+)"', block)
        cap = re.search(r'<div class="lightbox-caption".*?<a[^>]*>(.*?)</a>', block, re.S)
        name = html.unescape(re.sub(r'<[^>]+>', '', cap.group(1))).strip() if cap else m.group(1)
        url = html.unescape(img.group(1)) if img else ""
        out.append((cat_of(pos), name, url))
    return out


def fetch_image(url):
    """Fandom/Cloudflare blockt direkte Downloads (HTTP 403, challenge).
    Deshalb einmalig ueber den Bild-Proxy wsrv.nl holen."""
    bare = url.split("/revision/")[0]
    proxied = "https://wsrv.nl/?url=" + bare.replace("https://", "")
    req = urllib.request.Request(proxied, headers={
        "User-Agent": ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
                       "AppleWebKit/537.36 (KHTML, like Gecko) "
                       "Chrome/124.0.0.0 Safari/537.36"),
    })
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def main():
    refresh = "--refresh" in sys.argv
    text = page_html(refresh)
    items = tiles(text)
    if not items:
        sys.exit("keine Kacheln auf der Seite gefunden")

    os.makedirs(CACHE, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    # alte Skin-Bilder wegraeumen, sonst bleiben Leichen im Ordner
    for f in os.listdir(OUT):
        if f.lower().endswith(".bmp"):
            os.remove(os.path.join(OUT, f))

    index, seen = [], set()
    for cat, name, url in items:
        if "MISSING" in name.upper():
            continue
        key = fi.key_of(name.replace(" ", ""))
        if not key or key in seen:
            continue

        raw = os.path.join(CACHE, "raw", key + ".png")
        os.makedirs(os.path.dirname(raw), exist_ok=True)
        if refresh or not os.path.exists(raw) or os.path.getsize(raw) < 500:
            try:
                data = fetch_image(url)
            except Exception as e:  # noqa: BLE001
                print(f"  !! {name}: Download {e}")
                continue
            with open(raw, "wb") as f:
                f.write(data)

        from PIL import Image
        try:
            with Image.open(raw) as im:
                out = fi.normalize(im)
        except Exception as e:  # noqa: BLE001
            print(f"  !! {name}: {e}")
            continue
        if out is None:
            print(f"  !! {name}: leer")
            continue

        seen.add(key)
        fname = key + ".bmp"
        out.save(os.path.join(OUT, fname), "BMP")
        index.append((key, name, fname, name, cat))

    index.sort(key=lambda t: (t[4], t[1].lower()))
    with open(os.path.join(OUT, "index.txt"), "w", encoding="utf-8") as f:
        f.write("# key\tdisplay\tfile\tweapon\tcategory\n")
        for key, disp, fname, weapon, cat in index:
            f.write(f"{key}\t{disp}\t{fname}\t{weapon}\t{cat}\n")

    keys = {k for k, *_ in index}
    byname = {fi.key_of(d.replace(" ", "")): k for k, d, *_ in index}
    with open(os.path.join(OUT, "alias.txt"), "w", encoding="utf-8") as f:
        f.write("# alias\tkey\n")
        for alias, weapon in sorted(ALIASES.items()):
            k = byname.get(fi.key_of(weapon.replace(" ", "")))
            if k and alias != k:
                f.write(f"{fi.key_of(alias.replace(' ', ''))}\t{k}\n")

    print(f"{len(index)} Waffen -> {OUT}")
    cats = {}
    for *_, cat in index:
        cats[cat] = cats.get(cat, 0) + 1
    print("  " + ", ".join(f"{k}: {v}" for k, v in sorted(cats.items())))


if __name__ == "__main__":
    main()
