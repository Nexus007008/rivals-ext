@echo off
rem rivals-ext — build with MSVC x64 (VS 2019/2022, C++17)
rem Works from a normal cmd.exe: vcvars64 is located via vswhere if cl is missing.
setlocal enabledelayedexpansion
cd /d "%~dp0"

where cl >nul 2>nul
if errorlevel 1 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if not exist "!VSWHERE!" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "!VSWHERE!" (
        for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * ^
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 ^
            -property installationPath`) do set "VSPATH=%%i"
    )
    if defined VSPATH if exist "!VSPATH!\VC\Auxiliary\Build\vcvars64.bat" (
        call "!VSPATH!\VC\Auxiliary\Build\vcvars64.bat" >nul
    )
)

where cl >nul 2>nul
if errorlevel 1 (
    echo [!] cl.exe not found.
    echo     Install "Visual Studio Build Tools" with "Desktop development with C++",
    echo     or run this from an "x64 Native Tools Command Prompt for VS".
    exit /b 1
)

if exist rivals-ext.exe del /f rivals-ext.exe >nul 2>nul

cl /nologo /std:c++17 /EHsc /O2 /W3 /D_CRT_SECURE_NO_WARNINGS main.cpp ^
   /Fe:rivals-ext.exe ^
   /link user32.lib gdi32.lib psapi.lib advapi32.lib shell32.lib

if errorlevel 1 (
    echo [!] build failed
    exit /b 1
)

echo [+] built rivals-ext.exe
echo     icons\ must stay next to the exe (index.txt + *.bmp)
