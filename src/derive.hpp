#pragma once
#include "roblox.hpp"

// ---------------------------------------------------------------------------
//  Offset self-derivation
//
//  Roblox rewrites its internals every update, so instead of shipping dead
//  numbers this walks the live client and recovers the layout from the data:
//
//   1. scan writable module sections for a static pointer to an object whose
//      std::string Name is "Game" and whose children contain "Workspace"
//   2. recover Instance::Name and Instance::Children (8/16 byte stride)
//   3. find every player's Character by matching the model name to the player
//   4. recover BasePart->Primitive and Primitive->Position by requiring
//      Head and HumanoidRootPart to sit 0.5..8 studs apart, head above root
//   5. recover Humanoid::Health (adjacent equal floats, spawn = 100)
//   6. recover Player::Team through the Teams service
//   7. recover Camera::CFrame by validating a 3x3 orthonormal rotation, then
//      pick the candidate closest to a player head and find FieldOfView
//
//  Everything it finds is written back into offsets.ini.
// ---------------------------------------------------------------------------

namespace derive {

inline bool findStdStringIn(const uint8_t* buf, size_t n, const char* want, uintptr_t& outOff) {
    const size_t len = strlen(want);
    for (size_t o = 0; o + 0x20 <= n; o += 8) {
        uint64_t sz  = *(const uint64_t*)(buf + o + 0x10);
        if (sz != len) continue;
        uint64_t cap = *(const uint64_t*)(buf + o + 0x18);
        if (cap < 15 || cap > 0x10000) continue;
        if (cap > 15) {
            uintptr_t data = *(const uintptr_t*)(buf + o);
            if (!mem::plausiblePtr(data)) continue;
            char tmp[64]{};
            if (len >= sizeof(tmp)) continue;
            if (!mem::readBuf(data, tmp, len)) continue;
            if (memcmp(tmp, want, len) == 0) { outOff = o; return true; }
        } else {
            if (memcmp(buf + o, want, len) == 0 && buf[o + len] == 0) { outOff = o; return true; }
        }
    }
    return false;
}

inline bool deriveChildrenRaw(uintptr_t obj, uintptr_t nameOff,
                              uintptr_t& outOff, uintptr_t& outStride, bool needWorkspace) {
    for (uintptr_t o = 0; o <= 0x600; o += 8) {
        uintptr_t begin = mem::read<uintptr_t>(obj + o);
        uintptr_t end   = mem::read<uintptr_t>(obj + o + 8);
        if (!mem::plausiblePtr(begin) || end <= begin) continue;
        uintptr_t bytes = end - begin;
        if (bytes < 8 || bytes > 0x200000) continue;

        const uintptr_t strides[2] = { 8, 16 };
        for (int si = 0; si < 2; ++si) {
            uintptr_t stride = strides[si];
            uintptr_t count = bytes / stride;
            if (count < 1 || count > 8192) continue;

            int valid = 0;
            bool ws = false;
            uintptr_t lim = count < 64 ? count : 64;
            for (uintptr_t i = 0; i < lim; ++i) {
                uintptr_t e = mem::read<uintptr_t>(begin + i * stride);
                if (!mem::plausiblePtr(e)) continue;
                std::string nm = mem::readStdString(e + nameOff);
                if (nm.empty() || nm.size() > 64) continue;
                bool printable = true;
                for (unsigned char c : nm) if (c < 0x20 || c > 0x7e) { printable = false; break; }
                if (!printable) continue;
                ++valid;
                if (nm == "Workspace") ws = true;
            }
            if (valid >= 2 && (!needWorkspace || ws)) {
                outOff = o; outStride = stride;
                return true;
            }
        }
    }
    return false;
}

inline void commitDm(uintptr_t fakeRva, uintptr_t realOff, uintptr_t nameOff,
                     uintptr_t childrenOff, uintptr_t stride) {
    off.FakeDataModel = fakeRva;
    off.RealDataModel = realOff;
    off.InstanceName = nameOff;
    off.InstanceChildren = childrenOff;
    off.InstanceChildrenStride = stride;
}

// Collect std::string member offsets inside an object (first 0x400 bytes).
inline bool stringOffsetsOf(uintptr_t obj, uintptr_t* offs, int maxOffs, int& n) {
    uint8_t buf[0x400];
    if (!mem::readBuf(obj, buf, sizeof(buf))) return false;
    n = 0;
    for (size_t o = 0; o + 0x20 <= sizeof(buf) && n < maxOffs; o += 8) {
        uint64_t sz  = *(uint64_t*)(buf + o + 0x10);
        uint64_t cap = *(uint64_t*)(buf + o + 0x18);
        if (sz == 0 || sz > 48 || cap < 15) continue;
        std::string s = mem::readStdString(obj + o, 48);
        if (s.empty()) continue;
        bool pr = true;
        for (unsigned char c : s) if (c < 0x20 || c > 0x7e) { pr = false; break; }
        if (!pr) continue;
        offs[n++] = o;
    }
    return n > 0;
}

// Find the DataModel structurally: an object holding a vector of Instances
// that contains both "Workspace" and "Players". Works regardless of where
// Instance::Name sits, because the offset is read from the children.
inline size_t g_vecs = 0, g_ws = 0;

inline bool tryDataModelByChildren(uintptr_t obj, uintptr_t fakeRva, uintptr_t realOff) {
    for (uintptr_t vo = 0; vo <= 0x600; vo += 8) {
        uintptr_t v0 = mem::read<uintptr_t>(obj + vo);
        uintptr_t v1 = mem::read<uintptr_t>(obj + vo + 8);
        if (!mem::plausiblePtr(v0)) continue;

        // layout A: vector inline (begin/end at obj+vo)
        // layout B: pointer to a vector object (begin/end at *(obj+vo))
        for (int layout = 0; layout < 2; ++layout) {
            uintptr_t b, e;
            if (layout == 0) { b = v0; e = v1; }
            else {
                if (!mem::plausiblePtr(v1)) continue;
                b = mem::read<uintptr_t>(v0);
                e = mem::read<uintptr_t>(v0 + 8);
            }
            if (!mem::plausiblePtr(b) || e <= b) continue;
            uintptr_t bytes = e - b;
            if (bytes > 0x8000) continue;

            const uintptr_t strides[2] = { 8, 16 };
            for (int si = 0; si < 2; ++si) {
                uintptr_t stride = strides[si];
                uintptr_t cnt = bytes / stride;
                if (cnt < 4 || cnt > 300) continue;

                uintptr_t first = mem::read<uintptr_t>(b);
                if (!mem::plausiblePtr(first)) continue;
                if (!mem::inModule(mem::read<uintptr_t>(first))) continue;
                ++g_vecs;

                uintptr_t offs[8]; int n = 0;
                int na = 0, nb = 0;
                uintptr_t oa[4]{}, ob[4]{};
                if (stringOffsetsOf(first, oa, 4, na))
                    for (int i = 0; i < na; ++i) offs[n++] = oa[i];
                if (stringOffsetsOf(obj, ob, 4, nb))
                    for (int i = 0; i < nb; ++i) offs[n++] = ob[i];
                if (!n) continue;

                for (int k = 0; k < n; ++k) {
                    uintptr_t s = offs[k];
                    bool ws = false, pl = false;
                    uintptr_t lim = cnt < 32 ? cnt : 32;
                    for (uintptr_t i = 0; i < lim; ++i) {
                        uintptr_t c = mem::read<uintptr_t>(b + i * stride);
                        if (!mem::plausiblePtr(c)) continue;
                        std::string nm = mem::readStdString(c + s, 48);
                        if (nm == "Workspace") ws = true;
                        else if (nm == "Players") pl = true;
                        if (ws && pl) break;
                    }
                    if (ws) ++g_ws;
                    if (ws && pl) {
                        commitDm(fakeRva, realOff, s, vo, stride);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

inline bool tryFindDataModel(uintptr_t obj, uintptr_t fakeRva) {
    if (tryDataModelByChildren(obj, fakeRva, 0)) return true;
    for (uintptr_t fo = 0; fo < 0x600; fo += 8) {
        uintptr_t q = mem::read<uintptr_t>(obj + fo);
        if (!mem::plausiblePtr(q) || mem::inModule(q)) continue;
        if (tryDataModelByChildren(q, fakeRva, fo)) return true;
    }
    return false;
}


inline size_t g_secs = 0, g_bytes = 0, g_ptrs = 0, g_objs = 0, g_game = 0;
inline int g_dbg = 0;

inline bool tryDataModel(uintptr_t obj, uintptr_t fakeRva) {
    uint8_t head[0x600];
    if (!mem::readBuf(obj, head, sizeof(head))) return false;

    uintptr_t nameOff = 0;
    if (!findStdStringIn(head, sizeof(head), "Game", nameOff)) return false;
    ++g_game;
    if (g_dbg < 8) {
        printf("[probe] Game-Kandidat obj=0x%llx nameOff=0x%llx\n",
            (unsigned long long)obj, (unsigned long long)nameOff);
        ++g_dbg;
    }

    uintptr_t cOff = 0, cStride = 0;
    if (deriveChildrenRaw(obj, nameOff, cOff, cStride, true)) {
        if (g_dbg <= 8) printf("[probe] children ok off=0x%llx stride=%llu\n",
            (unsigned long long)cOff, (unsigned long long)cStride);
        commitDm(fakeRva, 0, nameOff, cOff, cStride);
        return true;
    }
    // FakeDataModel wrapper: field points at the real DataModel
    for (uintptr_t fo = 0; fo < 0x600; fo += 8) {
        uintptr_t q = mem::read<uintptr_t>(obj + fo);
        if (!mem::plausiblePtr(q) || mem::inModule(q)) continue;
        uint8_t qh[0x200];
        if (!mem::readBuf(q, qh, sizeof(qh))) continue;
        uintptr_t qn = 0;
        if (!findStdStringIn(qh, sizeof(qh), "Game", qn)) continue;
        uintptr_t qc = 0, qs = 0;
        if (deriveChildrenRaw(q, qn, qc, qs, true)) {
            commitDm(fakeRva, fo, qn, qc, qs);
            return true;
        }
    }
    return false;
}

inline bool scanDataModel() {
    auto secs = mem::writableSections();
    if (secs.empty()) return false;
    const size_t CHUNK = 1 << 20;
    std::vector<uint8_t> buf(CHUNK);

    g_secs = secs.size();
    for (auto& s : secs) {
        g_bytes += s.size;
        for (size_t off = 0; off < s.size; off += CHUNK) {
            size_t n = (std::min)(CHUNK, s.size - off);
            if (!mem::readBuf(s.addr + off, buf.data(), n)) continue;
            for (size_t i = 0; i + 8 <= n; i += 8) {
                uintptr_t v = *(uintptr_t*)(buf.data() + i);
                if (!mem::plausiblePtr(v) || mem::inModule(v)) continue;
                ++g_ptrs;
                uintptr_t vt = mem::read<uintptr_t>(v);
                if (!mem::inModule(vt)) continue;   // must look like an object
                ++g_objs;
                uintptr_t slot = s.addr + off + i;
                if (tryFindDataModel(v, slot - mem::base)) return true;
                uintptr_t inner = mem::read<uintptr_t>(v);
                if (mem::plausiblePtr(inner) && !mem::inModule(inner))
                    if (tryFindDataModel(inner, v - mem::base)) return true;
            }
        }
    }
    printf("[probe] sections=%zu bytes=%zu ptr=%zu obj=%zu vec=%zu ws=%zu\n",
        g_secs, g_bytes, g_ptrs, g_objs, g_vecs, g_ws);
    return false;
}

// --- characters -----------------------------------------------------------
struct CharInfo {
    uintptr_t player = 0, character = 0, head = 0, hum = 0, root = 0;
    uintptr_t charFieldOff = 0;
};

inline bool deriveCharacters(uintptr_t playersSvc, std::vector<CharInfo>& out) {
    std::vector<uintptr_t> votes;
    for (uintptr_t p : rb::children(playersSvc)) {
        std::string pn = rb::name(p);
        if (pn.empty()) continue;

        for (uintptr_t o = 0; o <= 0x800; o += 8) {
            uintptr_t q = mem::read<uintptr_t>(p + o);
            if (!mem::plausiblePtr(q) || mem::inModule(q)) continue;
            uintptr_t vt = mem::read<uintptr_t>(q);
            if (!mem::inModule(vt)) continue;
            if (mem::readStdString(q + off.InstanceName) != pn) continue;

            uintptr_t hum = rb::findChild(q, "Humanoid");
            if (!hum) continue;
            uintptr_t head = rb::findChild(q, "Head");
            if (!head) continue;

            CharInfo ci;
            ci.player = p; ci.character = q; ci.head = head; ci.hum = hum;
            ci.root = rb::findChild(q, "HumanoidRootPart");
            if (!ci.root) ci.root = rb::findChild(q, "Torso");
            ci.charFieldOff = o;
            out.push_back(ci);
            votes.push_back(o);
            break;
        }
    }
    if (out.empty()) return false;

    uintptr_t best = 0; size_t bestCount = 0;
    for (uintptr_t o : votes) {
        size_t c = (size_t)std::count(votes.begin(), votes.end(), o);
        if (c > bestCount) { bestCount = c; best = o; }
    }
    off.PlayerCharacter = best;
    return true;
}

// --- parts ----------------------------------------------------------------
inline bool deriveParts(const std::vector<CharInfo>& chars) {
    for (auto& ci : chars) {
        if (!ci.head || !ci.root) continue;
        for (uintptr_t po = 0; po <= 0x500; po += 8) {
            uintptr_t ph = mem::read<uintptr_t>(ci.head + po);
            uintptr_t pr = mem::read<uintptr_t>(ci.root + po);
            if (!mem::plausiblePtr(ph) || !mem::plausiblePtr(pr) || ph == pr) continue;

            for (uintptr_t vo = 0; vo <= 0x300; vo += 4) {
                Vec3 hp = mem::read<Vec3>(ph + vo);
                Vec3 rp = mem::read<Vec3>(pr + vo);
                if (!std::isfinite(hp.x) || !std::isfinite(hp.y) || !std::isfinite(hp.z)) continue;
                if (!std::isfinite(rp.x) || !std::isfinite(rp.y) || !std::isfinite(rp.z)) continue;
                if (fabsf(hp.x) > 1e6f || fabsf(hp.y) > 1e6f || fabsf(hp.z) > 1e6f) continue;
                if (fabsf(rp.x) > 1e6f || fabsf(rp.y) > 1e6f || fabsf(rp.z) > 1e6f) continue;
                if (hp.len2() < 0.01f || rp.len2() < 0.01f) continue;
                float d2 = (hp - rp).len2();
                if (d2 < 0.25f || d2 > 64.0f) continue;   // head 0.5..8 studs from root
                if (hp.y < rp.y + 0.1f) continue;         // head above root
                off.BasePartPrimitive = po;
                off.PrimitivePosition = vo;
                return true;
            }
        }
    }
    return false;
}

inline bool deriveHealth(uintptr_t hum) {
    for (uintptr_t o = 0; o + 8 <= 0x500; o += 4) {
        float a = mem::read<float>(hum + o);
        float b = mem::read<float>(hum + o + 4);
        if (a > 0.0f && a <= 1000.0f && fabsf(a - b) < 0.001f) {
            off.HumanoidHealth = o;
            return true;
        }
    }
    for (uintptr_t o = 0; o + 4 <= 0x500; o += 4) {
        float a = mem::read<float>(hum + o);
        if (fabsf(a - 100.0f) < 0.001f) { off.HumanoidHealth = o; return true; }
    }
    return false;
}

inline bool deriveTeam(uintptr_t dm, const std::vector<CharInfo>& chars) {
    uintptr_t teamsSvc = rb::findChild(dm, "Teams");
    if (!teamsSvc) return false;
    auto teamObjs = rb::children(teamsSvc);
    if (teamObjs.empty()) return false;

    uintptr_t bestOff = 0;
    int bestHits = 0;
    for (uintptr_t o = 0; o <= 0x800; o += 8) {
        int hits = 0;
        for (auto& ci : chars) {
            uintptr_t t = mem::read<uintptr_t>(ci.player + o);
            for (uintptr_t t2 : teamObjs) if (t == t2) { ++hits; break; }
        }
        if (hits > bestHits) { bestHits = hits; bestOff = o; }
    }
    if (bestHits > 0) { off.PlayerTeam = bestOff; return true; }
    return false;
}

// --- camera ---------------------------------------------------------------
inline bool orthonormal(const float* m) {
    for (int r = 0; r < 3; ++r) {
        float len = m[r * 3] * m[r * 3] + m[r * 3 + 1] * m[r * 3 + 1] + m[r * 3 + 2] * m[r * 3 + 2];
        if (fabsf(len - 1.0f) > 0.01f) return false;
    }
    for (int a = 0; a < 3; ++a)
        for (int b = a + 1; b < 3; ++b) {
            float d = m[a * 3] * m[b * 3] + m[a * 3 + 1] * m[b * 3 + 1] + m[a * 3 + 2] * m[b * 3 + 2];
            if (fabsf(d) > 0.01f) return false;
        }
    return true;
}
inline bool plausiblePos(const float* p) {
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(p[i]) || fabsf(p[i]) > 1e6f) return false;
    return p[0] * p[0] + p[1] * p[1] + p[2] * p[2] > 1.0f;
}

inline bool deriveCamera(uintptr_t ws, const std::vector<Vec3>& heads) {
    uintptr_t cam = off.WorkspaceCamera
        ? mem::read<uintptr_t>(ws + off.WorkspaceCamera)
        : rb::findChild(ws, "Camera");
    if (!cam) return false;

    struct Cand { uintptr_t off; int layout; Vec3 pos; };
    std::vector<Cand> cands;

    for (uintptr_t o = 0; o + 48 <= 0x800; o += 4) {
        float f[12]{};
        if (!mem::readBuf(cam + o, f, sizeof(f))) break;
        if (orthonormal(f + 0) && plausiblePos(f + 9))
            cands.push_back({ o, 1, { f[9], f[10], f[11] } });
        if (orthonormal(f + 3) && plausiblePos(f + 0))
            cands.push_back({ o, 0, { f[0], f[1], f[2] } });
    }
    if (cands.empty()) return false;

    size_t best = 0;
    float bestD = 1e30f;
    for (size_t i = 0; i < cands.size(); ++i) {
        float d = 1e30f;
        for (auto& hp : heads) {
            float dd = (cands[i].pos - hp).len2();
            if (dd < d) d = dd;
        }
        if (d < bestD) { bestD = d; best = i; }
    }
    off.CameraCFrame = cands[best].off;
    off.CameraLayout = cands[best].layout;

    uintptr_t cf = off.CameraCFrame;
    float bestScore = 1e9f;
    uintptr_t from = cf > 0x80 ? cf - 0x80 : 0;
    for (uintptr_t o = from; o <= cf + 0x80; o += 4) {
        if (o >= cf && o < cf + 48) continue;
        float v = mem::read<float>(cam + o);
        if (!(v >= 20.0f && v <= 140.0f)) continue;
        float score = fabsf(v - 70.0f);
        if (score < bestScore) { bestScore = score; off.CameraFOV = o; }
    }
    return true;
}

inline bool validate() {
    uintptr_t dm = rb::dataModel();
    if (!dm) return false;
    uintptr_t ws = rb::findChild(dm, "Workspace");
    uintptr_t pl = rb::findChild(dm, "Players");
    return ws && pl;
}

inline void findHeapString(const char* want) {
    const size_t len = strlen(want);
    const uintptr_t maxAddr = 0x00007FFFFFFFFFFFULL;
    std::vector<uint8_t> buf(1 << 20);
    uintptr_t addr = 0;
    size_t total = 0, hits = 0;

    while (addr < maxAddr) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQueryEx(mem::h, (LPCVOID)addr, &mbi, sizeof(mbi))) break;
        uintptr_t a = (uintptr_t)mbi.BaseAddress;
        size_t s = mbi.RegionSize;

        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE) {
            DWORD pr = mbi.Protect;
            bool ok = !(pr & (PAGE_NOACCESS | PAGE_GUARD)) &&
                (pr & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                       PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
            if (ok) {
                total += s;
                for (size_t off = 0; off < s; off += buf.size()) {
                    size_t n = (std::min)(buf.size(), s - off);
                    if (!mem::readBuf(a + off, buf.data(), n)) continue;
                    for (size_t i = 0; i + len + 0x20 <= n; ++i) {
                        if (buf[i] != (uint8_t)want[0]) continue;
                        if (memcmp(buf.data() + i, want, len) != 0) continue;
                        uintptr_t strAddr = a + off + i;
                        if (strAddr & 7) continue;
                        uint64_t sz  = *(uint64_t*)(buf.data() + i + 0x10);
                        uint64_t cap = *(uint64_t*)(buf.data() + i + 0x18);
                        if (sz != len || cap < 15 || cap > 0x1000) continue;
                        printf("[heap] \"%s\" @0x%llx size=%llu cap=%llu\n",
                            want, (unsigned long long)strAddr,
                            (unsigned long long)sz, (unsigned long long)cap);
                        for (uintptr_t back = 0x40; back <= 0x1000; back += 8) {
                            uintptr_t cand = strAddr - back;
                            if (!mem::plausiblePtr(cand)) break;
                            uintptr_t vt = mem::read<uintptr_t>(cand);
                            if (mem::inModule(vt)) {
                                printf("      obj?=0x%llx vt=0x%llx nameOff=0x%llx\n",
                                    (unsigned long long)cand, (unsigned long long)vt,
                                    (unsigned long long)back);
                                break;
                            }
                        }
                        if (++hits >= 20) return;
                    }
                }
            }
        }
        if (a + s <= addr) break;
        addr = a + s;
    }
    printf("[heap] private=%zu MB hits=%zu\n", total >> 20, hits);
}

inline void findPointer(uintptr_t target) {
    const uintptr_t maxAddr = 0x00007FFFFFFFFFFFULL;
    std::vector<uint8_t> buf(1 << 20);
    uintptr_t addr = 0;
    size_t total = 0, hits = 0;

    printf("[ptr] Ziel 0x%llx\n", (unsigned long long)target);

    // 1. Modul: statische Pointer (das ist der FakeDataModel-Kandidat)
    auto secs = mem::writableSections();
    for (auto& s : secs) {
        std::vector<uint8_t> mb(s.size);
        if (!mem::readBuf(s.addr, mb.data(), mb.size())) continue;
        for (size_t i = 0; i + 8 <= mb.size(); i += 8) {
            if (*(uintptr_t*)(mb.data() + i) != target) continue;
            uintptr_t at = s.addr + i;
            printf("[ptr] MODUL 0x%llx  RVA=0x%llx\n",
                (unsigned long long)at, (unsigned long long)(at - mem::base));
            if (++hits >= 24) return;
        }
    }

    // 2. Heap: wer zeigt sonst noch darauf
    while (addr < maxAddr && hits < 24) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQueryEx(mem::h, (LPCVOID)addr, &mbi, sizeof(mbi))) break;
        uintptr_t a = (uintptr_t)mbi.BaseAddress;
        size_t s = mbi.RegionSize;

        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE) {
            DWORD pr = mbi.Protect;
            bool ok = !(pr & (PAGE_NOACCESS | PAGE_GUARD)) &&
                (pr & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                       PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
            if (ok) {
                total += s;
                for (size_t off = 0; off < s; off += buf.size()) {
                    size_t n = (std::min)(buf.size(), s - off);
                    if (!mem::readBuf(a + off, buf.data(), n)) continue;
                    for (size_t i = 0; i + 8 <= n; i += 8) {
                        if (*(uintptr_t*)(buf.data() + i) != target) continue;
                        uintptr_t at = a + off + i;
                        printf("[ptr] HEAP  0x%llx\n", (unsigned long long)at);
                        for (uintptr_t back = 0x40; back <= 0x2000; back += 8) {
                            uintptr_t cand = at - back;
                            if (!mem::plausiblePtr(cand)) break;
                            uintptr_t vt = mem::read<uintptr_t>(cand);
                            if (mem::inModule(vt)) {
                                printf("       obj?=0x%llx class=\"%s\" fieldOff=0x%llx\n",
                                    (unsigned long long)cand, rb::className(cand).c_str(),
                                    (unsigned long long)back);
                                break;
                            }
                        }
                        if (++hits >= 24) return;
                    }
                }
            }
        }
        if (a + s <= addr) break;
        addr = a + s;
    }
    printf("[ptr] private=%zu MB hits=%zu\n", total >> 20, hits);
}

inline void hexDump(uintptr_t addr, size_t len) {
    std::vector<uint8_t> buf(len);
    if (!mem::readBuf(addr, buf.data(), len)) { printf("[hex] unreadable\n"); return; }
    for (size_t i = 0; i < len; i += 16) {
        printf("%016llx  ", (unsigned long long)(addr + i));
        for (size_t j = 0; j < 16; ++j) {
            if (i + j < len) printf("%02x ", buf[i + j]);
            else printf("   ");
        }
        printf(" |");
        for (size_t j = 0; j < 16 && i + j < len; ++j) {
            unsigned char c = buf[i + j];
            putchar(c >= 0x20 && c < 0x7f ? c : '.');
        }
        printf("|\n");
    }
}

inline void locateByName(const char* want) {
    const size_t len = strlen(want);
    std::vector<uint8_t> buf(1 << 20);
    uintptr_t addr = 0;
    const uintptr_t maxAddr = 0x00007FFFFFFFFFFFULL;
    int found = 0;

    printf("[locate] suche \"%s\" im Heap (Rohstring + Klassen-Check) ...\n", want);

    while (addr < maxAddr && found < 6) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQueryEx(mem::h, (LPCVOID)addr, &mbi, sizeof(mbi))) break;
        uintptr_t a = (uintptr_t)mbi.BaseAddress;
        size_t s = mbi.RegionSize;

        if (mbi.State == MEM_COMMIT) {
            DWORD pr = mbi.Protect;
            bool ok = !(pr & (PAGE_NOACCESS | PAGE_GUARD)) &&
                (pr & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                       PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
            if (ok) {
                for (size_t so = 0; so < s; so += buf.size()) {
                    size_t n = (std::min)(buf.size(), s - so);
                    if (!mem::readBuf(a + so, buf.data(), n)) continue;
                    for (size_t i = 0; i + len <= n; ++i) {
                        if (buf[i] != (uint8_t)want[0]) continue;
                        if (memcmp(buf.data() + i, want, len) != 0) continue;
                        uintptr_t strAddr = a + so + i;

                        for (uintptr_t back = 0x40; back <= 0x200; back += 8) {
                            uintptr_t cand = strAddr - back;
                            if (!mem::plausiblePtr(cand)) break;
                            uintptr_t vt = mem::read<uintptr_t>(cand);
                            if (!mem::inModule(vt)) continue;
                            if (rb::className(cand) != want) continue;

                            printf("[locate] inst=0x%llx name=\"%s\" class=\"%s\" nameOff=0x%llx\n",
                                (unsigned long long)cand, rb::name(cand).c_str(),
                                rb::className(cand).c_str(), (unsigned long long)back);
                            ++found;

                            uintptr_t cur = cand;
                            for (int depth = 0; depth < 6; ++depth) {
                                uintptr_t par = mem::read<uintptr_t>(cur + off.InstanceParent);
                                if (!mem::plausiblePtr(par)) break;
                                std::string pc = rb::className(par);
                                printf("          parent[%d] 0x%llx \"%s\" class=\"%s\"\n",
                                    depth, (unsigned long long)par, rb::name(par).c_str(), pc.c_str());
                                if (pc == "DataModel") {
                                    auto secs = mem::writableSections();
                                    int hits = 0;
                                    for (auto& sec : secs) {
                                        std::vector<uint8_t> mb(sec.size);
                                        if (!mem::readBuf(sec.addr, mb.data(), mb.size())) continue;
                                        for (size_t j = 0; j + 8 <= mb.size(); j += 8) {
                                            if (*(uintptr_t*)(mb.data() + j) != par) continue;
                                            uintptr_t at = sec.addr + j;
                                            printf("          [static] 0x%llx  RVA=0x%llx\n",
                                                (unsigned long long)at,
                                                (unsigned long long)(at - mem::base));
                                            if (++hits >= 8) break;
                                        }
                                        if (hits >= 8) break;
                                    }
                                    if (!hits) printf("          [static] kein Pointer im Modul\n");
                                    break;
                                }
                                cur = par;
                            }
                            break;
                        }
                    }
                }
            }
        }
        if (a + s <= addr) break;
        addr = a + s;
    }
    if (!found) printf("[locate] nichts gefunden\n");
}

inline void scanObjects(uintptr_t obj, size_t size) {
    printf("[scan] obj=0x%llx size=0x%llx\n", (unsigned long long)obj, (unsigned long long)size);
    std::vector<uint8_t> buf(size);
    if (!mem::readBuf(obj, buf.data(), size)) { printf("  unreadable\n"); return; }
    for (size_t o = 0; o + 8 <= size; o += 8) {
        uintptr_t q = *(uintptr_t*)(buf.data() + o);
        if (!mem::plausiblePtr(q) || mem::inModule(q)) continue;
        uintptr_t vt = mem::read<uintptr_t>(q);
        if (!mem::inModule(vt)) continue;
        std::string cls = rb::className(q);
        auto k = rb::children(q);
        printf("  +0x%04zx -> 0x%llx class=\"%s\" name=\"%s\" kids=%zu\n",
            o, (unsigned long long)q, cls.c_str(), rb::name(q).c_str(), k.size());
        for (size_t i = 0; i < k.size() && i < 5; ++i)
            printf("       [%zu] \"%s\" class=\"%s\"\n", i,
                rb::name(k[i]).c_str(), rb::className(k[i]).c_str());
    }
}

inline void dumpObject(uintptr_t obj) {    printf("[dump] obj=0x%llx\n", (unsigned long long)obj);
    uintptr_t vt = mem::read<uintptr_t>(obj);
    printf("  vtable=0x%llx inModule=%d\n", (unsigned long long)vt, (int)mem::inModule(vt));

    uint8_t buf[0x800];
    if (!mem::readBuf(obj, buf, sizeof(buf))) { printf("  unreadable\n"); return; }

    printf("  -- std::string candidates --\n");
    for (size_t o = 0; o + 0x20 <= sizeof(buf); o += 8) {
        uint64_t sz  = *(uint64_t*)(buf + o + 0x10);
        uint64_t cap = *(uint64_t*)(buf + o + 0x18);
        if (sz == 0 || sz > 64 || cap < 15) continue;
        std::string s = mem::readStdString(obj + o, 64);
        if (s.empty()) continue;
        bool printable = true;
        for (unsigned char c : s) if (c < 0x20 || c > 0x7e) { printable = false; break; }
        if (!printable) continue;
        printf("    @0x%03zx size=%llu cap=%llu = \"%s\"\n", o,
            (unsigned long long)sz, (unsigned long long)cap, s.c_str());
    }

    printf("  -- vector candidates --\n");
    for (size_t o = 0; o + 16 <= sizeof(buf); o += 8) {
        uintptr_t b = *(uintptr_t*)(buf + o);
        uintptr_t e = *(uintptr_t*)(buf + o + 8);
        if (!mem::plausiblePtr(b) || e <= b) continue;
        uintptr_t bytes = e - b;
        if (bytes > 0x20000) continue;

        const uintptr_t strides[2] = { 8, 16 };
        for (int si = 0; si < 2; ++si) {
            uintptr_t stride = strides[si];
            uintptr_t cnt = bytes / stride;
            if (cnt < 1 || cnt > 256) continue;
            uintptr_t first = mem::read<uintptr_t>(b);
            if (!mem::plausiblePtr(first)) continue;
            uintptr_t fvt = mem::read<uintptr_t>(first);
            if (!mem::inModule(fvt)) continue;
            printf("    @0x%03zx stride=%llu count=%llu first=0x%llx vt=0x%llx\n",
                o, (unsigned long long)stride, (unsigned long long)cnt,
                (unsigned long long)first, (unsigned long long)fvt);
            for (uintptr_t i = 0; i < cnt && i < 6; ++i) {
                uintptr_t el = mem::read<uintptr_t>(b + i * stride);
                if (!mem::plausiblePtr(el)) continue;
                printf("       [%llu] el=0x%llx", (unsigned long long)i, (unsigned long long)el);
                for (uintptr_t no = 0; no <= 0x400; no += 8) {
                    std::string nm = mem::readStdString(el + no, 48);
                    if (nm.empty() || nm.size() > 48) continue;
                    bool pr = true;
                    for (unsigned char c : nm) if (c < 0x20 || c > 0x7e) { pr = false; break; }
                    if (!pr) continue;
                    printf("  name@0x%llx=\"%s\"", (unsigned long long)no, nm.c_str());
                    break;
                }
                printf("\n");
            }
        }
    }
}

inline bool run() {
    if (!mem::base) return false;
    printf("[*] Offsets ableiten (1-3 s) ...\n");

    if (!scanDataModel()) { printf("[!] DataModel nicht gefunden\n"); return false; }
    printf("[+] InstanceName=0x%llx  Children=0x%llx (stride %llu)\n",
        (unsigned long long)off.InstanceName,
        (unsigned long long)off.InstanceChildren,
        (unsigned long long)off.InstanceChildrenStride);
    printf("[+] FakeDataModel=0x%llx  RealDataModel=0x%llx\n",
        (unsigned long long)off.FakeDataModel,
        (unsigned long long)off.RealDataModel);

    uintptr_t dm = rb::dataModel();
    uintptr_t ws = rb::findChild(dm, "Workspace");
    uintptr_t pl = rb::findChild(dm, "Players");
    if (!ws || !pl) { printf("[!] Workspace/Players nicht gefunden\n"); return false; }

    std::vector<CharInfo> chars;
    if (!deriveCharacters(pl, chars)) {
        printf("[!] Kein Character gefunden — bist du im Match?\n");
        return false;
    }
    printf("[+] %zu Character  PlayerCharacter=0x%llx\n",
        chars.size(), (unsigned long long)off.PlayerCharacter);

    if (!deriveParts(chars)) { printf("[!] Primitive-Offsets nicht gefunden\n"); return false; }
    printf("[+] BasePartPrimitive=0x%llx  PrimitivePosition=0x%llx\n",
        (unsigned long long)off.BasePartPrimitive,
        (unsigned long long)off.PrimitivePosition);

    if (deriveHealth(chars[0].hum))
        printf("[+] HumanoidHealth=0x%llx\n", (unsigned long long)off.HumanoidHealth);
    else
        printf("[!] HumanoidHealth nicht gefunden\n");

    if (deriveTeam(dm, chars))
        printf("[+] PlayerTeam=0x%llx\n", (unsigned long long)off.PlayerTeam);
    else
        printf("[*] Kein Team-Offset — Team-Check bleibt aus\n");

    std::vector<Vec3> heads;
    for (auto& ci : chars) {
        Vec3 p = partPosition(ci.head);
        if (p.len2() > 0.01f) heads.push_back(p);
    }
    if (deriveCamera(ws, heads))
        printf("[+] CameraCFrame=0x%llx  layout=%d  FOV=0x%llx\n",
            (unsigned long long)off.CameraCFrame, off.CameraLayout,
            (unsigned long long)off.CameraFOV);
    else
        printf("[!] Camera nicht gefunden — ESP/Aimbot bleibt aus\n");

    off.loaded = true;
    return true;
}

} // namespace derive
