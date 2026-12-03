import os, re, urllib.request

p = 'art_wiki/page.html' if os.path.exists('art_wiki/page.html') else 'wiki_weapons.html'
t = open(p, encoding='utf-8').read()
m = re.search(r'<noscript><img[^>]*?src="([^"]*Katana_Icon[^"]*)"', t)
url = m.group(1)
print('URL:', url)

ua = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36')
cands = [url, url.replace('/scale-to-width-down/140', ''), url.split('/revision')[0]]
for c in cands:
    for hdr in ({'User-Agent': ua},
                {'User-Agent': ua, 'Referer': 'https://robloxrivals.fandom.com/wiki/Weapons',
                 'Accept': 'image/png,image/*;q=0.8'}):
        try:
            r = urllib.request.urlopen(urllib.request.Request(c, headers=hdr), timeout=30)
            print('OK', len(r.read()), c[:90], list(hdr))
        except Exception as e:
            print('ERR', e, c[:80], list(hdr))
