# rivals-ext

Externer ESP + Aimbot fuer Roblox **Rivals**. Liest nur (`PROCESS_VM_READ`),
schreibt nichts in den Client. Overlay ist ein click-through GDI-Layer,
Aimbot nutzt `SendInput`.

## Build

```
build.bat
```

MSVC x64, keine externen Abhaengigkeiten.

## Start

```
rivals-ext.exe
```

Attach geht automatisch auf den **Game-Client** (`RobloxPlayerBeta.exe` mit
Fensterklasse `WINDOWSCLIENT`), nicht auf Launcher, Studio oder CrashHandler.
Bei mehreren Kandidaten gewinnt der Prozess mit Spiel-Fenster.

Optionen:

| Flag | Wirkung |
|---|---|
| `--pid <n>` | festen Prozess nehmen |
| `--dry` | nur attachen + Diagnose ausgeben, kein Overlay |
| `--rederive` | Offsets neu ableiten und `offsets.ini` schreiben |
| `--dump <addr>` | Objekt dumpen (Strings, Vector-Kandidaten) |
| `--hex <addr> <len>` | Speicher als Hexdump |
| `--findheap <text>` | Heap nach std::string durchsuchen |
| `--findptr <addr>` | Heap nach Zeiger auf Adresse durchsuchen |

## Hotkeys

| Taste | Funktion |
|---|---|
| `F1` | ESP an/aus |
| `F2` | Aimbot an/aus (nur waehrend RMB gehalten) |
| `F3` | Team-Filter an/aus |
| `F5` / `F6` | FOV-Radius +/− |
| `F7` | Smoothness durchschalten |
| `F8` | Namen an/aus |
| `DEL` | beenden |

## Offsets — Client 0.749.0.7491426

Identity `version-a6be0dc9d0dd480e`. Quelle: Dump fuer genau diesen Build.
Alle Werte in `offsets.ini`, `AutoDerive 0`.

| Feld | Wert | Bedeutung |
|---|---|---|
| `FakeDataModel` | `0x8F64F10` | RVA des statischen DataModel-Zeigers |
| `RealDataModel` | `0x1F8` | Feld im FakeDataModel |
| `DataModelWorkspace` | `0x168` | DataModel -> Workspace |
| `InstanceName` | `0x68` | Instance -> NameContainer (Zeiger) |
| `NameStringOffset` | `0x0` | NameContainer -> std::string |
| `InstanceChildren` | `0x70` | children begin, end bei `+0x8` |
| `InstanceChildrenStride` | `16` | Eintraege sind `{Instance*, control}` |
| `InstanceParent` | `0x60` | Instance -> Parent |
| `InstanceClassDescriptor` | `0x18` | Instance -> ClassDescriptor |
| `InstanceClassName` | `0x8` | ClassDescriptor -> char* |
| `PlayerCharacter` | `0x2C0` | Player -> Character (oft 0, siehe unten) |
| `PlayerTeam` | `0x300` | Player -> Team |
| `PlayerDisplayName` | `0x120` | Player -> DisplayName |
| `PlayersLocalPlayer` | `0x118` | Players -> LocalPlayer |
| `HumanoidHealth` | `0x184` | float, 100 = voll |
| `HumanoidRootPart` | `0x5C0` | Humanoid -> HumanoidRootPart |
| `BasePartPrimitive` | `0x178` | BasePart -> Primitive |
| `PrimitivePosition` | `0xD4` | Primitive -> Vector3 |
| `WorkspaceCamera` | `0x4A8` | Workspace -> CurrentCamera |
| `CameraCFrame` | `0xC0` | Rotation 9 floats, Position ab `0xE4` |
| `CameraFOV` | `0x128` | float in **Radiant** (1.2217 = 70°) |

### Zwei Eigenheiten dieses Builds

1. **Name ist kein inline `std::string`.** `Instance+0x68` ist ein Zeiger auf
   ein Objekt, dessen String bei `+0x0` liegt. Der Reader probiert `+0x0`,
   `+0x8`, `+0x10` und faellt auf inline zurueck.

2. **Rivals haengt Charaktere unter `Workspace.CharacterRoot`.** Der Ordner
   enthaelt Models mit `Humanoid`, `Head`, `HumanoidRootPart`. `Player.Character`
   ist dort oft `0`, deshalb liest der Cheat die Charaktere direkt aus
   `CharacterRoot` und nimmt den Kopf am naechsten zur Kamera als LocalPlayer.

### Nach einem Roblox-Update

Offsets aendern sich mit jedem Build. Dann:

```
rivals-ext.exe --rederive
```

Falls die Ableitung scheitert: neuen Dump fuer die exakte Version holen
(`https://rbxoffsets.com/api/v1/windows/offsets/<version-hash>/final/offsets.json`),
Werte in `offsets.ini` eintragen. Der Name-Hash steht im Pfad unter
`%LOCALAPPDATA%\Roblox\Versions\`.

## Was der Cheat liest

- `DataModel` -> `Workspace`, `Players`
- `Players+0x118` -> LocalPlayer
- `Workspace.CharacterRoot` -> alle Charaktere
- pro Charakter: `Humanoid`, `Head`, `HumanoidRootPart`, Health
- `Workspace+0x4A8` -> Camera, CFrame + FOV

## Grenzen

- Rein lesend. Kein Schreiben in den Client, kein Inject, kein Hook.
- Hyperion/Byfron blockt `OpenProcess` in manchen Builds. Aktuell (749) nicht.
  Wenn `OpenProcess` mit Fehler 5 scheitert: Store-Version oder DMA.
- Der Aimbot bewegt den echten Cursor per `SendInput`. Raw-Input-Spiele
  sehen das als normale Mausbewegung.
