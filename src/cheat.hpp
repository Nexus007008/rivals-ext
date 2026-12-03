#pragma once
#include "roblox.hpp"
#include "wallcheck.hpp"
#include "overlay.hpp"
#include "icons.hpp"

// ------------------------------------------------------------
//  External ESP + Aimbot (Rivals / Roblox 0.749)
//
//  Aim: Bildschirm-Delta -> Maus-Counts, fester Faktor, hart gedeckelt.
//  Die Rueckmeldung ist der Bildschirm selbst (jeder Frame neu gemessen),
//  deshalb braucht es weder Kalibrierung noch Winkelumrechnung.
//  Wallcheck sitzt ausschliesslich im Trigger.
// ------------------------------------------------------------

struct Config {
    bool  esp = true;
    bool  aim = true;
    bool  team = true;
    bool  names = true;
    bool  health = true;
    bool  trigger = true;        // Triggerbot, nur waehrend RMB
    float healthMax = 150.0f;    // Rivals: Standard-Health ist 150, nicht 100
    float fovPx = 600.0f;        // Zielradius in Bildschirm-Pixeln
    float aimPxPerCount = 10.0f; // wie viele Pixel Fehler = 1 Maus-Count
    float aimMaxCounts = 30.0f;  // Deckel pro Frame (kein Wegdrehen)
    float triggerDeg = 1.5f;     // Trigger erst wenn Fadenkreuz so nah am Kopf
    float triggerRange = 500.0f;
    int   triggerDelayMs = 110;
    bool  msgClick = false;      // F10: Klick per PostMessage statt SendInput
};
inline Config cfg;

inline bool down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
inline bool pressed(int vk) {
    static bool prev[256]{};
    bool now = down(vk);
    bool p = now && !prev[vk & 0xFF];
    prev[vk & 0xFF] = now;
    return p;
}

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// cached services / camera / ziel
inline uintptr_t g_ws = 0, g_pl = 0, g_cam = 0;
inline uintptr_t g_lpInst = 0, g_localChar = 0;
inline uintptr_t g_aimTarget = 0;
inline bool  g_triggerWant = false;
inline int   g_triggerShots = 0;
inline int   g_triggerWantFrames = 0;
inline int   g_clicks = 0;
inline float g_trigErr = -1.0f;   // Grad zum Kopf, -1 = kein Ziel
inline int   g_trigLos = 0;       // 0 unbekannt, 1 frei, -1 blockiert
inline bool  g_trigBlock = false; // Ziel haelt Katana-Parry/Block
inline char  g_blkCls[48] = "";   // welches Teil die Sicht blockt

// Gegner-Inventar (Waffen + Block-Zustand), alle 500 ms neu gelesen.
struct InvItem {
    std::string name;    // Name wie im Spiel ("Arch Katana")
    std::string label;   // Anzeigename (aus icons/index.txt) oder = name
    int         icon = -1;
    bool        equipped = false;
};
struct InvEntry {
    uintptr_t inst = 0;
    std::vector<InvItem> items;
    bool block = false;
};
inline std::vector<InvEntry> g_inv;
inline DWORD g_invStamp = 0;
inline int   g_toolCount = 0;

inline std::string lowerStr(const std::string& s) {
    std::string o = s;
    for (char& c : o) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return o;
}

// Sucht im Charakter/den Tools einen BoolValue, der Block/Parry anzeigt.
inline bool scanBlockState(uintptr_t node, int depth) {
    for (uintptr_t c : rb::children(node)) {
        std::string cn = rb::className(c);
        if (cn.empty()) continue;

        if (cn == "BoolValue") {
            std::string n = lowerStr(rb::name(c));
            if (n.find("block") != std::string::npos || n.find("parry") != std::string::npos ||
                n.find("guard") != std::string::npos || n.find("deflect") != std::string::npos ||
                n.find("shield") != std::string::npos || n.find("counter") != std::string::npos) {
                if (mem::read<uint8_t>(c + 160)) return true;   // BoolValue::Value
            }
        }
        if (depth < 2 && (cn == "Tool" || cn == "Model" || cn == "Folder" || cn == "HopperBin"))
            if (scanBlockState(c, depth + 1)) return true;
    }
    return false;
}

inline InvItem makeInvItem(const std::string& rawName, bool equipped) {
    InvItem it;
    it.name = rawName;
    it.equipped = equipped;
    it.icon = iconFor(rawName);
    if (it.icon >= 0) {
        // Im Panel steht die WAFFE (Katana, Assault Rifle), nicht der Skin.
        const IconEntry& i = g_icons[it.icon];
        it.label = i.weapon.empty() ? i.display : i.weapon;
    } else {
        it.label = rawName;
    }
    return it;
}

inline bool invHas(const std::vector<InvItem>& v, const std::string& n) {
    for (const InvItem& it : v)
        if (it.name == n) return true;
    return false;
}

// Zwei Skins derselben Waffe sind im Panel eine Zeile: "Arch Katana" + "Keytana"
// sind beide Katana.
inline void dedupeByLabel(std::vector<InvItem>& v) {
    std::vector<InvItem> out;
    for (const InvItem& it : v) {
        bool dup = false;
        for (const InvItem& o : out)
            if (o.label == it.label) { dup = true; break; }
        if (!dup) out.push_back(it);
    }
    v.swap(out);
}

// Sammelt Waffen unter einem Knoten. Roblox: ausgeruestete Tool ist Kind des
// Charakters, der Rest liegt im Player-Backpack.
inline void collectTools(uintptr_t node, std::vector<InvItem>& out, bool equipped, int depth) {
    for (uintptr_t c : rb::children(node)) {
        std::string cn = rb::className(c);
        if (cn.empty()) continue;
        std::string n = rb::name(c);

        if (cn == "Tool" || cn == "HopperBin") {
            if (!n.empty() && !invHas(out, n)) out.push_back(makeInvItem(n, equipped));
            continue;
        }
        if (depth > 0 && (cn == "Backpack" || cn == "Folder" || cn == "Model"))
            collectTools(c, out, cn == "Backpack" ? false : equipped, depth - 1);
    }
}

inline void refreshInventory(const std::vector<PlayerInfo>& players) {
    DWORD now = GetTickCount();
    if (g_invStamp && now - g_invStamp < 500) return;
    g_invStamp = now;
    g_inv.clear();
    g_toolCount = 0;

    for (const PlayerInfo& p : players) {
        if (!p.valid || !p.character) continue;

        InvEntry e;
        e.inst = p.inst;

        collectTools(p.character, e.items, true, 1);

        uintptr_t bp = rb::findChild(p.inst, "Backpack");
        if (mem::plausiblePtr(bp)) collectTools(bp, e.items, false, 1);

        // Manche Spiele haengen die Waffe weder als Tool an den Charakter noch
        // ins Backpack. Dann nur, was EXAKT wie eine Waffe heisst ("Katana",
        // "Assault Rifle") — kein Teilstring-Raten, sonst bekommt im Hub jede
        // Figur eine Waffe angedichtet.
        if (e.items.empty()) {
            std::vector<uintptr_t> level = rb::children(p.character);
            for (int d = 0; d < 2 && !level.empty(); ++d) {
                std::vector<uintptr_t> next;
                for (uintptr_t c : level) {
                    std::string n = rb::name(c);
                    if (!n.empty() && !invHas(e.items, n) && iconIndexExact(n) >= 0)
                        e.items.push_back(makeInvItem(n, false));
                    for (uintptr_t k : rb::children(c)) next.push_back(k);
                }
                level.swap(next);
            }
        }

        e.block = scanBlockState(p.character, 0);
        dedupeByLabel(e.items);
        g_toolCount += (int)e.items.size();
        g_inv.push_back(e);
    }
}

inline bool targetBlocking(uintptr_t inst) {
    for (const InvEntry& e : g_inv)
        if (e.inst == inst) return e.block;
    return false;
}

// Diagnose: bewegt sich die Kamera ueberhaupt auf unsere Injects?
inline bool  g_mvPending = false;
inline DWORD g_mvAt = 0;
inline float g_mvFrom = 0.0f;
inline float g_mvDeg = 0.0f;
inline int   g_mvCounts = 0;

inline void resolveServices(uintptr_t dm) {
    if (!dm) { g_ws = g_pl = g_cam = 0; return; }
    if (g_ws && !mem::plausiblePtr(g_ws)) g_ws = 0;
    if (g_pl && !mem::plausiblePtr(g_pl)) g_pl = 0;

    // Workspace sitzt als Feld im DataModel (0x168 bei 749) — kein Scan noetig.
    if (!g_ws && off.DataModelWorkspace) {
        uintptr_t ws = mem::read<uintptr_t>(dm + off.DataModelWorkspace);
        if (mem::plausiblePtr(ws)) g_ws = ws;
    }
    if (!g_ws) g_ws = rb::findChild(dm, "Workspace");
    if (!g_pl) g_pl = rb::findChild(dm, "Players");
    if (g_ws && !g_characterRoot) {
        uintptr_t cr = rb::findChild(g_ws, "CharacterRoot");
        if (mem::plausiblePtr(cr)) g_characterRoot = cr;
    }
}

inline uintptr_t localPlayer(uintptr_t players) {
    if (!players || !off.PlayersLocalPlayer) return 0;
    uintptr_t lp = mem::read<uintptr_t>(players + off.PlayersLocalPlayer);
    return mem::plausiblePtr(lp) ? lp : 0;
}

// Alles vergessen, was an ein altes DataModel gebunden war. Wird bei jedem
// Join / Map-Wechsel gerufen, sonst zeigen ESP und Aim ins Nichts.
inline void resetLink() {
    g_ws = g_pl = g_cam = 0;
    g_characterRoot = 0;
    g_lpInst = g_localChar = 0;
    g_aimTarget = 0;
    g_triggerWant = false;
    g_trigErr = -1.0f;
    g_trigLos = 0;
    g_wallParts.clear();
    g_wallStamp = 0;
}

inline uintptr_t cameraPtr() {
    if (g_cam && rb::name(g_cam) == "Camera") return g_cam;
    g_cam = 0;
    if (!g_ws) return 0;
    g_cam = off.WorkspaceCamera ? mem::read<uintptr_t>(g_ws + off.WorkspaceCamera)
                                : rb::findChild(g_ws, "Camera");
    return g_cam;
}

inline float wrapDeg(float d) {
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}

// Roblox-Kamera: fwd = (-rot[2], -rot[5], -rot[8]). Nur noch fuer den
// Trigger-Winkel und die Diagnose gebraucht.
inline float camYaw(const Cam& c) { return atan2f(c.rot[2], c.rot[8]); }
inline float camPitch(const Cam& c) {
    float s = -c.rot[5];
    if (s < -1.0f) s = -1.0f;
    if (s > 1.0f)  s = 1.0f;
    return asinf(s);
}

inline void angleTo(const Cam& cam, const Vec3& w, float& yawDeg, float& pitchDeg, float& dist) {
    Vec3 d = w - cam.pos;
    dist = sqrtf(d.len2());
    yawDeg   = atan2f(-d.x, -d.z) * 57.2957795f;
    pitchDeg = (dist > 1e-4f ? asinf(d.y / dist) : 0.0f) * 57.2957795f;
}

inline void sendMouseMove(int dx, int dy) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof(in));
}

inline void sendMouseFlag(DWORD flag) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = flag;
    SendInput(1, &in, sizeof(in));
}

// Klick ueber Fenster-Nachricht: manche Clients ignorieren injizierte
// Hardware-Events, verarbeiten aber WM_LBUTTON*.
inline void sendClickMsg(bool press) {
    if (!g_gameHwnd) return;
    RECT cr{};
    GetClientRect(g_gameHwnd, &cr);
    LPARAM lp = MAKELPARAM((cr.right - cr.left) / 2, (cr.bottom - cr.top) / 2);
    PostMessageW(g_gameHwnd, press ? WM_LBUTTONDOWN : WM_LBUTTONUP,
        press ? MK_LBUTTON : 0, lp);
}

inline void sendClick(bool press) {
    if (cfg.msgClick) sendClickMsg(press);
    else sendMouseFlag(press ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP);
    if (press) ++g_clicks;
}

// Ein Klick pro Freigabe: down -> 22 ms halten -> up. Kein Sleep im Frame.
inline void triggerStep(bool want) {
    static bool  held = false;
    static DWORD downAt = 0, lastShot = 0;
    DWORD now = GetTickCount();

    if (held) {
        if (!want || now - downAt >= 22) {
            sendClick(false);
            held = false;
            lastShot = now;
        }
        return;
    }
    if (!want) return;
    if (now - lastShot < (DWORD)cfg.triggerDelayMs) return;

    sendClick(true);
    held = true;
    downAt = now;
    ++g_triggerShots;
}

inline void doAimbot(std::vector<PlayerInfo>& players, const Cam& cam,
                     const Viewport& vp, int localIdx, uintptr_t localTeam) {
    g_triggerWant = false;
    g_trigErr = -1.0f;
    g_trigLos = 0;

    if (!down(VK_RBUTTON)) { g_aimTarget = 0; return; }
    if (!cam.ok) return;

    // Antwort der letzten Sendung messen (nur Diagnose).
    if (g_mvPending) {
        DWORD dt = GetTickCount() - g_mvAt;
        if (dt >= 30) {
            g_mvDeg = wrapDeg(camYaw(cam) - g_mvFrom);
            g_mvPending = false;
        }
    }

    // 1) Zielwahl: immer der NAECHSTE Spieler (3D-Distanz). Der FOV-Radius
    //    in Pixeln entscheidet nur, wer ueberhaupt in Frage kommt.
    PlayerInfo* t = nullptr;
    PlayerInfo* cur = nullptr;
    PlayerInfo* nearest = nullptr;
    float curDist = 1e30f, nearestDist = 1e30f;

    for (int i = 0; i < (int)players.size(); ++i) {
        PlayerInfo& p = players[i];
        if (i == localIdx || !p.valid) continue;
        if (p.inst == g_lpInst) continue;
        if (g_localChar && p.character == g_localChar) continue;
        if (cfg.team && localTeam && p.team == localTeam) continue;

        float dist = sqrtf((p.headPos - cam.pos).len2());
        if (dist < 0.5f || dist > 1500.0f) continue;

        Vec2 s{};
        if (!worldToScreen(p.headPos, cam, (float)vp.w, (float)vp.h, s)) continue;
        float dx = s.x - vp.w * 0.5f, dy = s.y - vp.h * 0.5f;
        if (dx * dx + dy * dy > cfg.fovPx * cfg.fovPx) continue;

        if (g_aimTarget && p.inst == g_aimTarget) { cur = &p; curDist = dist; }
        if (dist < nearestDist) { nearestDist = dist; nearest = &p; }
    }

    // Hysterese: laufendes Ziel bleibt, bis ein anderer 10 % naeher ist.
    if (cur && (!nearest || nearestDist > curDist * 0.9f)) t = cur;
    else t = nearest;

    if (!t) { g_aimTarget = 0; return; }
    g_aimTarget = t->inst;

    float ty, tp, dist;
    angleTo(cam, t->headPos, ty, tp, dist);
    g_trigErr = sqrtf(wrapDeg(ty - camYaw(cam)) * wrapDeg(ty - camYaw(cam)) +
                      (tp - camPitch(cam)) * (tp - camPitch(cam)));

    // 2) Triggerbot: nur hier, nur mit freier Sichtlinie — und nicht, wenn
    //    der Gegner mit der Katana den Konter offen hat.
    g_trigBlock = targetBlocking(t->inst);
    if (cfg.trigger && !g_trigBlock && g_trigErr <= cfg.triggerDeg && dist <= cfg.triggerRange) {
        refreshWallParts(g_ws);
        std::string cls;
        float bd = 0.0f;
        bool blocked = wallBlocksInfo(cam.pos, t->headPos, &cls, &bd);
        g_trigLos = blocked ? -1 : 1;
        if (blocked) snprintf(g_blkCls, sizeof(g_blkCls), "%s@%.0fm", cls.c_str(), bd);
        else g_blkCls[0] = '\0';
        g_triggerWant = !blocked;
        if (g_triggerWant) ++g_triggerWantFrames;
    }

    // 3) Aim: Bildschirm-Delta -> Maus-Counts, gedeckelt. Nur auf den Kopf.
    if (!cfg.aim) return;

    Vec2 s{};
    if (!worldToScreen(t->headPos, cam, (float)vp.w, (float)vp.h, s)) return;
    float ex = s.x - vp.w * 0.5f;
    float ey = s.y - vp.h * 0.5f;
    if (fabsf(ex) < 2.0f && fabsf(ey) < 2.0f) return;   // totzone

    static float accX = 0.0f, accY = 0.0f;
    float wantX = clampf(ex * 0.9f / cfg.aimPxPerCount, -cfg.aimMaxCounts, cfg.aimMaxCounts);
    float wantY = clampf(ey * 0.9f / cfg.aimPxPerCount, -cfg.aimMaxCounts, cfg.aimMaxCounts);

    accX += wantX;
    accY += wantY;
    int mx = (int)accX;
    int my = (int)accY;
    accX -= (float)mx;
    accY -= (float)my;
    if (mx == 0 && my == 0) return;

    sendMouseMove(mx, my);

    g_mvPending = true;
    g_mvAt = GetTickCount();
    g_mvFrom = camYaw(cam);
    g_mvCounts = mx;
}

inline void drawESP(std::vector<PlayerInfo>& players, const Cam& cam,
                    const Viewport& vp, int localIdx, uintptr_t localTeam) {
    for (int i = 0; i < (int)players.size(); ++i) {
        PlayerInfo& p = players[i];
        if (i == localIdx || !p.valid) continue;
        if (p.inst == g_lpInst) continue;
        if (g_localChar && p.character == g_localChar) continue;
        if (cfg.team && localTeam && p.team == localTeam) continue;

        Vec2 hs{}, bs{};
        Vec3 top{ p.headPos.x, p.headPos.y + 0.45f, p.headPos.z };
        if (!worldToScreen(top, cam, (float)vp.w, (float)vp.h, hs)) continue;
        Vec3 bottom{ p.headPos.x, p.rootPos.y - 2.75f, p.headPos.z };
        if (!worldToScreen(bottom, cam, (float)vp.w, (float)vp.h, bs)) continue;

        float h = bs.y - hs.y;
        if (h < 4.0f || h > vp.h * 1.2f) continue;
        float w = h * 0.52f;
        int x = (int)(vp.x + hs.x - w * 0.5f);
        int y = (int)(vp.y + hs.y);
        int iw = (int)w, ih = (int)h;

        COLORREF col = (p.team && localTeam && p.team != localTeam)
            ? RGB(255, 80, 80) : RGB(0, 255, 140);
        int ui = g_uiScale;
        drawRectHollow(x, y, iw, ih, col, (ih > 120 ? 3 : 2) * ui);

        drawRectFilled((int)(vp.x + hs.x) - 2 * ui, (int)(vp.y + hs.y) - 2 * ui,
                       4 * ui, 4 * ui, col);

        if (cfg.health) {
            float frac = p.health / (cfg.healthMax > 1.0f ? cfg.healthMax : 100.0f);
            if (frac < 0) frac = 0;
            if (frac > 1) frac = 1;
            int bh = (int)(ih * frac);
            int hx = x - 7 * ui;
            drawRectFilled(hx, y, 3 * ui, ih, RGB(40, 40, 40));
            drawRectFilled(hx, y + (ih - bh), 3 * ui, bh, RGB(80, 220, 80));
        }
        if (cfg.names) {
            int tw = (int)(p.name.size() * 11.0f * ui);
            drawText(x + iw / 2 - tw / 2, y - 26 * ui, col, p.name.c_str(), g_fontSmall);
        }
        char dist[32];
        snprintf(dist, sizeof(dist), "%d m", (int)sqrtf((p.headPos - cam.pos).len2()));
        drawText(x + iw / 2 - (int)(strlen(dist) * 5.5f * ui), y + ih + 3 * ui,
            RGB(200, 200, 200), dist, g_fontSmall);
    }
}

inline int g_espCount = 0;
inline bool forceCal = false;

// Inventar-Panel oben rechts: naechste Gegner, deren Waffen als Bild + Name,
// Block-Zustand (Katana-Konter) rot.
inline void drawPanel(const std::vector<PlayerInfo>& players, const Cam& cam) {
    int ui = g_uiScale;
    if (ui < 1) ui = 1;

    std::vector<std::pair<float, size_t>> idx;
    idx.reserve(players.size());
    for (size_t i = 0; i < players.size(); ++i) {
        if (!players[i].valid) continue;
        idx.push_back({ (players[i].headPos - cam.pos).len2(), i });
    }
    std::sort(idx.begin(), idx.end());
    if (idx.empty()) return;
    if (idx.size() > 8) idx.resize(8);      // Panel bleibt mittelgross

    const int pad    = 10 * ui;
    const int iconPx = 34 * ui;
    const int itemH  = 38 * ui;
    const int headH  = 22 * ui;
    const int blockH = 6 * ui;
    const int perRow = 2;
    const int maxItems = 4;                 // mehr passt nicht in die Breite
    const int w = 430 * ui;
    const int colW = (w - 2 * pad) / perRow;

    // Hoehe aus dem tatsaechlichen Inhalt
    int h = headH + blockH;
    for (auto& e : idx) {
        const InvEntry* iv = nullptr;
        for (const InvEntry& c : g_inv)
            if (c.inst == players[e.second].inst) { iv = &c; break; }
        int n = iv ? (int)iv->items.size() : 0;
        if (n > maxItems) n = maxItems;
        int rows = n > 0 ? (n + perRow - 1) / perRow : 1;
        h += headH + rows * itemH + 4 * ui;
    }
    h += blockH;

    int x = g_ow - w - 20 * ui;
    int y = 110 * ui;
    if (y + h > g_oh - 20 * ui) y = (std::max)(20 * ui, g_oh - h - 20 * ui);

    drawRectFilled(x, y, w, h, RGB(10, 10, 10));
    drawRectHollow(x, y, w, h, RGB(0, 200, 120), ui);

    char buf[160];
    snprintf(buf, sizeof(buf), "GEGNER / INVENTAR%s",
        g_icons.empty() ? "  (keine Bilder)" : "");
    drawText(x + pad, y + 3 * ui, RGB(0, 255, 140), buf, g_fontSmall);

    int cy = y + headH + blockH;
    for (auto& e : idx) {
        const PlayerInfo& p = players[e.second];
        const InvEntry* iv = nullptr;
        for (const InvEntry& c : g_inv)
            if (c.inst == p.inst) { iv = &c; break; }

        bool block = iv && iv->block;
        float dist = sqrtf((p.headPos - cam.pos).len2());

        COLORREF col = block ? RGB(255, 80, 80) : RGB(205, 205, 205);
        if (p.inst == g_aimTarget) col = RGB(0, 255, 140);

        snprintf(buf, sizeof(buf), "%.16s", p.name.c_str());
        drawText(x + pad, cy, col, buf, g_fontSmall);

        snprintf(buf, sizeof(buf), "%d m", (int)dist);
        drawText(x + w - pad - (int)(strlen(buf) * 11.0f * ui), cy,
            RGB(150, 150, 150), buf, g_fontSmall);

        if (block) {
            const char* badge = "BLOCK";
            int bw = (int)(strlen(badge) * 11.0f * ui);
            drawText(x + w - pad - bw - 48 * ui, cy, RGB(255, 60, 60), badge, g_fontSmall);
        }
        cy += headH;

        int n = iv ? (int)iv->items.size() : 0;
        if (n == 0) {
            drawText(x + pad, cy + 4 * ui, RGB(120, 120, 120), "-  (keine Waffe gelesen)", g_fontSmall);
            cy += itemH + 4 * ui;
            continue;
        }

        for (int i = 0; i < n && i < maxItems; ++i) {
            const InvItem& it = iv->items[i];
            int col2 = i % perRow, row2 = i / perRow;
            int ix = x + pad + col2 * colW;
            int iy = cy + row2 * itemH;

            if (it.icon >= 0) {
                drawIcon(it.icon, ix, iy, iconPx);
            } else {
                drawRectHollow(ix + 2 * ui, iy + 2 * ui, iconPx - 4 * ui, iconPx - 4 * ui,
                    RGB(70, 70, 70), 1);
                drawText(ix + iconPx / 2 - 4 * ui, iy + 6 * ui, RGB(110, 110, 110), "?", g_fontSmall);
            }

            RECT tr{ ix + iconPx + 5 * ui, iy, ix + colW - 4 * ui, iy + iconPx };
            SelectObject(g_memDC, g_fontSmall);
            SetBkMode(g_memDC, TRANSPARENT);
            SetTextColor(g_memDC, it.icon >= 0 ? RGB(225, 225, 225) : RGB(150, 150, 150));
            DrawTextA(g_memDC, it.label.c_str(), -1, &tr,
                DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        }

        if (n > maxItems) {
            snprintf(buf, sizeof(buf), "+%d", n - maxItems);
            drawText(x + w - pad - 24 * ui, cy + (itemH - 20 * ui) / 2,
                RGB(0, 255, 140), buf, g_fontSmall);
        }
        cy += ((n > maxItems ? maxItems : n) + perRow - 1) / perRow * itemH + 4 * ui;
    }
}

inline void drawStatus(bool attached, bool camOk) {
    int s = g_uiScale;
    int y = 12 * s;
    drawText(14 * s, y, RGB(0, 255, 140), "rivals-ext", g_font); y += 32 * s;
    char buf[192];
    snprintf(buf, sizeof(buf), "[%s]  F1 ESP  F2 Aim  F3 Team  F4 Trigger  F5/F6 FOV  F8 PX  F10 Klick  DEL quit",
        attached ? "READY" : "NO OFFSETS");
    drawText(14 * s, y, RGB(180, 180, 180), buf, g_fontSmall); y += 24 * s;
    snprintf(buf, sizeof(buf), "ESP:%s  AIM:%s  TEAM:%s  TRIG:%s  CAM:%s  TARGETS:%d  TOOLS:%d",
        cfg.esp ? "on" : "off", cfg.aim ? "on" : "off",
        cfg.team ? "on" : "off", cfg.trigger ? "on" : "off",
        camOk ? "ok" : "none", g_espCount, g_toolCount);
    drawText(14 * s, y, RGB(220, 220, 220), buf, g_fontSmall); y += 24 * s;
    snprintf(buf, sizeof(buf), "FOV:%.0fpx  PX/CNT:%.0f  MAX:%.0f  SHOTS:%d  CLK:%d  %s",
        cfg.fovPx, cfg.aimPxPerCount, cfg.aimMaxCounts, g_triggerShots, g_clicks,
        cfg.msgClick ? "MSG" : "SEND");
    drawText(14 * s, y, RGB(160, 160, 160), buf, g_fontSmall); y += 24 * s;
    snprintf(buf, sizeof(buf), "TG:%.1fdeg  LOS:%s %s  AIM:%s  WANT:%d%s",
        g_trigErr, g_trigLos > 0 ? "frei" : (g_trigLos < 0 ? "BLOCK" : "-"),
        g_blkCls, g_aimTarget ? "ziel" : "-", g_triggerWantFrames,
        g_trigBlock ? "  ENEMY:BLOCK" : "");
    drawText(14 * s, y, RGB(140, 140, 140), buf, g_fontSmall); y += 24 * s;
    snprintf(buf, sizeof(buf), "MOV:%+.2fdeg (cnt %d)  FG:%s",
        g_mvDeg, g_mvCounts,
        (g_gameHwnd && GetForegroundWindow() == g_gameHwnd) ? "ja" : "NEIN");
    drawText(14 * s, y, RGB(140, 140, 140), buf, g_fontSmall);
}

inline bool g_run = true;

inline void tick() {
    if (pressed(VK_DELETE)) { g_run = false; return; }
    if (pressed(VK_F1)) cfg.esp = !cfg.esp;
    if (pressed(VK_F2)) cfg.aim = !cfg.aim;
    if (pressed(VK_F3)) cfg.team = !cfg.team;
    if (pressed(VK_F4)) cfg.trigger = !cfg.trigger;
    if (pressed(VK_F5)) cfg.fovPx += 100.0f;
    if (pressed(VK_F6)) { cfg.fovPx -= 100.0f; if (cfg.fovPx < 100.0f) cfg.fovPx = 100.0f; }
    if (pressed(VK_F8)) { cfg.aimPxPerCount -= 2.0f; if (cfg.aimPxPerCount < 2.0f) cfg.aimPxPerCount = 30.0f; }
    if (pressed(VK_F10)) cfg.msgClick = !cfg.msgClick;
    if (pressed(VK_F11)) cfg.names = !cfg.names;

    updateOverlayBounds();
    Viewport vp = getViewport();
    clearFrame();
    drawRectHollow(0, 0, g_ow - 1, g_oh - 1, RGB(70, 30, 100), 2);

    uintptr_t dm = rb::dataModel();
    static uintptr_t lastDm = 0;
    if (dm != lastDm) {
        // Join / Map-Wechsel: Services, Kamera, Charaktere und Waende neu holen.
        resetLink();
        lastDm = dm;
    }
    resolveServices(dm);
    if (g_ws) refreshWallParts(g_ws);

    Cam cam{};
    std::vector<PlayerInfo> players;
    int localIdx = -1;
    uintptr_t localTeam = 0;

    uintptr_t camPtr = cameraPtr();
    if (dm && g_ws && g_pl && camPtr) {
        cam = readCamera(camPtr);
        players = getCharacters();
        if (players.empty()) players = getPlayers(g_pl);

        g_lpInst = localPlayer(g_pl);
        g_localChar = (g_lpInst && off.PlayerCharacter)
            ? mem::read<uintptr_t>(g_lpInst + off.PlayerCharacter) : 0;
        if (!mem::plausiblePtr(g_localChar)) g_localChar = 0;

        localIdx = findLocal(players, g_lpInst, cam);
        if (localIdx >= 0 && g_lpInst && players[localIdx].inst != g_lpInst) localIdx = -1;
        if (localIdx >= 0) {
            uintptr_t t = players[localIdx].team;
            if (rb::looksLikeInstance(t)) localTeam = t;
        }
    }

    g_espCount = 0;
    for (int i = 0; i < (int)players.size(); ++i)
        if (i != localIdx && players[i].valid) ++g_espCount;

    refreshInventory(players);

    // Nachsorge: wenn die Kette tot ist (Server-Hop ohne DataModel-Wechsel),
    // alle 2 s neu verknuepfen.
    static DWORD lastRecheck = 0;
    DWORD nowT = GetTickCount();
    if (nowT - lastRecheck > 2000) {
        lastRecheck = nowT;
        if (dm && (players.empty() || !g_ws || !mem::plausiblePtr(g_ws)))
            resetLink();
    }

    bool rmb = down(VK_RBUTTON);
    if (rmb && cam.ok) doAimbot(players, cam, vp, localIdx, localTeam);
    else { g_triggerWant = false; g_trigErr = -1.0f; g_trigLos = 0; g_triggerWantFrames = 0; g_trigBlock = false; g_blkCls[0] = 0; }

    triggerStep(g_triggerWant);
    if (cfg.esp) drawESP(players, cam, vp, localIdx, localTeam);
    drawPanel(players, cam);

    drawStatus(dm != 0 && off.loaded, cam.ok);

    {
        char sz[64];
        snprintf(sz, sizeof(sz), "overlay %dx%d  ui%d  vp %dx%d  img %d",
            g_ow, g_oh, g_uiScale, vp.w, vp.h, g_iconLoaded);
        int tw = (int)(strlen(sz) * 9.0f * g_uiScale);
        drawText(g_ow - tw - 16 * g_uiScale, g_oh - 26 * g_uiScale,
            RGB(90, 90, 90), sz, g_fontSmall);
    }
    present();
}
