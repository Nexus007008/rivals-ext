#pragma once
#include "roblox.hpp"

// ------------------------------------------------------------
//  Sichtlinie (LOS) gegen die echten Primitive.
//
//  Jede Wand/Plattform ist eine OBB: Primitive+0xB0 Rotation (9 floats),
//  +0xD4 Position, +0x1C4 Size. Der Test ist ein Slab-Test im lokalen
//  Raum der Box — kein Screen-Abgleich, keine Pixel.
//
//  Nur der Triggerbot nutzt das. ESP und Aim laufen ohne Wallcheck.
// ------------------------------------------------------------

struct WallPart {
    Vec3 pos{};
    Vec3 axis[3]{};   // right / up / back, orthonormal
    Vec3 half{};
    std::string cls;  // nur fuer die Diagnose
};

inline std::vector<WallPart> g_wallParts;
inline DWORD  g_wallStamp = 0;
inline size_t g_wallBudgetUsed = 0;

inline bool primitiveRead(uintptr_t part, WallPart& out) {
    if (!off.BasePartPrimitive || !off.PrimitiveRotation
        || !off.PrimitiveSize || !off.PrimitivePosition) return false;

    uintptr_t prim = mem::read<uintptr_t>(part + off.BasePartPrimitive);
    if (!mem::plausiblePtr(prim)) return false;

    const ptrdiff_t b = (ptrdiff_t)off.PrimitiveRotation;
    const ptrdiff_t need = ((ptrdiff_t)off.PrimitiveSize - b) + 12;
    if (need <= 0 || need > 0x300) return false;

    uint8_t buf[0x300]{};
    if (!mem::readBuf(prim + off.PrimitiveRotation, buf, (size_t)need)) return false;

    // CanQuery-Bit: Teile, die kein Raycast trifft, blocken auch nicht.
    if (off.PrimitiveFlags) {
        ptrdiff_t fo = (ptrdiff_t)off.PrimitiveFlags - b;
        if (fo >= 0 && fo < need && !(buf[fo] & 0x20)) return false;
    }

    auto f3 = [&](uintptr_t absOff) {
        const float* p = (const float*)(buf + ((ptrdiff_t)absOff - b));
        return Vec3{ p[0], p[1], p[2] };
    };

    const float* rot = (const float*)buf;
    out.axis[0] = { rot[0], rot[1], rot[2] };
    out.axis[1] = { rot[3], rot[4], rot[5] };
    out.axis[2] = { rot[6], rot[7], rot[8] };
    out.pos = f3(off.PrimitivePosition);

    Vec3 size = f3(off.PrimitiveSize);
    out.half = { fabsf(size.x) * 0.5f, fabsf(size.y) * 0.5f, fabsf(size.z) * 0.5f };

    for (int i = 0; i < 3; ++i) {
        float l = out.axis[i].len2();
        if (fabsf(l - 1.0f) > 0.05f) return false;
    }
    if (out.half.x < 0.05f || out.half.y < 0.05f || out.half.z < 0.05f) return false;
    if (out.half.x > 512.0f || out.half.y > 512.0f || out.half.z > 512.0f) return false;
    return true;
}

inline bool isWallClass(const std::string& c) {
    return c == "Part" || c == "MeshPart" || c == "WedgePart" ||
           c == "CornerWedgePart" || c == "UnionOperation" || c == "TrussPart" ||
           c == "SpawnLocation" || c == "Seat" || c == "VehicleSeat";
}

inline void collectWallParts(uintptr_t node, int depth, size_t& budget) {
    if (!budget) return;
    for (uintptr_t c : rb::children(node)) {
        if (!budget) return;
        std::string cn = rb::className(c);
        if (cn.empty()) continue;

        if (cn == "Model" || cn == "Folder" || cn == "Workspace") {
            if (depth == 0) {
                std::string n = rb::name(c);
                if (n == "ViewModels" || n == "Terrain") continue;
                if (rb::findChild(c, "Humanoid")) continue;   // Spieler-/NPC-Koerper
            }
            if (depth < 3) collectWallParts(c, depth + 1, budget);
            continue;
        }
        if (!isWallClass(cn)) continue;

        if (off.BasePartTransparency) {
            float tr = mem::read<float>(c + off.BasePartTransparency);
            if (tr > 0.75f) continue;                         // Glas / Effekte
        }

        WallPart wp{};
        if (!primitiveRead(c, wp)) continue;
        // Duenne Deko (Partikel, Gitter, Aufkleber) blockt keine Kugel.
        float mn = wp.half.x < wp.half.y ? wp.half.x : wp.half.y;
        if (wp.half.z < mn) mn = wp.half.z;
        if (mn < 0.25f) continue;
        wp.cls = cn;
        g_wallParts.push_back(wp);
        --budget;
    }
}

// Liste alle 1.5 s neu aufbauen — Map-Wechsel und Nachladen fallen damit raus.
inline void refreshWallParts(uintptr_t ws, bool force = false) {
    DWORD now = GetTickCount();
    if (!force && g_wallStamp && now - g_wallStamp < 1500) return;
    g_wallStamp = now;
    g_wallParts.clear();
    if (!ws) return;
    size_t budget = 4000;
    collectWallParts(ws, 0, budget);
    g_wallBudgetUsed = 4000 - budget;
}

inline bool segmentHitsBox(const Vec3& a, const Vec3& b, const WallPart& p) {
    Vec3 d = b - a;
    float tmin = 0.0f, tmax = 1.0f;
    for (int i = 0; i < 3; ++i) {
        float o = p.axis[i].dot(a - p.pos);
        float dd = p.axis[i].dot(d);
        float h = (&p.half.x)[i];
        if (fabsf(dd) < 1e-6f) {
            if (fabsf(o) > h) return false;
            continue;
        }
        float t1 = (-h - o) / dd;
        float t2 = (h - o) / dd;
        if (t1 > t2) { float s = t1; t1 = t2; t2 = s; }
        if (t1 > tmin) tmin = t1;
        if (t2 < tmax) tmax = t2;
        if (tmin > tmax) return false;
    }
    // Treffer nur, wenn der Eintritt VOR der Kamera liegt: steckt die Kamera
    // selbst in einer grossen Box (Arena-Huelle, Skybox), ist das keine Wand.
    return tmin > 0.02f && tmin < 1.0f;
}

// true = etwas blockiert die Sichtlinie Kamera -> Kopf.
// what/dist (optional) liefern das blockende Teil fuer die Diagnose.
inline bool wallBlocksInfo(const Vec3& from, const Vec3& to, std::string* what, float* dist) {
    if (g_wallParts.empty()) return false;
    Vec3 d = to - from;
    float len = sqrtf(d.len2());
    for (const WallPart& p : g_wallParts) {
        if (!segmentHitsBox(from, to, p)) continue;
        // Eintrittspunkt bestimmen und alles < 2 Studs vor der Kamera
        // ignorieren (eigene Waffe, Kamera-Clip, Deko direkt am Kopf).
        Vec3 p1 = from;
        float tmin = 0.0f, tmax = 1.0f;
        for (int i = 0; i < 3 && tmin <= tmax; ++i) {
            float o = p.axis[i].dot(from - p.pos);
            float dd = p.axis[i].dot(d);
            float h = (&p.half.x)[i];
            if (fabsf(dd) < 1e-6f) { if (fabsf(o) > h) { tmin = 2.0f; break; } continue; }
            float t1 = (-h - o) / dd, t2 = (h - o) / dd;
            if (t1 > t2) { float s = t1; t1 = t2; t2 = s; }
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
        }
        if (tmin > tmax) continue;
        float at = tmin * len;
        if (at < 2.0f || tmin <= 0.0f || tmin >= 1.0f) continue;
        if (what) *what = p.cls;
        if (dist) *dist = at;
        return true;
    }
    return false;
}

inline bool wallBlocks(const Vec3& from, const Vec3& to) {
    return wallBlocksInfo(from, to, nullptr, nullptr);
}
