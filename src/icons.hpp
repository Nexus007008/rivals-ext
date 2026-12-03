#pragma once
#include "common.hpp"

// ------------------------------------------------------------
//  Waffen-Icons fuer das Inventar-Panel
//
//  Die Bitmaps liegen als 24-bit BMP in <exe>\\icons\\ und sind dort schon
//  fertig aufbereitet (freigestellt, gleiche Rotation, auf Panel-Hintergrund
//  komponiert). Erzeugt werden sie von tools\\fetch_icons.py aus
//  https://github.com/AbegAshford/fleasion-rivals-configs (preview/*_Icon.webp).
//
//  index.txt  Key <TAB> Anzeigename <TAB> Datei
//  alias.txt  Alias <TAB> Key        (Basiswaffe -> Skin-Icon)
//
//  Zeichnen laeuft ueber BitBlt/StretchBlt, also ohne GDI+ und ohne Alpha.
// ------------------------------------------------------------

struct IconEntry {
    std::string key;          // normalisiert: klein, nur a-z0-9
    std::string display;      // "Crystal Katana"  (Skin-Name, nur Fallback)
    std::string weapon;       // "Katana"          (Waffenname aus dem Repo)
    std::string file;
    HBITMAP     bmp = nullptr;
    int         w = 0, h = 0;
};

inline std::vector<IconEntry> g_icons;
inline std::vector<std::pair<std::string, std::string>> g_iconAlias;
inline std::string g_iconDir;
inline int  g_iconLoaded = 0;
inline bool g_iconTried = false;

// klein, nur Buchstaben/Ziffern — "AK-47" und "ak 47" landen beide auf "ak47"
inline std::string normKey(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z')      o += (char)(c + 32);
        else if (c >= 'a' && c <= 'z') o += (char)c;
        else if (c >= '0' && c <= '9') o += (char)c;
    }
    return o;
}

inline std::string exeFolder() {
    wchar_t p[MAX_PATH]{};
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    wchar_t* slash = wcsrchr(p, L'\\');
    if (slash) *slash = 0;
    char utf8[MAX_PATH * 3]{};
    WideCharToMultiByte(CP_UTF8, 0, p, -1, utf8, sizeof(utf8), nullptr, nullptr);
    return std::string(utf8);
}

inline bool readTextFile(const std::string& path, std::vector<std::string>& lines) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        lines.push_back(line);
    }
    return true;
}

inline void splitTabs(const std::string& s, std::vector<std::string>& out) {
    out.clear();
    size_t start = 0;
    while (true) {
        size_t t = s.find('\t', start);
        if (t == std::string::npos) { out.push_back(s.substr(start)); break; }
        out.push_back(s.substr(start, t - start));
        start = t + 1;
    }
}

// Einmal beim Start. Fehlt der Ordner, bleibt das Panel auf Textbetrieb.
inline void loadIcons() {
    if (g_iconTried) return;
    g_iconTried = true;
    g_iconDir = exeFolder() + "\\icons";

    std::vector<std::string> lines;
    if (!readTextFile(g_iconDir + "\\index.txt", lines)) {
        printf("[icons] %s\\index.txt fehlt — Panel laeuft ohne Bilder\n", g_iconDir.c_str());
        return;
    }

    std::vector<std::string> f;
    for (const std::string& ln : lines) {
        splitTabs(ln, f);
        if (f.size() < 3) continue;
        IconEntry e;
        e.key = normKey(f[0]);
        e.display = f[1];
        e.file = f[2];
        if (f.size() > 3) e.weapon = f[3];
        if (e.key.empty()) continue;
        std::string full = g_iconDir + "\\" + e.file;
        e.bmp = (HBITMAP)LoadImageA(nullptr, full.c_str(), IMAGE_BITMAP, 0, 0,
                                    LR_LOADFROMFILE | LR_CREATEDIBSECTION);
        if (!e.bmp) continue;
        BITMAP bm{};
        GetObject(e.bmp, sizeof(bm), &bm);
        e.w = bm.bmWidth;
        e.h = bm.bmHeight;
        g_icons.push_back(e);
    }

    lines.clear();
    if (readTextFile(g_iconDir + "\\alias.txt", lines)) {
        for (const std::string& ln : lines) {
            splitTabs(ln, f);
            if (f.size() < 2) continue;
            g_iconAlias.push_back({ normKey(f[0]), normKey(f[1]) });
        }
    }

    g_iconLoaded = (int)g_icons.size();
    printf("[icons] %d Waffenbilder geladen (%s)\n", g_iconLoaded, g_iconDir.c_str());
}

inline int iconIndexByKey(const std::string& key) {
    for (int i = 0; i < (int)g_icons.size(); ++i)
        if (g_icons[i].key == key) return i;
    return -1;
}

// Tool-Name aus dem Spiel -> Icon. Reihenfolge:
//   1. exakter Name  ("Assault Rifle" -> AssaultRifle)
//   2. Alias-Tabelle (Basis-/Kurznamen: "Exo" -> Exogun, "AK" -> Assault Rifle)
//   3. einzelne Woerter gegen die Alias-Tabelle ("Katana Prime" -> Katana)
//
// Bewusst KEIN Teilstring-Vergleich: "Accessory (MeshPartAccessory)" enthaelt
// "aces" und haette sonst jeder Figur eine Waffe angedichtet.
inline int iconFor(const std::string& toolName) {
    if (g_icons.empty()) return -1;
    std::string n = normKey(toolName);
    if (n.empty()) return -1;

    int exact = iconIndexByKey(n);
    if (exact >= 0) return exact;

    for (const auto& a : g_iconAlias)
        if (a.first == n) return iconIndexByKey(a.second);

    // Wortweise: "Katana (Prime)" / "Assault Rifle v2"
    size_t start = 0;
    while (start < n.size()) {
        while (start < n.size() && !isalnum((unsigned char)n[start])) ++start;
        size_t end = start;
        while (end < n.size() && isalnum((unsigned char)n[end])) ++end;
        if (end > start) {
            std::string word = n.substr(start, end - start);
            int byWord = iconIndexByKey(word);
            if (byWord >= 0) return byWord;
            for (const auto& a : g_iconAlias)
                if (a.first == word) return iconIndexByKey(a.second);
        }
        start = end + 1;
    }
    return -1;
}

// Nur fuer die Notfall-Suche am Charakter: Name muss EXAKT passen.
inline int iconIndexExact(const std::string& toolName) {
    if (g_icons.empty()) return -1;
    return iconIndexByKey(normKey(toolName));
}

// Zeichnet das Icon in einen size x size Kasten.
inline void drawIcon(int idx, int x, int y, int size) {
    if (idx < 0 || idx >= (int)g_icons.size()) return;
    HBITMAP bmp = g_icons[idx].bmp;
    if (!bmp || size < 4) return;

    HDC src = CreateCompatibleDC(g_memDC);
    HGDIOBJ old = SelectObject(src, bmp);
    // HALFTONE + Brush-Origin, sonst verschiebt sich das Bild beim Verkleinern.
    SetStretchBltMode(g_memDC, HALFTONE);
    SetBrushOrgEx(g_memDC, 0, 0, nullptr);
    StretchBlt(g_memDC, x, y, size, size, src, 0, 0, g_icons[idx].w, g_icons[idx].h, SRCCOPY);
    SelectObject(src, old);
    DeleteDC(src);
}
