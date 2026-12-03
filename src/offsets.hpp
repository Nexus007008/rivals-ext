#pragma once
#include "common.hpp"

// Alle Werte sind RVAs (relativ zu RobloxPlayerBeta.exe) oder Feld-Offsets
// innerhalb eines Objekts. Quelle: Dump fuer 0.749.0.7491426
// (version-a6be0dc9d0dd480e). Nach einem Update: rivals-ext.exe --rederive
struct Offsets {
    // --- DataModel ---
    uintptr_t FakeDataModel = 0;        // RVA des statischen Zeigers
    uintptr_t RealDataModel = 0;        // Feld in FakeDataModel -> echtes DataModel (0 = keins)
    uintptr_t DataModelWorkspace = 0;   // DataModel -> Workspace
    // Zweiter Weg zum DataModel: VisualEngine + Lighting + Parent.
    // Der FakeDataModel-Zeiger zeigt im laufenden Client auf ein leeres
    // UI-DataModel, deshalb ist das hier der primaere Fallback.
    uintptr_t VisualEnginePointer = 0;  // RVA des statischen Zeigers auf VisualEngine
    uintptr_t VisualEngineLighting = 0; // VisualEngine -> Lighting (Service)

    // --- Instance ---
    uintptr_t InstanceName = 0;         // Instance -> NameContainer
    uintptr_t NameStringOffset = 0;     // NameContainer -> std::string
    int       NameIsContainer = 1;      // 1 = Zeiger auf String-Objekt, 0 = inline
    uintptr_t InstanceChildren = 0;     // Instance -> children begin
    uintptr_t InstanceChildrenStride = 8;
    uintptr_t InstanceParent = 0;
    uintptr_t InstanceClassDescriptor = 0;
    uintptr_t InstanceClassName = 0;    // ClassDescriptor -> char* Name

    // --- Player ---
    uintptr_t PlayerCharacter = 0;      // Player -> Character Model
    uintptr_t PlayerTeam = 0;           // Player -> Team
    uintptr_t PlayerDisplayName = 0;    // Player -> DisplayName (std::string)
    uintptr_t PlayersLocalPlayer = 0;   // Players -> LocalPlayer

    // --- Humanoid ---
    uintptr_t HumanoidHealth = 0;
    uintptr_t HumanoidRootPart = 0;     // Humanoid -> HumanoidRootPart

    // --- BasePart / Primitive ---
    uintptr_t BasePartPrimitive = 0;
    uintptr_t PrimitivePosition = 0;
    uintptr_t PrimitiveRotation = 0;    // 9 floats, orthonormal (Wallcheck)
    uintptr_t PrimitiveSize = 0;        // 3 floats (Wallcheck)
    uintptr_t PrimitiveFlags = 0;       // Byte, CanQuery = 0x20
    uintptr_t BasePartTransparency = 0;

    // --- Camera ---
    uintptr_t WorkspaceCamera = 0;      // Workspace -> CurrentCamera
    uintptr_t CameraCFrame = 0;         // Camera -> 12 floats
    uintptr_t CameraFOV = 0;
    int       CameraLayout = 1;         // 0 = Position zuerst, 1 = Rotation zuerst

    bool autoDerive = false;
    bool loaded = false;
};

inline Offsets off;

inline void loadOffsets(const char* path) {
    std::ifstream f(path);
    if (!f) { printf("[!] %s nicht gefunden — Offsets werden abgeleitet\n", path); return; }
    std::string line;
    while (std::getline(f, line)) {
        auto hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream ss(line);
        std::string k, v;
        if (!(ss >> k >> v)) continue;
        unsigned long long val = 0;
        try { val = std::stoull(v, nullptr, 0); } catch (...) { continue; }
        if      (k == "FakeDataModel")          off.FakeDataModel = (uintptr_t)val;
        else if (k == "RealDataModel")          off.RealDataModel = (uintptr_t)val;
        else if (k == "DataModelWorkspace")     off.DataModelWorkspace = (uintptr_t)val;
        else if (k == "VisualEnginePointer")    off.VisualEnginePointer = (uintptr_t)val;
        else if (k == "VisualEngineLighting")   off.VisualEngineLighting = (uintptr_t)val;
        else if (k == "InstanceName")           off.InstanceName = (uintptr_t)val;
        else if (k == "NameStringOffset")       off.NameStringOffset = (uintptr_t)val;
        else if (k == "NameIsContainer")        off.NameIsContainer = (int)val;
        else if (k == "InstanceChildren")       off.InstanceChildren = (uintptr_t)val;
        else if (k == "InstanceChildrenStride") off.InstanceChildrenStride = (uintptr_t)val;
        else if (k == "InstanceParent")         off.InstanceParent = (uintptr_t)val;
        else if (k == "InstanceClassDescriptor")off.InstanceClassDescriptor = (uintptr_t)val;
        else if (k == "InstanceClassName")      off.InstanceClassName = (uintptr_t)val;
        else if (k == "PlayerCharacter")        off.PlayerCharacter = (uintptr_t)val;
        else if (k == "PlayerTeam")             off.PlayerTeam = (uintptr_t)val;
        else if (k == "PlayerDisplayName")      off.PlayerDisplayName = (uintptr_t)val;
        else if (k == "PlayersLocalPlayer")     off.PlayersLocalPlayer = (uintptr_t)val;
        else if (k == "HumanoidHealth")         off.HumanoidHealth = (uintptr_t)val;
        else if (k == "HumanoidRootPart")       off.HumanoidRootPart = (uintptr_t)val;
        else if (k == "BasePartPrimitive")      off.BasePartPrimitive = (uintptr_t)val;
        else if (k == "PrimitivePosition")      off.PrimitivePosition = (uintptr_t)val;
        else if (k == "PrimitiveRotation")      off.PrimitiveRotation = (uintptr_t)val;
        else if (k == "PrimitiveSize")          off.PrimitiveSize = (uintptr_t)val;
        else if (k == "PrimitiveFlags")         off.PrimitiveFlags = (uintptr_t)val;
        else if (k == "BasePartTransparency")   off.BasePartTransparency = (uintptr_t)val;
        else if (k == "WorkspaceCamera")        off.WorkspaceCamera = (uintptr_t)val;
        else if (k == "CameraCFrame")           off.CameraCFrame = (uintptr_t)val;
        else if (k == "CameraFOV")              off.CameraFOV = (uintptr_t)val;
        else if (k == "CameraLayout")           off.CameraLayout = (int)val;
        else if (k == "AutoDerive")             off.autoDerive = val != 0;
    }
    if (!off.InstanceChildrenStride) off.InstanceChildrenStride = 8;
    off.loaded = off.FakeDataModel && off.InstanceName && off.InstanceChildren
              && off.BasePartPrimitive && off.PrimitivePosition
              && off.WorkspaceCamera && off.CameraCFrame && off.CameraFOV;
    printf("[*] offsets.ini: FDM=0x%llx Name=0x%llx Children=0x%llx Cam=0x%llx (%s)\n",
        (unsigned long long)off.FakeDataModel, (unsigned long long)off.InstanceName,
        (unsigned long long)off.InstanceChildren, (unsigned long long)off.CameraCFrame,
        off.loaded ? "vollstaendig" : "unvollstaendig");
}

inline bool saveOffsets(const char* path) {
    std::ofstream f(path);
    if (!f) return false;
    f << "# rivals-ext offsets — Client 0.749.0.7491426 (version-a6be0dc9d0dd480e)\n"
         "# AutoDerive 0 = diese Werte benutzen. Nach einem Roblox-Update:\n"
         "#   rivals-ext.exe --rederive\n"
         "# 0x0 = nicht gesetzt.\n\n";
    f << "AutoDerive " << (off.autoDerive ? 1 : 0) << "\n\n";
    f << std::hex << std::showbase;
    f << "# --- DataModel ---\n";
    f << "FakeDataModel "          << (unsigned long long)off.FakeDataModel << "\n";
    f << "RealDataModel "          << (unsigned long long)off.RealDataModel << "\n";
    f << "DataModelWorkspace "     << (unsigned long long)off.DataModelWorkspace << "\n";
    f << "VisualEnginePointer "    << (unsigned long long)off.VisualEnginePointer << "\n";
    f << "VisualEngineLighting "   << (unsigned long long)off.VisualEngineLighting << "\n\n";
    f << "# --- Instance ---\n";
    f << "InstanceName "           << (unsigned long long)off.InstanceName << "\n";
    f << "NameStringOffset "       << (unsigned long long)off.NameStringOffset << "\n";
    f << std::dec << "NameIsContainer " << off.NameIsContainer << "\n" << std::hex << std::showbase;
    f << "InstanceChildren "       << (unsigned long long)off.InstanceChildren << "\n";
    f << std::dec << "InstanceChildrenStride " << (unsigned long long)off.InstanceChildrenStride << "\n" << std::hex << std::showbase;
    f << "InstanceParent "         << (unsigned long long)off.InstanceParent << "\n";
    f << "InstanceClassDescriptor "<< (unsigned long long)off.InstanceClassDescriptor << "\n";
    f << "InstanceClassName "      << (unsigned long long)off.InstanceClassName << "\n\n";
    f << "# --- Player ---\n";
    f << "PlayerCharacter "        << (unsigned long long)off.PlayerCharacter << "\n";
    f << "PlayerTeam "             << (unsigned long long)off.PlayerTeam << "\n";
    f << "PlayerDisplayName "      << (unsigned long long)off.PlayerDisplayName << "\n";
    f << "PlayersLocalPlayer "     << (unsigned long long)off.PlayersLocalPlayer << "\n\n";
    f << "# --- Humanoid ---\n";
    f << "HumanoidHealth "         << (unsigned long long)off.HumanoidHealth << "\n";
    f << "HumanoidRootPart "       << (unsigned long long)off.HumanoidRootPart << "\n\n";
    f << "# --- Parts ---\n";
    f << "BasePartPrimitive "      << (unsigned long long)off.BasePartPrimitive << "\n";
    f << "PrimitivePosition "      << (unsigned long long)off.PrimitivePosition << "\n";
    f << "PrimitiveRotation "      << (unsigned long long)off.PrimitiveRotation << "\n";
    f << "PrimitiveSize "          << (unsigned long long)off.PrimitiveSize << "\n";
    f << "PrimitiveFlags "         << (unsigned long long)off.PrimitiveFlags << "\n";
    f << "BasePartTransparency "   << (unsigned long long)off.BasePartTransparency << "\n\n";
    f << "# --- Camera ---\n";
    f << "WorkspaceCamera "        << (unsigned long long)off.WorkspaceCamera << "\n";
    f << "CameraCFrame "           << (unsigned long long)off.CameraCFrame << "\n";
    f << "CameraFOV "              << (unsigned long long)off.CameraFOV << "\n";
    f << std::dec << "CameraLayout " << off.CameraLayout << "\n";
    return true;
}
