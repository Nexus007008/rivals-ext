// rivals-ext — external ESP + aimbot for Roblox (Rivals)
// Build (MSVC x64): build.bat      Offsets: offsets.ini (auto-derived)
#include "src/cheat.hpp"
#include "src/derive.hpp"
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

static std::string exeDir() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring w(path);
    size_t pos = w.find_last_of(L"\\/");
    if (pos != std::wstring::npos) w.resize(pos + 1);
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static void diagnose() {
    uintptr_t fdm = rb::viaFakeDataModel();
    uintptr_t ved = rb::viaVisualEngine();
    printf("[diag] FakeDataModel-Pfad = 0x%llx  kids=%zu\n",
        (unsigned long long)fdm, rb::childCount(fdm));
    printf("[diag] VisualEngine-Pfad  = 0x%llx  kids=%zu\n",
        (unsigned long long)ved, rb::childCount(ved));
    uintptr_t dm = rb::dataModel();
    printf("[diag] DataModel          = 0x%llx\n", (unsigned long long)dm);
    if (!dm) { printf("[diag] -> FakeDataModel/RealDataModel falsch\n"); return; }
    printf("[diag] DataModel name     = \"%s\"  class=\"%s\"\n",
        rb::name(dm).c_str(), rb::className(dm).c_str());

    // Wrapper absuchen, falls das DataModel leer ist (Client im Ladezustand
    // oder neues DataModel nach Map-Wechsel).
    uintptr_t wrapper = mem::base && off.FakeDataModel
        ? mem::read<uintptr_t>(mem::base + off.FakeDataModel) : 0;
    printf("[diag] Wrapper           = 0x%llx\n", (unsigned long long)wrapper);
    if (wrapper) {
        for (uintptr_t o = 0; o <= 0x400; o += 8) {
            uintptr_t q = mem::read<uintptr_t>(wrapper + o);
            if (!mem::plausiblePtr(q) || mem::inModule(q)) continue;
            uintptr_t vt = mem::read<uintptr_t>(q);
            if (!mem::inModule(vt)) continue;
            std::string cls = rb::className(q);
            if (cls != "DataModel") continue;
            auto k = rb::children(q);
            printf("        +0x%03llx -> 0x%llx class=\"%s\" name=\"%s\" kids=%zu\n",
                (unsigned long long)o, (unsigned long long)q, cls.c_str(),
                rb::name(q).c_str(), k.size());
            for (size_t i = 0; i < k.size() && i < 6; ++i)
                printf("             [%zu] \"%s\" class=\"%s\"\n", i,
                    rb::name(k[i]).c_str(), rb::className(k[i]).c_str());
        }
    }

    uintptr_t ws = off.DataModelWorkspace ? mem::read<uintptr_t>(dm + off.DataModelWorkspace) : 0;
    printf("[diag] Workspace(field)   = 0x%llx  name=\"%s\"\n",
        (unsigned long long)ws, rb::name(ws).c_str());

    auto kids = rb::children(dm);
    printf("[diag] DataModel children = %zu\n", kids.size());
    for (size_t i = 0; i < kids.size() && i < 10; ++i)
        printf("        [%zu] 0x%llx  \"%s\"\n", i,
            (unsigned long long)kids[i], rb::name(kids[i]).c_str());

    uintptr_t pl = rb::findChild(dm, "Players");
    printf("[diag] Players            = 0x%llx\n", (unsigned long long)pl);
    if (!pl) return;

    uintptr_t lp = 0;
    if (off.PlayersLocalPlayer) lp = mem::read<uintptr_t>(pl + off.PlayersLocalPlayer);
    printf("[diag] LocalPlayer        = 0x%llx  name=\"%s\"\n",
        (unsigned long long)lp, rb::name(lp).c_str());

    if (lp) {
        printf("[diag] LocalPlayer Felder mit Objekt-Pointer:\n");
        for (uintptr_t o = 0; o <= 0x1000; o += 8) {
            uintptr_t q = mem::read<uintptr_t>(lp + o);
            if (!mem::plausiblePtr(q) || mem::inModule(q)) continue;
            uintptr_t vt = mem::read<uintptr_t>(q);
            if (!mem::inModule(vt)) continue;
            auto kids = rb::children(q);
            if (kids.empty()) continue;
            std::string nm = rb::name(q);
            printf("        +0x%03llx -> 0x%llx  name=\"%s\"  class=\"%s\"  kids=%zu\n",
                (unsigned long long)o, (unsigned long long)q, nm.c_str(),
                rb::className(q).c_str(), kids.size());
            for (size_t i = 0; i < kids.size() && i < 8; ++i)
                printf("             [%zu] \"%s\" class=\"%s\"\n", i,
                    rb::name(kids[i]).c_str(), rb::className(kids[i]).c_str());
        }
    }

    auto players = getPlayers(pl);
    printf("[diag] players gelesen    = %zu\n", players.size());
    for (size_t i = 0; i < players.size() && i < 8; ++i) {
        auto& p = players[i];
        printf("        \"%s\" char=0x%llx hum=0x%llx hp=%.0f head=(%.1f %.1f %.1f) valid=%d\n",
            p.name.c_str(), (unsigned long long)p.character, (unsigned long long)p.humanoid,
            p.health, p.headPos.x, p.headPos.y, p.headPos.z, (int)p.valid);
    }

    uintptr_t camPtr = off.WorkspaceCamera ? mem::read<uintptr_t>(ws + off.WorkspaceCamera) : 0;
    Cam cam = readCamera(camPtr);
    printf("[diag] Camera             = 0x%llx  ok=%d  fov=%.1f\n",
        (unsigned long long)camPtr, (int)cam.ok, cam.fov);

    if (camPtr) {
        printf("[diag] Camera CFrame-Bloecke:\n");
        for (uintptr_t o = 0; o + 48 <= 0x800; o += 4) {
            float f[12]{};
            if (!mem::readBuf(camPtr + o, f, sizeof(f))) break;
            bool rotFirst = true, posFirst = true;
            for (int r = 0; r < 3 && rotFirst; ++r) {
                float l = f[r * 3] * f[r * 3] + f[r * 3 + 1] * f[r * 3 + 1] + f[r * 3 + 2] * f[r * 3 + 2];
                if (fabsf(l - 1.0f) > 0.02f) rotFirst = false;
            }
            for (int r = 0; r < 3 && posFirst; ++r) {
                float l = f[3 + r * 3] * f[3 + r * 3] + f[3 + r * 3 + 1] * f[3 + r * 3 + 1] + f[3 + r * 3 + 2] * f[3 + r * 3 + 2];
                if (fabsf(l - 1.0f) > 0.02f) posFirst = false;
            }
            bool posOkA = f[9] * f[9] + f[10] * f[10] + f[11] * f[11] > 1.0f;
            bool posOkB = f[0] * f[0] + f[1] * f[1] + f[2] * f[2] > 1.0f;
            if (!((rotFirst && posOkA) || (posFirst && posOkB))) continue;
            printf("        @0x%03llx rotFirst=%d posFirst=%d  pos=(%.2f %.2f %.2f)\n",
                (unsigned long long)o, (int)rotFirst, (int)posFirst,
                rotFirst ? f[9] : f[0], rotFirst ? f[10] : f[1], rotFirst ? f[11] : f[2]);
        }
    }
    printf("[diag] cam pos            = (%.2f %.2f %.2f)\n", cam.pos.x, cam.pos.y, cam.pos.z);

    if (camPtr) {
        printf("[diag] Camera floats 0x100..0x160:\n");
        for (uintptr_t o = 0x100; o <= 0x160; o += 4) {
            float v = mem::read<float>(camPtr + o);
            if (!std::isfinite(v)) continue;
            if (fabsf(v) < 1e-6f) continue;
            printf("        +0x%03llx = %.4f\n", (unsigned long long)o, v);
        }
    }

    if (ws) {
        auto wk = rb::children(ws);
        printf("[diag] Workspace children = %zu\n", wk.size());
        for (size_t i = 0; i < wk.size() && i < 25; ++i) {
            std::string cls = rb::className(wk[i]);
            printf("        [%zu] \"%s\" class=\"%s\"\n", i, rb::name(wk[i]).c_str(), cls.c_str());
        }

        uintptr_t cr = rb::findChild(ws, "CharacterRoot");
        printf("[diag] CharacterRoot      = 0x%llx\n", (unsigned long long)cr);
        g_characterRoot = cr;
        auto chars = getCharacters();
        printf("[diag] getCharacters()    = %zu  (root=0x%llx)\n", chars.size(), (unsigned long long)off.HumanoidRootPart);
        for (size_t i = 0; i < chars.size() && i < 8; ++i) {
            auto& c = chars[i];
            printf("        \"%s\" hp=%.0f head=(%.1f %.1f %.1f) root=(%.1f %.1f %.1f) valid=%d\n",
                c.name.c_str(), c.health, c.headPos.x, c.headPos.y, c.headPos.z,
                c.rootPos.x, c.rootPos.y, c.rootPos.z, (int)c.valid);
        }
        if (cr) {
            auto ck = rb::children(cr);
            printf("[diag] CharacterRoot kids = %zu\n", ck.size());
            for (size_t i = 0; i < ck.size() && i < 20; ++i) {
                uintptr_t ch = ck[i];
                uintptr_t hum = rb::findChild(ch, "Humanoid");
                uintptr_t head = rb::findChild(ch, "Head");
                Vec3 hp = partPosition(head);
                printf("        [%zu] \"%s\" class=\"%s\" hum=0x%llx head=0x%llx pos=(%.1f %.1f %.1f)\n",
                    i, rb::name(ch).c_str(), rb::className(ch).c_str(),
                    (unsigned long long)hum, (unsigned long long)head,
                    hp.x, hp.y, hp.z);
                if (hum) {
                    printf("             health=%.1f rootpart=0x%llx\n",
                        mem::read<float>(hum + off.HumanoidHealth),
                        (unsigned long long)mem::read<uintptr_t>(hum + off.HumanoidRootPart));
                    printf("             Humanoid Pointer-Felder:\n");
                    for (uintptr_t ho = 0; ho <= 0x800; ho += 8) {
                        uintptr_t q = mem::read<uintptr_t>(hum + ho);
                        if (!mem::plausiblePtr(q) || mem::inModule(q)) continue;
                        uintptr_t vt = mem::read<uintptr_t>(q);
                        if (!mem::inModule(vt)) continue;
                        printf("               +0x%03llx -> 0x%llx \"%s\" class=\"%s\"\n",
                            (unsigned long long)ho, (unsigned long long)q,
                            rb::name(q).c_str(), rb::className(q).c_str());
                    }
                    if (head && camPtr) {
                        Vec2 s{};
                        Cam cam2 = readCamera(camPtr);
                        bool on = worldToScreen(hp, cam2, 1920.0f, 1080.0f, s);
                        printf("             head -> screen: %d (%.1f %.1f)  dist=%.1f\n",
                            (int)on, s.x, s.y, sqrtf((hp - cam2.pos).len2()));
                        Vec3 fwd = { -cam2.rot[2], -cam2.rot[5], -cam2.rot[8] };
                        Vec3 toHead = hp - cam2.pos;
                        float l = sqrtf(toHead.len2());
                        if (l > 0.01f) {
                            float dot = fwd.dot(toHead) / l;
                            printf("             fwd=(%.3f %.3f %.3f) toHead=(%.3f %.3f %.3f) dot=%.3f\n",
                                fwd.x, fwd.y, fwd.z,
                                toHead.x / l, toHead.y / l, toHead.z / l, dot);
                        }
                    }
                }
            }
        }
    }
    if (cam.ok && !players.empty()) {
        Vec2 s{};
        bool on = worldToScreen(players[0].headPos, cam, 1920.0f, 1080.0f, s);
        printf("[diag] head0 -> screen    = %d (%.1f %.1f)\n", (int)on, s.x, s.y);
    }
}

// Roblox laeuft oft elevated. Ungeschoente Injects (SendInput) werden von
// einer niedrigeren Integritaetsstufe still verworfen — deshalb startet
// der Prozess sich selbst mit Admin-Rechten neu.
static bool isElevated() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    TOKEN_ELEVATION te{};
    DWORD n = 0;
    bool ok = GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &n)
              && te.TokenIsElevated;
    CloseHandle(tok);
    return ok;
}

static bool relaunchElevated() {
    wchar_t exe[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return false;

    // Argumente hinter dem Programmnamen uebernehmen.
    std::wstring params;
    {
        std::wstring cmd = GetCommandLineW();
        size_t i = 0;
        if (!cmd.empty() && cmd[0] == L'"') { i = cmd.find(L'"', 1); if (i != std::wstring::npos) ++i; }
        else { i = cmd.find(L' '); }
        if (i != std::wstring::npos) params = cmd.substr(i);
    }

    HINSTANCE r = ShellExecuteW(nullptr, L"runas", exe,
        params.empty() ? nullptr : params.c_str(), nullptr, SW_SHOWNORMAL);
    return (INT_PTR)r > 32;
}

static void dumpInvNode(uintptr_t node, int depth) {
    int shown = 0;
    for (uintptr_t c : rb::children(node)) {
        std::string cn = rb::className(c);
        std::string nm = rb::name(c);
        int ic = iconFor(nm);
        printf("  %*s%-14s %-30s %s\n", depth * 2, "", cn.c_str(), nm.c_str(),
            ic >= 0 ? g_icons[ic].weapon.c_str() : "");
        if (depth < 2 && (cn == "Tool" || cn == "Model" || cn == "Folder" ||
                          cn == "Backpack" || cn == "Accessory"))
            dumpInvNode(c, depth + 1);
        if (++shown > 25) { printf("  %*s...\n", depth * 2, ""); break; }
    }
}

int main(int argc, char** argv) {
    SetConsoleTitleA("rivals-ext");    enableDpiAwareness();

    // RIVALS_NOELEV=1 ueberspringt den Neustart (fuer Konsolen-Diagnosen).
    if (!isElevated() && !GetEnvironmentVariableW(L"RIVALS_NOELEV", nullptr, 0)) {
        if (relaunchElevated()) return 0;
    }

    printf("============================================\n");
    printf(" rivals-ext  |  external ESP + aimbot\n");
    printf(" https://github.com/Nexus007008/rivals-ext\n");
    printf("============================================\n");

    DWORD forcedPid = 0;
    bool forceDerive = false;
    bool dry = false;
    uintptr_t dumpAddr = 0;
    const char* findStr = nullptr;
    uintptr_t findPtr = 0;
    const char* locateStr = nullptr;
    uintptr_t scanAddr = 0;
    size_t scanLen = 0;
    uintptr_t hexAddr = 0;
    size_t hexLen = 0;
    bool wallTest = false;
    bool aimTest = false;
    bool boundsTest = false;
    bool iconTest = false;
    bool panelTest = false;
    bool invTest = false;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--pid") && i + 1 < argc)
            forcedPid = (DWORD)strtoul(argv[++i], nullptr, 0);
        else if (!strcmp(argv[i], "--rederive"))
            forceDerive = true;
        else if (!strcmp(argv[i], "--dry"))
            dry = true;
        else if (!strcmp(argv[i], "--dump") && i + 1 < argc)
            dumpAddr = (uintptr_t)strtoull(argv[++i], nullptr, 0);
        else if (!strcmp(argv[i], "--findheap") && i + 1 < argc)
            findStr = argv[++i];
        else if (!strcmp(argv[i], "--findptr") && i + 1 < argc)
            findPtr = (uintptr_t)strtoull(argv[++i], nullptr, 0);
        else if (!strcmp(argv[i], "--locate") && i + 1 < argc)
            locateStr = argv[++i];
        else if (!strcmp(argv[i], "--scan") && i + 2 < argc) {
            scanAddr = (uintptr_t)strtoull(argv[++i], nullptr, 0);
            scanLen = (size_t)strtoul(argv[++i], nullptr, 0);
        }
        else if (!strcmp(argv[i], "--hex") && i + 2 < argc) {
            hexAddr = (uintptr_t)strtoull(argv[++i], nullptr, 0);
            hexLen = (size_t)strtoul(argv[++i], nullptr, 0);
        }
        else if (!strcmp(argv[i], "--wall"))
            wallTest = true;
        else if (!strcmp(argv[i], "--aimtest"))
            aimTest = true;
        else if (!strcmp(argv[i], "--bounds"))
            boundsTest = true;
        else if (!strcmp(argv[i], "--icons"))
            iconTest = true;
        else if (!strcmp(argv[i], "--panel"))
            panelTest = true;
        else if (!strcmp(argv[i], "--inv"))
            invTest = true;
    }

    // --icons: Icon-Ordner pruefen, ohne Roblox zu brauchen.
    if (iconTest) {
        loadIcons();
        const char* probe[] = {
            "Katana", "Knife", "Scythe", "Spear", "AK-47", "AUG", "Bow",
            "Sniper", "Revolver", "Handgun", "RPG", "Grenade", "Medkit",
            "WarHorn", "Satchel", "Molotov", "Exo", "Uzi", "Shotgun",
            "Burst Rifle", "Crossbow", "Minigun", "Paintball", "Chainsaw",
            "Maul", "Fist", "Riot", "Battle Axe", "GunBlade", "Spray",
            "Daggers", "Slingshot", "Jumppad", "TripMine", "Warpstone",
            "Arch Katana", "Crystal Katana", "Keytira", "Voxtrot"
        };
        int hit = 0, total = 0;
        for (const char* p : probe) {
            int i = iconFor(p);
            ++total;
            if (i >= 0) ++hit;
            printf("  %-16s -> %-16s (%s)\n", p,
                i >= 0 ? g_icons[i].weapon.c_str() : "(kein Bild)",
                i >= 0 ? g_icons[i].display.c_str() : "-");
        }
        printf("[icons] %d/%d Probe-Namen zugeordnet\n", hit, total);
        return 0;
    }

    // --panel: Panel mit erfundenen Gegnern zeichnen und als BMP sichern,
    // damit das Layout ohne laufendes Spiel pruefbar ist.
    if (panelTest) {
        initOverlay(GetModuleHandleW(nullptr));
        loadIcons();
        clearFrame();

        Cam cam{};
        cam.ok = true;
        cam.pos = Vec3{ 0.0f, 5.0f, 0.0f };

        struct Fake { const char* name; float d; bool block; std::vector<const char*> tools; };
        std::vector<Fake> fakes = {
            { "Programm_11",   12.0f, false, { "Katana", "Handgun" } },
            { "Denno4817",     34.0f, true,  { "Arch Katana", "AK-47", "Grenade" } },
            { "cool463833",    58.0f, false, { "Scythe", "Revolver" } },
            { "xqzz",          91.0f, false, { "Bow", "Uzi", "Medkit", "WarHorn" } },
            { "Nyx_",         140.0f, true,  { "Katana" } },
            { "badbunny",     183.0f, false, { "Sniper", "Daggers" } },
        };

        std::vector<PlayerInfo> players;
        g_inv.clear();
        for (size_t i = 0; i < fakes.size(); ++i) {
            PlayerInfo p;
            p.inst = 0x1000 + i;
            p.name = fakes[i].name;
            p.valid = true;
            p.health = 150.0f;
            p.headPos = Vec3{ fakes[i].d * 0.3f, 5.0f, fakes[i].d };
            p.rootPos = Vec3{ p.headPos.x, 2.0f, p.headPos.z };
            players.push_back(p);

            InvEntry e;
            e.inst = p.inst;
            e.block = fakes[i].block;
            for (const char* t : fakes[i].tools) e.items.push_back(makeInvItem(t, true));
            g_inv.push_back(e);
        }
        g_aimTarget = players[1].inst;
        g_toolCount = 0;
        for (const InvEntry& e : g_inv) g_toolCount += (int)e.items.size();

        drawPanel(players, cam);

        std::string out = exeDir() + "\\panel_test.bmp";
        if (saveSurfaceBmp(out.c_str())) printf("[panel] %s\n", out.c_str());
        else printf("[panel] Speichern fehlgeschlagen\n");
        return 0;
    }

    std::string iniPath = exeDir() + "offsets.ini";
    loadOffsets(iniPath.c_str());

    std::wstring chosen;
    if (!mem::attachRoblox(forcedPid, chosen)) { system("pause"); return 1; }

    if (!mem::moduleInfo(chosen.c_str(), mem::base, mem::modSize)) {
        printf("[!] Module-Basis von %ls nicht gefunden\n", chosen.c_str());
        system("pause");
        return 1;
    }
    printf("[+] base 0x%llx  size 0x%llx\n",
        (unsigned long long)mem::base, (unsigned long long)mem::modSize);

    if (dumpAddr) {
        derive::dumpObject(dumpAddr);
        return 0;
    }
    if (findStr) {
        derive::findHeapString(findStr);
        return 0;
    }
    if (locateStr) {
        derive::locateByName(locateStr);
        return 0;
    }
    if (scanAddr && scanLen) {
        derive::scanObjects(scanAddr, scanLen);
        return 0;
    }
    if (findPtr) {
        derive::findPointer(findPtr);
        return 0;
    }
    if (hexAddr && hexLen) {
        derive::hexDump(hexAddr, hexLen);
        return 0;
    }
    // --inv: zeigt, was wirklich am Charakter haengt (Waffe? Klasse? Name?).
    if (invTest) {
        uintptr_t dm = rb::dataModel();
        resolveServices(dm);
        std::vector<PlayerInfo> players = getCharacters();
        if (players.empty()) players = getPlayers(g_pl);

        printf("[inv] dm=0x%llx ws=0x%llx pl=0x%llx  %zu Spieler\n",
            (unsigned long long)dm, (unsigned long long)g_ws,
            (unsigned long long)g_pl, players.size());

        for (const PlayerInfo& p : players) {
            if (!p.valid) continue;
            printf("- %-20s inst=0x%llx char=0x%llx\n", p.name.c_str(),
                (unsigned long long)p.inst, (unsigned long long)p.character);
            if (!p.character) continue;
            dumpInvNode(p.character, 0);

            uintptr_t bp = rb::findChild(p.inst, "Backpack");
            if (mem::plausiblePtr(bp)) {
                printf("   [Backpack]\n");
                dumpInvNode(bp, 1);
            }
        }

        // Genau das, was das Panel anzeigen wuerde.
        g_invStamp = 0;
        refreshInventory(players);
        printf("\n[panel] was gezeichnet wird:\n");
        for (const InvEntry& e : g_inv) {
            printf("  %-20s", "inst");
            printf("%llu ->", (unsigned long long)e.inst);
            if (e.items.empty()) printf("  (leer)%s\n", e.block ? "  BLOCK" : "");
            else {
                for (const InvItem& it : e.items)
                    printf("  %s[%s]", it.label.c_str(), it.name.c_str());
                printf("%s\n", e.block ? "  BLOCK" : "");
            }
        }
        return 0;
    }

    if (boundsTest) {
        int dx, dy2, dw, dh;        desktopBounds(dx, dy2, dw, dh);
        Viewport gv = gameWindowRect();
        printf("[bounds] Desktop  x=%d y=%d w=%d h=%d\n", dx, dy2, dw, dh);
        printf("[bounds] Spiel    x=%d y=%d w=%d h=%d  hwnd=0x%llx\n",
            gv.x, gv.y, gv.w, gv.h, (unsigned long long)g_gameHwnd);
        printf("[bounds] uiScale  = %d  (Font %d/%d)\n", g_uiScale, 26 * g_uiScale, 20 * g_uiScale);
        return 0;
    }
    if (aimTest) {
        uintptr_t dm = rb::dataModel();
        uintptr_t ws = dm && off.DataModelWorkspace
            ? mem::read<uintptr_t>(dm + off.DataModelWorkspace) : 0;
        uintptr_t camPtr = ws && off.WorkspaceCamera
            ? mem::read<uintptr_t>(ws + off.WorkspaceCamera) : 0;
        Cam cam = readCamera(camPtr);
        if (!cam.ok) { printf("[aim] Kamera nicht lesbar\n"); return 1; }

        gameWindowRect();                       // setzt g_gameHwnd
        printf("[aim] Fenster 0x%llx  fokus=%d\n",
            (unsigned long long)g_gameHwnd, (int)(GetForegroundWindow() == g_gameHwnd));
        if (g_gameHwnd) { SetForegroundWindow(g_gameHwnd); Sleep(150); }
        printf("[aim] fokus jetzt=%d\n", (int)(GetForegroundWindow() == g_gameHwnd));

        float y0 = camYaw(cam), p0 = camPitch(cam);
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dx = 100;
        in.mi.dy = 100;
        in.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &in, sizeof(in));
        Sleep(250);

        Cam c2 = readCamera(camPtr);
        float dy = wrapDeg(camYaw(c2) - y0);
        float dp = camPitch(c2) - p0;
        printf("[aim] yaw %.3f -> %.3f  (d=%.3f)   pitch %.3f -> %.3f  (d=%.3f)\n",
            y0, camYaw(c2), dy, p0, camPitch(c2), dp);
        if (fabsf(dy) > 0.01f && fabsf(dp) > 0.01f)
            printf("[aim] GAIN yaw=%.2f  pitch=%.2f  Counts/Grad\n",
                100.0f / dy, 100.0f / dp);
        else
            printf("[aim] keine Drehung — Input kommt nicht im Spiel an\n");
        return 0;
    }
    if (wallTest) {
        uintptr_t dm = rb::dataModel();
        uintptr_t ws = dm && off.DataModelWorkspace
            ? mem::read<uintptr_t>(dm + off.DataModelWorkspace) : 0;
        refreshWallParts(ws, true);
        printf("[wall] Teile=%zu  (budget %zu)\n", g_wallParts.size(), g_wallBudgetUsed);
        uintptr_t camPtr = ws && off.WorkspaceCamera
            ? mem::read<uintptr_t>(ws + off.WorkspaceCamera) : 0;
        Cam cam = readCamera(camPtr);
        printf("[wall] Kamera ok=%d pos=(%.1f %.1f %.1f)\n",
            (int)cam.ok, cam.pos.x, cam.pos.y, cam.pos.z);

        std::vector<std::pair<float, size_t>> closest;
        closest.reserve(g_wallParts.size());
        for (size_t i = 0; i < g_wallParts.size(); ++i)
            closest.push_back({ (g_wallParts[i].pos - cam.pos).len2(), i });
        std::sort(closest.begin(), closest.end());
        for (size_t k = 0; k < closest.size() && k < 12; ++k) {
            const WallPart& w = g_wallParts[closest[k].second];
            printf("   nah %-14s d=%7.1f size=(%.1f %.1f %.1f) pos=(%.1f %.1f %.1f)\n",
                w.cls.c_str(), sqrtf(closest[k].first),
                w.half.x * 2, w.half.y * 2, w.half.z * 2,
                w.pos.x, w.pos.y, w.pos.z);
        }

        uintptr_t pl = rb::findChild(dm, "Players");
        auto players = getPlayers(pl);
        for (auto& p : players) {
            if (!p.valid) continue;
            printf("   %-16s d=%6.1f  %s\n", p.name.c_str(),
                sqrtf((p.headPos - cam.pos).len2()),
                wallBlocks(cam.pos, p.headPos) ? "BLOCKED" : "clear");
        }
        return 0;
    }

    bool needDerive = forceDerive || !off.loaded;
    if (!needDerive && off.autoDerive && !derive::validate()) {
        printf("[*] offsets.ini passt nicht mehr zum Client — leite neu ab\n");
        needDerive = true;
    }

    if (needDerive) {
        if (!off.autoDerive && !forceDerive) {
            printf("[!] AutoDerive ist aus und offsets.ini ist unvollstaendig.\n");
            printf("    Entweder AutoDerive 1 setzen oder --rederive nutzen.\n");
            system("pause");
            return 1;
        }
        if (derive::run()) {
            saveOffsets(iniPath.c_str());
            printf("[+] offsets.ini aktualisiert\n");
        } else {
            printf("[!] Ableitung fehlgeschlagen.\n");
            if (!off.loaded) { system("pause"); return 1; }
        }
    } else {
        printf("[+] offsets.ini passt zum Client\n");
    }

    if (dry) {
        diagnose();
        return 0;
    }

    initOverlay(GetModuleHandleW(nullptr));
    loadIcons();

    MSG msg{};
    while (g_run) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_run = false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_run) break;
        tick();
        Sleep(1);
    }
    return 0;
}
