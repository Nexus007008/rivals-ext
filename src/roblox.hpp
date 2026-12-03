#pragma once
#include "offsets.hpp"

namespace rb {
    inline size_t childCount(uintptr_t inst) {
        if (!inst || !off.InstanceChildren) return 0;
        uintptr_t b = mem::read<uintptr_t>(inst + off.InstanceChildren);
        uintptr_t e = mem::read<uintptr_t>(inst + off.InstanceChildren + 8);
        // Variante B: das Feld zeigt auf ein Vector-Objekt {begin,end,cap}.
        if (!mem::plausiblePtr(b) || e <= b) {
            if (!mem::plausiblePtr(b)) return 0;
            uintptr_t b2 = mem::read<uintptr_t>(b);
            uintptr_t e2 = mem::read<uintptr_t>(b + 8);
            if (!mem::plausiblePtr(b2) || e2 <= b2) return 0;
            b = b2; e = e2;
        }
        uintptr_t bytes = e - b;
        if (bytes < 8 || bytes > 0x800000) return 0;
        uintptr_t stride = off.InstanceChildrenStride ? off.InstanceChildrenStride : 8;
        return (size_t)(bytes / stride);
    }

    // FakeDataModel -> DataModel. Zeigt im laufenden Client auf ein leeres
    // UI-DataModel (Name "", 0 Kinder), deshalb nur ein Kandidat.
    inline uintptr_t viaFakeDataModel() {
        if (!mem::base || !off.FakeDataModel) return 0;
        uintptr_t dm = mem::read<uintptr_t>(mem::base + off.FakeDataModel);
        if (!mem::plausiblePtr(dm)) return 0;
        if (off.RealDataModel) {
            uintptr_t real = mem::read<uintptr_t>(dm + off.RealDataModel);
            if (mem::plausiblePtr(real)) dm = real;
        }
        return dm;
    }

    // VisualEngine -> Lighting -> Parent = DataModel. Stabil ueber Sitzungen,
    // weil alle drei Schritte reine Zeigerfelder sind.
    inline uintptr_t viaVisualEngine() {
        if (!mem::base || !off.VisualEnginePointer || !off.VisualEngineLighting
            || !off.InstanceParent) return 0;
        uintptr_t ve = mem::read<uintptr_t>(mem::base + off.VisualEnginePointer);
        if (!mem::plausiblePtr(ve)) return 0;
        uintptr_t lighting = mem::read<uintptr_t>(ve + off.VisualEngineLighting);
        if (!mem::plausiblePtr(lighting)) return 0;
        uintptr_t dm = mem::read<uintptr_t>(lighting + off.InstanceParent);
        if (!mem::plausiblePtr(dm)) return 0;
        return dm;
    }

    // Nimmt den Kandidaten mit den meisten Kindern — das ist das live
    // Game-DataModel, nicht die leere UI-Kopie.
    inline uintptr_t dataModel() {
        uintptr_t a = viaFakeDataModel();
        uintptr_t b = viaVisualEngine();
        size_t na = childCount(a), nb = childCount(b);
        if (na >= nb) return a ? a : b;
        return b;
    }

    // Name: Instance+InstanceName zeigt auf einen Container, der std::string
    // bei NameStringOffset haelt. Ein paar Builds legen den String direkt ab,
    // deshalb der Fallback auf den Container selbst.
    inline std::string name(uintptr_t inst) {
        if (!inst || !off.InstanceName) return {};
        uintptr_t field = inst + off.InstanceName;

        if (off.NameIsContainer) {
            uintptr_t c = mem::read<uintptr_t>(field);
            if (mem::plausiblePtr(c)) {
                for (uintptr_t delta : { (uintptr_t)off.NameStringOffset, (uintptr_t)0x8, (uintptr_t)0x10 }) {
                    std::string s = mem::readStdString(c + delta, 64);
                    if (!s.empty()) return s;
                }
            }
            std::string inlineStr = mem::readStdString(field, 64);
            if (!inlineStr.empty()) return inlineStr;
            return {};
        }
        return mem::readStdString(field, 64);
    }

    constexpr size_t MAX_CHILDREN = 65536;

    inline bool looksLikeInstance(uintptr_t p) {
        if (!mem::plausiblePtr(p)) return false;
        uintptr_t vt = mem::read<uintptr_t>(p);
        return mem::inModule(vt);
    }

    inline std::vector<uintptr_t> children(uintptr_t inst) {
        std::vector<uintptr_t> out;
        if (!inst || !off.InstanceChildren) return out;

        uintptr_t b = mem::read<uintptr_t>(inst + off.InstanceChildren);
        uintptr_t e = mem::read<uintptr_t>(inst + off.InstanceChildren + 8);

        // Variante B: Instance+off zeigt auf ein Vector-Objekt
        if (!mem::plausiblePtr(b) || e <= b) {
            if (!mem::plausiblePtr(b)) return out;
            uintptr_t b2 = mem::read<uintptr_t>(b);
            uintptr_t e2 = mem::read<uintptr_t>(b + 8);
            if (!mem::plausiblePtr(b2) || e2 <= b2) return out;
            b = b2; e = e2;
        }

        uintptr_t bytes = e - b;
        if (bytes < 8 || bytes > 0x800000) return out;

        const uintptr_t strides[2] = { off.InstanceChildrenStride ? off.InstanceChildrenStride : 8, 8 };
        for (int si = 0; si < 2; ++si) {
            uintptr_t stride = strides[si];
            if (stride != 8 && stride != 16) continue;
            size_t count = (size_t)(bytes / stride);
            if (!count) continue;
            if (count > MAX_CHILDREN) count = MAX_CHILDREN;

            std::vector<uint8_t> buf(count * stride);
            if (!mem::readBuf(b, buf.data(), buf.size())) continue;

            size_t good = 0, limit = count < 8 ? count : 8;
            for (size_t i = 0; i < limit; ++i) {
                uintptr_t el = *(uintptr_t*)(buf.data() + i * stride);
                if (looksLikeInstance(el)) ++good;
            }
            if (good + 1 < limit && limit > 1) continue;   // falscher stride

            out.reserve(count);
            for (size_t i = 0; i < count; ++i) {
                uintptr_t el = *(uintptr_t*)(buf.data() + i * stride);
                if (looksLikeInstance(el)) out.push_back(el);
            }
            return out;
        }
        return out;
    }

    inline std::string trimName(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return {};
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    inline uintptr_t findChild(uintptr_t inst, const char* want) {
        for (uintptr_t c : children(inst)) {
            std::string n = name(c);
            if (n == want || trimName(n) == want) return c;
        }
        return 0;
    }

    // Roblox-Name der Klasse, direkt aus dem ClassDescriptor.
    inline std::string className(uintptr_t inst) {
        if (!inst || !off.InstanceClassDescriptor || !off.InstanceClassName) return {};
        uintptr_t cd = mem::read<uintptr_t>(inst + off.InstanceClassDescriptor);
        if (!mem::plausiblePtr(cd)) return {};
        uintptr_t p = mem::read<uintptr_t>(cd + off.InstanceClassName);
        if (!mem::plausiblePtr(p)) return {};
        char buf[64]{};
        if (!mem::readBuf(p, buf, sizeof(buf) - 1)) return {};
        return std::string(buf);
    }
}

struct Cam {
    Vec3  pos{};
    float rot[9]{};
    float fov = 70.0f;
    bool  ok = false;
};

inline Cam readCamera(uintptr_t cam) {
    Cam c{};
    if (!cam || !off.CameraCFrame) return c;
    float cf[12]{};
    if (!mem::readBuf(cam + off.CameraCFrame, cf, sizeof(cf))) return c;
    if (off.CameraLayout == 1) {           // Rotation zuerst, Position danach
        for (int i = 0; i < 9; ++i) c.rot[i] = cf[i];
        c.pos = { cf[9], cf[10], cf[11] };
    } else {                                // Position zuerst, Rotation danach
        c.pos = { cf[0], cf[1], cf[2] };
        for (int i = 0; i < 9; ++i) c.rot[i] = cf[3 + i];
    }
    c.fov = off.CameraFOV ? mem::read<float>(cam + off.CameraFOV) : 70.0f;
    // Roblox speichert FieldOfView in Radiant: 1.2217 = 70 Grad.
    if (c.fov > 0.0f && c.fov < 3.2f) c.fov *= 57.2957795f;
    if (!(c.fov > 5.0f && c.fov < 179.0f)) c.fov = 70.0f;

    // Plausibilitaet: Position darf nicht im Nichts liegen, Rotation muss
    // orthonormal sein. Sonst ist der CFrame-Offset falsch.
    float len2 = c.pos.len2();
    if (!std::isfinite(len2) || len2 < 0.0001f || len2 > 1e14f) return c;
    for (int r = 0; r < 3; ++r) {
        float l = c.rot[r * 3] * c.rot[r * 3] + c.rot[r * 3 + 1] * c.rot[r * 3 + 1] + c.rot[r * 3 + 2] * c.rot[r * 3 + 2];
        if (fabsf(l - 1.0f) > 0.02f) return c;
    }
    c.ok = true;
    return c;
}

// Roblox CFrame: zeilenweise, Spalten sind right / up / back.
inline bool worldToScreen(const Vec3& w, const Cam& cam, float W, float H, Vec2& out) {
    if (!cam.ok || W <= 0 || H <= 0) return false;
    Vec3 rel = w - cam.pos;
    Vec3 right = { cam.rot[0], cam.rot[3], cam.rot[6] };
    Vec3 up    = { cam.rot[1], cam.rot[4], cam.rot[7] };
    Vec3 fwd   = { -cam.rot[2], -cam.rot[5], -cam.rot[8] };
    float x = rel.dot(right);
    float y = rel.dot(up);
    float z = rel.dot(fwd);
    if (z <= 0.05f) return false;
    float tanY = tanf(cam.fov * 3.14159265f / 360.0f);
    float tanX = tanY * (W / H);
    out.x = W * 0.5f + (x / z) * (W * 0.5f) / tanX;
    out.y = H * 0.5f - (y / z) * (H * 0.5f) / tanY;
    return true;
}

struct PlayerInfo {
    uintptr_t inst = 0, character = 0, head = 0, root = 0, humanoid = 0, team = 0;
    std::string name;
    Vec3 headPos{}, rootPos{};
    float health = 0;
    bool valid = false;
};

inline Vec3 partPosition(uintptr_t part) {
    if (!part || !off.BasePartPrimitive || !off.PrimitivePosition) return {};
    uintptr_t prim = mem::read<uintptr_t>(part + off.BasePartPrimitive);
    if (!mem::plausiblePtr(prim)) return {};
    return mem::read<Vec3>(prim + off.PrimitivePosition);
}

// Rivals haengt die Charaktere unter Workspace.CharacterRoot statt sie direkt
// an den Player zu binden. Wird von resolveServices gesetzt.
inline uintptr_t g_characterRoot = 0;

inline uintptr_t findModelByName(uintptr_t container, const std::string& want) {
    if (!container || want.empty()) return 0;
    for (uintptr_t c : rb::children(container))
        if (rb::name(c) == want) return c;
    return 0;
}

inline bool fillFromCharacter(PlayerInfo& pi, uintptr_t character) {
    if (!mem::plausiblePtr(character)) return false;
    pi.character = character;
    pi.humanoid = rb::findChild(character, "Humanoid");
    pi.head     = rb::findChild(character, "Head");
    pi.root     = off.HumanoidRootPart && pi.humanoid
        ? mem::read<uintptr_t>(pi.humanoid + off.HumanoidRootPart) : 0;
    if (!mem::plausiblePtr(pi.root)) pi.root = rb::findChild(character, "HumanoidRootPart");
    if (!pi.root) pi.root = rb::findChild(character, "Torso");

    pi.health = (pi.humanoid && off.HumanoidHealth)
        ? mem::read<float>(pi.humanoid + off.HumanoidHealth) : 0.0f;
    pi.headPos = partPosition(pi.head);
    pi.rootPos = partPosition(pi.root);
    pi.valid = pi.head && pi.humanoid && pi.health > 0.0f && pi.headPos.len2() > 0.01f;
    return pi.valid;
}

inline std::vector<PlayerInfo> getPlayers(uintptr_t players) {
    std::vector<PlayerInfo> out;
    if (!players) return out;
    for (uintptr_t p : rb::children(players)) {
        PlayerInfo pi{};
        pi.inst = p;
        pi.name = rb::name(p);
        if (pi.name.empty() && off.PlayerDisplayName) {
            pi.name = mem::readStdString(p + off.PlayerDisplayName, 64);
        }
        pi.team = off.PlayerTeam ? mem::read<uintptr_t>(p + off.PlayerTeam) : 0;

        uintptr_t ch = off.PlayerCharacter ? mem::read<uintptr_t>(p + off.PlayerCharacter) : 0;
        if (!mem::plausiblePtr(ch) && g_characterRoot)
            ch = findModelByName(g_characterRoot, pi.name);
        if (!fillFromCharacter(pi, ch)) {
            pi.character = mem::plausiblePtr(ch) ? ch : 0;
        }
        out.push_back(std::move(pi));
    }
    return out;
}

// Alle Charaktere aus Workspace.CharacterRoot. Rivals haengt dort jeden
// Spieler-Charakter ab, unabhaengig davon ob Player::Character gesetzt ist.
inline std::vector<PlayerInfo> getCharacters() {
    std::vector<PlayerInfo> out;
    if (!g_characterRoot) return out;
    for (uintptr_t ch : rb::children(g_characterRoot)) {
        PlayerInfo pi{};
        pi.inst = ch;
        pi.name = rb::name(ch);
        if (!fillFromCharacter(pi, ch)) continue;
        out.push_back(std::move(pi));
    }
    return out;
}

// LocalPlayer kommt direkt aus dem Players-Service; Fallback: Kopf am
// naechsten zur Kamera.
inline int findLocal(const std::vector<PlayerInfo>& players, uintptr_t localPlayer, const Cam& cam) {
    if (localPlayer) {
        for (int i = 0; i < (int)players.size(); ++i)
            if (players[i].inst == localPlayer) return i;
        uintptr_t lpChar = off.PlayerCharacter
            ? mem::read<uintptr_t>(localPlayer + off.PlayerCharacter) : 0;
        if (mem::plausiblePtr(lpChar)) {
            for (int i = 0; i < (int)players.size(); ++i)
                if (players[i].character == lpChar) return i;
        }
    }
    int best = -1; float bestD = 1e30f;
    for (int i = 0; i < (int)players.size(); ++i) {
        if (!players[i].valid) continue;
        float d = (players[i].headPos - cam.pos).len2();
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}
