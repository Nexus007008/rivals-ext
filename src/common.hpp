#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cwctype>
#include <string>
#include <vector>
#include <utility>
#include <fstream>
#include <sstream>
#include <algorithm>

#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

struct Vec2 { float x = 0, y = 0; };
struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    float len2() const { return x * x + y * y + z * z; }
};

namespace mem {
    inline HANDLE    h = nullptr;
    inline DWORD     pid = 0;
    inline uintptr_t base = 0;
    inline size_t    modSize = 0;

    inline bool plausiblePtr(uintptr_t p) {
        return p > 0x10000 && p < 0x00007FFFFFFFFFFFULL;
    }
    inline bool inModule(uintptr_t p) {
        return p >= base && p < base + modSize;
    }
    inline bool readable(uintptr_t addr, size_t n) {
        if (!h || !addr || !n) return false;
        uintptr_t cur = addr, end = addr + n;
        while (cur < end) {
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQueryEx(h, (LPCVOID)cur, &mbi, sizeof(mbi))) return false;
            if (mbi.State != MEM_COMMIT) return false;
            DWORD pr = mbi.Protect;
            if (pr & (PAGE_NOACCESS | PAGE_GUARD)) return false;
            uintptr_t re = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
            if (re <= cur) return false;
            cur = re;
        }
        return true;
    }
    template <class T> inline T read(uintptr_t addr) {
        T v{};
        if (!h || !addr) return v;
        SIZE_T got = 0;
        if (!ReadProcessMemory(h, (LPCVOID)addr, &v, sizeof(T), &got) || got != sizeof(T)) return T{};
        return v;
    }
    inline bool readBuf(uintptr_t addr, void* out, size_t n) {
        if (!h || !addr || !n) return false;
        SIZE_T got = 0;
        return ReadProcessMemory(h, (LPCVOID)addr, out, n, &got) && got == n;
    }
    // MSVC std::string: inline buffer[16], size @0x10, capacity @0x18
    inline std::string readStdString(uintptr_t addr, size_t maxLen = 96) {
        if (!addr) return {};
        size_t size = read<size_t>(addr + 0x10);
        if (!size || size > maxLen) return {};
        if (size < 16) {
            char buf[16]{};
            if (!readBuf(addr, buf, size)) return {};
            return std::string(buf, size);
        }
        uintptr_t data = read<uintptr_t>(addr);
        if (!plausiblePtr(data)) return {};
        std::string s(size, '\0');
        if (!readBuf(data, s.data(), size)) return {};
        return s;
    }

    struct Section { uintptr_t addr = 0; size_t size = 0; DWORD protect = 0; };
    inline std::vector<Section> writableSections() {
        std::vector<Section> out;
        if (!h || !base || !modSize) return out;
        uintptr_t cur = base, end = base + modSize;
        while (cur < end) {
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQueryEx(h, (LPCVOID)cur, &mbi, sizeof(mbi))) break;
            uintptr_t a = (uintptr_t)mbi.BaseAddress;
            size_t s = mbi.RegionSize;
            if (mbi.State == MEM_COMMIT) {
                DWORD p = mbi.Protect;
                if (p & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))
                    out.push_back({ a, s, p });
            }
            if (a + s <= cur) break;
            cur = a + s;
        }
        return out;
    }

    struct ProcInfo { DWORD pid = 0; std::wstring name; };
    inline std::vector<ProcInfo> listProcesses() {
        std::vector<ProcInfo> out;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return out;
        PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do { out.push_back({ pe.th32ProcessID, pe.szExeFile }); } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
        return out;
    }

    inline bool moduleInfo(const wchar_t* name, uintptr_t& outBase, size_t& outSize) {
        HMODULE mods[1024]; DWORD need = 0;
        if (!EnumProcessModulesEx(h, mods, sizeof(mods), &need, LIST_MODULES_ALL)) return false;
        for (unsigned i = 0; i < need / sizeof(HMODULE); ++i) {
            wchar_t n[MAX_PATH]{};
            if (!GetModuleBaseNameW(h, mods[i], n, MAX_PATH)) continue;
            if (_wcsicmp(n, name) != 0) continue;
            MODULEINFO mi{};
            if (!GetModuleInformation(h, mods[i], &mi, sizeof(mi))) return false;
            outBase = (uintptr_t)mi.lpBaseOfDll;
            outSize = mi.SizeOfImage;
            return true;
        }
        return false;
    }

    // --- window / process selection -------------------------------------
    struct WinFind { DWORD pid; bool found; };
    inline BOOL CALLBACK winEnum(HWND hwnd, LPARAM lp) {
        auto* wf = reinterpret_cast<WinFind*>(lp);
        DWORD p = 0;
        GetWindowThreadProcessId(hwnd, &p);
        if (p != wf->pid || !IsWindowVisible(hwnd)) return TRUE;
        wchar_t cls[128]{}, title[256]{};
        GetClassNameW(hwnd, cls, 128);
        GetWindowTextW(hwnd, title, 256);
        // WINDOWSCLIENT = Roblox game window (retail + store client)
        if (_wcsicmp(cls, L"WINDOWSCLIENT") == 0 || wcsstr(title, L"Roblox")) {
            wf->found = true;
            return FALSE;
        }
        return TRUE;
    }
    inline bool hasGameWindow(DWORD p) {
        WinFind wf{ p, false };
        EnumWindows(winEnum, (LPARAM)&wf);
        return wf.found;
    }

    // Attaches to the Roblox GAME CLIENT, not to the launcher/bootstrapper
    // that also shows up as "Roblox" in the task manager.
    inline bool attachRoblox(DWORD forcedPid, std::wstring& chosen) {
        auto procs = listProcesses();
        struct Cand { DWORD pid; int score; std::wstring name; };
        std::vector<Cand> cands;

        printf("[*] Roblox-Prozesse:\n");
        for (auto& p : procs) {
            std::wstring low = p.name;
            for (auto& c : low) c = (wchar_t)std::towlower(c);
            bool rbx = low.find(L"roblox") != std::wstring::npos || low == L"windows10universal.exe";
            if (!rbx) continue;

            bool bad = low.find(L"studio") != std::wstring::npos
                    || low.find(L"launcher") != std::wstring::npos
                    || low.find(L"crash") != std::wstring::npos
                    || low.find(L"install") != std::wstring::npos
                    || low.find(L"unins") != std::wstring::npos;

            int score = -1;
            if (low == L"robloxplayerbeta.exe")      score = 100;  // retail game client
            else if (low == L"windows10universal.exe") score = 95;  // store game client
            else if (!bad)                            score = 40;   // unknown roblox exe

            bool win = hasGameWindow(p.pid);
            printf("    pid %-6lu  %-34ls %s%s\n", p.pid, p.name.c_str(),
                   win ? "[Spiel-Fenster] " : "", bad ? "(launcher/studio)" : "");
            if (score < 0) continue;
            if (win) score += 30;
            cands.push_back({ p.pid, score, p.name });
        }

        if (forcedPid) {
            auto it = std::find_if(procs.begin(), procs.end(),
                [&](const ProcInfo& p) { return p.pid == forcedPid; });
            if (it == procs.end()) { printf("[!] pid %lu nicht gefunden\n", forcedPid); return false; }
            pid = forcedPid;
            chosen = it->name;
        } else {
            if (cands.empty()) {
                printf("[!] Kein Roblox-Game-Client gefunden. Laeuft Rivals?\n");
                return false;
            }
            std::sort(cands.begin(), cands.end(),
                [](const Cand& a, const Cand& b) { return a.score > b.score; });
            pid = cands[0].pid;
            chosen = cands[0].name;
        }

        h = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid);
        if (!h) h = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) {
            printf("[!] OpenProcess(pid %lu) fehlgeschlagen, GetLastError=%lu\n", pid, GetLastError());
            printf("    -> Hyperion/Byfron blockt den Handle oder Admin-Rechte fehlen.\n");
            return false;
        }
        printf("[+] attach -> pid %lu  %ls\n", pid, chosen.c_str());
        return true;
    }
}
