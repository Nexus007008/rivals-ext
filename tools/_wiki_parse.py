import re, html

t = open('wiki_weapons.html', encoding='utf-8').read()

# Alles in Dokumentreihenfolge: Ueberschriften und Galerie-Kacheln
tok = re.compile(
    r'<span class="mw-headline" id="(?P<hid>[^"]+)">|<h2[^>]*>(?P<h2>.*?)</h2>'
    r'|<div class="lightbox-caption"[^>]*>\s*<a[^>]*>(?P<cap>.*?)</a>', re.S)

# einfacher: pro Kachel den Block schneiden
items = re.findall(r'<div class="gallery-image-wrapper accent" id="([^"]+)".*?'
                   r'<noscript><img[^>]*?src="([^"]+)".*?'
                   r'<div class="lightbox-caption".*?>(.*?)</div></div>', t, re.S)
print("Kacheln:", len(items))

heads = [(m.start(), m.group(1)) for m in
         re.finditer(r'<span class="mw-headline" id="(Primary|Secondary|Melee|Utility)">', t)]

def cat_of(pos):
    c = '?'
    for p, n in heads:
        if p < pos:
            c = n
    return c

cache = {}
for h in heads:
    pass

# Positionen der Kacheln bestimmen
out = []
for m in re.finditer(r'<div class="gallery-image-wrapper accent" id="([^"]+)"', t):
    pos = m.start()
    block = t[pos:pos + 4000]
    nimg = re.search(r'<noscript><img[^>]*?src="([^"]+)"', block)
    url = html.unescape(nimg.group(1)) if nimg else ''
    cap = re.search(r'<div class="lightbox-caption".*?<a[^>]*>(.*?)</a>', block, re.S)
    name = re.sub(r'<[^>]+>', '', cap.group(1)).strip() if cap else m.group(1)
    name = html.unescape(name)
    out.append((cat_of(pos), name, url))

for c, n, u in out:
    print(f"{c:10} {n:<22} {u.split('/revision')[0].split('/images/')[-1]}")
