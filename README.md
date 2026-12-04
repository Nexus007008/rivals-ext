# rivals-ext

[![build](https://github.com/Nexus007008/rivals-ext/actions/workflows/build.yml/badge.svg)][ci]
[![license](https://img.shields.io/github/license/Nexus007008/rivals-ext)](LICENSE)
[![platform](https://img.shields.io/badge/platform-Windows%20x64-0078D6)][repo]
[![last commit](https://img.shields.io/github/last-commit/Nexus007008/rivals-ext)][repo]

External **ESP**, **aimbot** and **triggerbot** with a **weapon HUD** for Roblox
*RIVALS* — written in C++17, no injection, no hooks, no DLL.

**Repo:** <https://github.com/Nexus007008/rivals-ext> ·
**Releases:** <https://github.com/Nexus007008/rivals-ext/releases> ·
**Issues:** <https://github.com/Nexus007008/rivals-ext/issues>

⚠️ IMPORTANT NOTICE

TRIGGERBOT NOT WORKING IN v0.1.0

The Triggerbot is currently NOT FUNCTIONAL in version v0.1.0.

This issue is known and will be addressed in a future update.

⸻

🎒 INVENTORY DISPLAY

The Inventory Display feature is currently NOT AVAILABLE in v0.1.0.

## Project Statistics

<div align="center">

![Downloads](https://img.shields.io/github/downloads/Nexus007008/rivals-ext/total?style=for-the-badge&logo=github&label=Downloads)

![Latest Release](https://img.shields.io/github/v/release/Nexus007008/rivals-ext?style=for-the-badge&logo=github&label=Latest%20Release)

![Release Date](https://img.shields.io/github/release-date/Nexus007008/rivals-ext?style=for-the-badge&logo=github&label=Last%20Release)

![Stars](https://img.shields.io/github/stars/Nexus007008/rivals-ext?style=for-the-badge&logo=github&label=Stars)

![Project Views](https://komarev.com/ghpvc/?username=Nexus007008-rivals-ext&label=Project%20Views&color=blue&style=for-the-badge)

[![All Releases](https://img.shields.io/badge/View-All%20Releases-blue?style=for-the-badge&logo=github)](https://github.com/Nexus007008/rivals-ext/releases)

</div>

---

The whole thing is a single process that opens the Roblox client with
`PROCESS_VM_READ`, reads the scene graph, and paints a click-through GDI
overlay on top of the game. Aim and trigger go out as real mouse input
(`SendInput`), so the game sees ordinary mouse movement.

![HUD preview](docs/panel.png)

---

## ⚠️ Read this first

This is a **game cheat**. Using it on an account you care about will get that
account banned, and it violates the Roblox Terms of Use. It is published for
learning about external memory reading, render-less overlays and input
injection — the same techniques used by anti-cheat researchers.

* No warranty. If it breaks, it breaks.
* Nothing here bypasses Hyperion/Byfrox kernel protection — it just reads
  memory of a non-protected build.
* You are responsible for where you run it. Prefer a private server or a
  throwaway account.

---

## Features

| | |
|---|---|
| **ESP** | Box, head marker, name, distance, health bar (150 HP scale), team colours |
| **Aimbot** | Head only, nearest player by 3D distance inside the FOV circle, screen-space correction, hard-capped so it never spins |
| **Triggerbot** | RMB only, line-of-sight test against real primitives, refuses to fire into a katana parry/block |
| **Weapon HUD** | 8 nearest players, up to 4 weapons each — icon + **base weapon name** (Katana, Assault Rifle, Sniper …) + distance, `BLOCK` in red |
| **Join handling** | Re-links workspace, players, camera and wall cache when the `DataModel` changes (lobby → match → map change) |
| **Diagnostics** | Live readouts for aim response, LOS blocker, click counter; offline `--icons` / `--panel` / `--inv` modes |
| **Zero deps** | Only `user32`, `gdi32`, `psapi`, `advapi32`, `shell32` |

---

## Requirements

* Windows 10 / 11 x64
* Roblox client — developed and tested against **0.749.0.7491426**
  (`version-a6be0dc9d0dd480e`)
* To build: MSVC 2019/2022 (Build Tools are enough), C++17
* Only to regenerate the icons: Python 3.10+ with `Pillow` and `numpy`

The built binary needs the VC++ 2015–2022 x64 runtime, which ships with Roblox
anyway.

---

## Quick start

### Get the binary

Prebuilt x64 build with the icon folder attached:
**<https://github.com/Nexus007008/rivals-ext/releases/latest>**

Unpack the zip, keep `rivals-ext.exe`, `offsets.ini` and `icons/` together,
then jump to *Run*.

### Build from source

```
git clone https://github.com/Nexus007008/rivals-ext.git
cd rivals-ext
build.bat
```

`build.bat` finds `vcvars64.bat` through `vswhere` even when you are not in a
Developer prompt. Output is `rivals-ext.exe` next to `icons/`.

### Run

Start Roblox, join a RIVALS match, then:

```
rivals-ext.exe
```
📦 Required Files – Release v0.1.0

The following files and folders are required for the application to work correctly:

Required

* rivals-ext.exe – Main application executable
* offsets.ini – Required offsets configuration
* icons/ – Inventory icon files
* index.txt – Inventory item index
* alias.txt – Item alias definitions
* All .bmp files – Required image assets

Optional

* Start.bat – Convenient startup script

Not Required

* README.txt – Documentation only

Important: Keep the required files in their original directory structure. Missing files may cause certain features to stop working.

The exe **re-launches itself elevated** via `ShellExecuteW(runas)` — Roblox runs
with a higher integrity level, and Windows silently drops injected input from a
lower one. Set `RIVALS_NOELEV=1` to skip that (console diagnostics only).

Hold **RMB** in game: aimbot follows the head, triggerbot fires.

### Hotkeys

| Key | Action |
|---|---|
| `F1` | ESP on/off |
| `F2` | Aimbot on/off (trigger keeps working, it is gated by RMB) |
| `F3` | Team filter on/off |
| `F4` | Triggerbot on/off |
| `F5` / `F6` | FOV radius +100 / −100 px (default 600) |
| `F8` | Cycle `PX/CNT` — pixels of error per mouse count (10 → 8 → 6 → 4 → 30 …) |
| `F10` | Click path: `SEND` (`SendInput`) ⇄ `MSG` (`PostMessage WM_LBUTTONDOWN/UP`) |
| `F11` | ESP names on/off |
| `DEL` | Quit |

### Overlay readout

```
rivals-ext
[READY]  F1 ESP  F2 Aim  F3 Team  F4 Trigger  F5/F6 FOV  F8 PX  F10 Klick  DEL quit
ESP:on  AIM:on  TEAM:on  TRIG:on  CAM:ok  TARGETS:7  TOOLS:11
FOV:600px  PX/CNT:10  MAX:30  SHOTS:12  CLK:12  SEND
TG:0.2deg  LOS:frei   AIM:ziel  WANT:41
MOV:+2.10deg (cnt 18)  FG:ja
```

* `TOOLS` — weapons read across all visible enemies
* `WANT` — frames where every trigger condition was true
* `MOV` — how far the camera actually turned 30 ms after our last mouse
  injection. `MOV:0.00` with `cnt > 0` means the input is being swallowed
  (UAC not accepted, or Roblox runs at a higher integrity level)
* `FG` — game window has foreground focus

---

## CLI reference

| Flag | Meaning |
|---|---|
| `--pid <n>` | Attach to a specific process instead of auto-detecting |
| `--dry` | Attach + print the scan report, no overlay |
| `--rederive` | Re-derive offsets for the current client build and rewrite `offsets.ini` |
| `--icons` | Load `icons/` and print how the weapon names resolve, then exit |
| `--panel` | Render the inventory HUD with fake players into `panel_test.bmp`, then exit |
| `--inv` | Dump what really hangs off each character + what the HUD would draw |
| `--wall` | Collect wall primitives and print the count |
| `--bounds` | Print desktop / game window / overlay geometry |
| `--aimtest` | Send a test mouse delta and measure the camera response |
| `--dump <addr>` | Dump an object (strings, vector candidates) |
| `--hex <addr> <len>` | Hexdump a memory range |
| `--findheap <text>` | Search the heap for a `std::string` |
| `--findptr <addr>` | Search the heap for a pointer to an address |
| `--locate <name>` | Find an instance by name and print its address |
| `--scan <addr> <len>` | Scan a range for instance-like objects |

---

## How it works

### Attach

`attachRoblox()` enumerates processes, scores them (`RobloxPlayerBeta.exe` with a
`WINDOWSCLIENT` window wins) and opens the handle with `PROCESS_VM_READ` only.
Launcher, Studio and the crash handler are filtered out by name.

### Scene graph

The `DataModel` is reached through the static `FakeDataModel` pointer, but that
one points at an empty UI copy in the retail client, so a second chain is used
as well: `base + VisualEnginePointer` → `VisualEngine + VisualEngineLighting` →
`Lighting + Parent` = the live `DataModel`. The candidate with the most children
wins.

From there: `DataModel → Workspace, Players`, `Workspace → CurrentCamera`,
`Players → LocalPlayer`, and the characters are read out of
`Workspace.CharacterRoot` (RIVALS keeps them there, and `Player.Character` is
often null).

### Rendering

A layered, topmost, `WS_EX_TRANSPARENT | WS_EX_NOACTIVATE` window spanning the
virtual desktop ∪ the game window. Content is drawn into a memory DC and
blitted; pure black is the colour key, so everything transparent stays
click-through. No ImGui, no D3D hook.

World → screen is a plain view/projection multiply using the camera CFrame and
FOV (radians at `CameraFOV`).

### Aimbot

1. Pick the nearest valid enemy *inside* the FOV circle (screen-space radius in
   pixels), with 10 % hysteresis so the target does not flicker.
2. Project the head to the screen, take the pixel delta to the crosshair.
3. `counts = clamp(delta * 0.9 / PX_PER_COUNT, ±30)` with a 2 px dead zone and a
   fractional accumulator, then `SendInput(MOUSEEVENTF_MOVE)`.

No angle math for the correction, no calibration state: the screen is the
feedback loop, so it self-corrects every frame and stays snappy.

### Triggerbot

Only while RMB is held. Fires when **all** of these hold:

* angle between crosshair and head < 1.5°
* line of sight clear — slab test of the camera→head segment against the real
  part primitives (rotation matrix + half extents at `PrimitiveRotation` /
  `PrimitiveSize`); parts thinner than 0.25 studs and hits closer than 2 studs
  to the camera are ignored (own weapon, decorations)
* distance < 500 studs
* the target is **not** holding a block/parry (katana right click)

Cooldown 110 ms, click held 22 ms. `F10` switches between hardware clicks and
window messages for clients that ignore injected input.

### Weapon HUD

`refreshInventory()` runs every 500 ms and reads, per player:

1. `Tool`/`HopperBin` children of the character (equipped weapon)
2. `Tool`/`HopperBin` children of `Player.Backpack` (rest of the loadout)
3. as a fallback, any child whose name matches a weapon name **exactly**

Names are normalised (`a-z0-9`) and resolved against `icons/index.txt`
(exact → alias → single word). The HUD shows the **weapon**, not the skin: two
skins of the same gun collapse into one line. Empty inventory stays empty —
there is no guessing from substrings.

---

## Offsets

Everything lives in `offsets.ini`. `AutoDerive 0` means "use these values, no
scanning at startup".

| Field | 0.749 | Meaning |
|---|---|---|
| `FakeDataModel` | `0x8F64F10` | RVA of the static DataModel pointer |
| `RealDataModel` | `0x1F8` | field inside FakeDataModel |
| `DataModelWorkspace` | `0x168` | DataModel → Workspace |
| `VisualEnginePointer` | `0x8A07518` | RVA of the VisualEngine pointer |
| `VisualEngineLighting` | `0xC68` | VisualEngine → Lighting |
| `InstanceName` | `0x68` | Instance → name container (pointer) |
| `NameStringOffset` | `0x0` | container → `std::string` |
| `InstanceChildren` | `0x70` | children begin (end at `+0x8`) |
| `InstanceChildrenStride` | `16` | entries are `{Instance*, control}` |
| `InstanceParent` | `0x60` | Instance → Parent |
| `InstanceClassDescriptor` | `0x18` | Instance → ClassDescriptor |
| `InstanceClassName` | `0x8` | ClassDescriptor → `char*` |
| `PlayerCharacter` | `0x2C0` | Player → Character (often null in RIVALS) |
| `PlayerTeam` | `0x300` | Player → Team |
| `PlayerDisplayName` | `0x120` | Player → DisplayName |
| `PlayersLocalPlayer` | `0x118` | Players → LocalPlayer |
| `HumanoidHealth` | `0x184` | float |
| `HumanoidRootPart` | `0x5C0` | Humanoid → HumanoidRootPart |
| `BasePartPrimitive` | `0x178` | BasePart → Primitive |
| `PrimitivePosition` | `0xD4` | Primitive → Vector3 |
| `PrimitiveRotation` | `0xB0` | Primitive → 9 floats |
| `PrimitiveSize` | `0x1C4` | Primitive → half extents |
| `PrimitiveFlags` | `0x1BE` | byte, `CanQuery = 0x20` |
| `WorkspaceCamera` | `0x4A8` | Workspace → CurrentCamera |
| `CameraCFrame` | `0xC0` | rotation 9 floats, position at `+0xE4` |
| `CameraFOV` | `0x128` | float, **radians** (1.2217 = 70°) |

Two quirks worth knowing:

1. **The name is not an inline `std::string`.** `Instance+0x68` points at a
   container whose string sits at `+0x0`; the reader tries `+0x0`, `+0x8`,
   `+0x10` and falls back to inline.
2. **RIVALS puts characters under `Workspace.CharacterRoot`**, and
   `Player.Character` is frequently null — the cheat reads characters from there
   and identifies the local player by the head nearest to the camera.

After a Roblox update:

```
rivals-ext.exe --rederive
```

If that fails, fetch a dump for the exact version
(`https://rbxoffsets.com/api/v1/windows/offsets/<version-hash>/final/offsets.json`,
hash from `%LOCALAPPDATA%\Roblox\Versions\`) and paste the values into
`offsets.ini`. `dump749/offsets.json` is the reference dump this table came
from.

---

## Weapon icons

The HUD ships **55 base weapons** taken from the RIVALS wiki
(`https://robloxrivals.fandom.com/wiki/Weapons`) — names and artwork.

```
icons/index.txt   key <TAB> display <TAB> file <TAB> weapon <TAB> category
icons/alias.txt   alias <TAB> key        (AK → Assault Rifle, Exo → Exogun …)
icons/*.bmp       128x128, 24-bit, composited on the HUD background (10,10,10)
```

Each icon is trimmed to its alpha bounding box, rotated so every weapon stands
at the same angle (−38°, business end up-right), fitted into a 128 px square and
written as a plain BMP — so the overlay only needs `BitBlt`, no GDI+ and no
alpha channel.

| Script | Purpose |
|---|---|
| `tools/fetch_wiki.py` | Download the 55 weapon renders once, build `icons/` (uses `art_wiki/raw` as cache, no network afterwards) |
| `tools/fetch_icons.py` | Legacy: skin previews from `AbegAshford/fleasion-rivals-configs`; also holds the shared image normaliser |
| `tools/verify_icons.py` | Checks angle, tip direction and framing of every generated BMP |
| `tools/panel_preview.py` | Crops the HUD out of `panel_test.bmp`, renders `docs/icons.png` |
| `tools/check_panel.py` | Asserts every icon cell and every label in the HUD preview is filled |

`rivals-ext.exe --icons` prints the resolved weapon for a list of probe names;
`rivals-ext.exe --panel` renders the HUD without a running game.

![All 55 weapons](docs/icons.png)

---

## Project layout

```
rivals-ext/
├─ main.cpp              entry point, CLI flags, elevation, overlay loop
├─ src/
│  ├─ common.hpp         memory reader, process/module helpers, Vec2/Vec3
│  ├─ roblox.hpp         DataModel discovery, instances, camera, players
│  ├─ offsets.hpp        Offset struct + offsets.ini parser
│  ├─ derive.hpp         re-derivation / scanning diagnostics
│  ├─ wallcheck.hpp      primitive read, wall collection, OBB slab test
│  ├─ overlay.hpp        layered window, double buffer, drawing primitives
│  ├─ icons.hpp          icon index/alias loading + weapon name resolution
│  └─ cheat.hpp          config, aim, trigger, ESP, HUD, tick
├─ tools/                icon pipeline (Python)
├─ icons/                runtime weapon images + index/alias
├─ dump749/              reference offset dump for 0.749.0.7491426
├─ docs/                 screenshots used in this README
├─ offsets.ini           live offsets (edit or --rederive)
└─ build.bat             MSVC build
```

---

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `MOV:0.00` while `cnt > 0` | Mouse input is dropped — accept the UAC prompt, or Roblox runs with higher integrity |
| `FG:NEIN` | Game window lost focus, click into the game once |
| `TARGETS:0` after joining | Wait 2 s (auto re-link), otherwise rejoin |
| `LOS:BLOCK <part>@12m` | That part blocks the shot; if it is decoration, report the class name |
| `CLK` counts up, no shot in game | Press `F10` (switch to `MSG` mode) |
| HUD without images | `icons\` must sit next to the exe (`index.txt` + BMPs); check with `--icons` |
| Status shows `NO OFFSETS` | Roblox updated — run `--rederive` |
| `OpenProcess` fails (error 5) | Hyperion/Byfron active in this build, or no admin rights |

Known limitations:

* Offsets are pinned to one client build; every Roblox update needs a re-derive.
* No re-attach: after a Roblox restart, restart the overlay too.
* The HUD reads `Tool` instances; a hub with an empty loadout deliberately shows
  nothing.
* The trigger only fires through injected input, which needs equal or higher
  integrity level than the client.

---

## Contributing

Issues and PRs are welcome — especially new offset sets for other client builds,
icon fixes and cleaner detection of the weapon container in other RIVALS modes.
Please keep the code style (C++17, no exceptions, no new third-party libs) and
run `rivals-ext.exe --icons` + `--panel` before opening a PR.

* Issues: <https://github.com/Nexus007008/rivals-ext/issues>
* Pull requests: <https://github.com/Nexus007008/rivals-ext/pulls>
* Clone: `git clone https://github.com/Nexus007008/rivals-ext.git`

## Credits

* Weapon names/artwork: [RIVALS Wiki](https://robloxrivals.fandom.com/wiki/Weapons)
* Skin previews (legacy pipeline): [AbegAshford/fleasion-rivals-configs](https://github.com/AbegAshford/fleasion-rivals-configs)
* Offset dumps: `rbxoffsets.com`

## License

MIT — see [LICENSE](LICENSE).

[repo]: https://github.com/Nexus007008/rivals-ext
[ci]: https://github.com/Nexus007008/rivals-ext/actions/workflows/build.yml
[releases]: https://github.com/Nexus007008/rivals-ext/releases
