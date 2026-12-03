@echo off
setlocal
where cl >nul 2>nul
if errorlevel 1 (
    echo [!] MSVC cl.exe not in PATH. Open "x64 Native Tools Command Prompt for VS" and run this.
    pause
    exit /b 1
)
cl /nologo /std:c++17 /EHsc /O2 /W3 /D_CRT_SECURE_NO_WARNINGS main.cpp /Fe:rivals-ext.exe /link user32.lib gdi32.lib psapi.lib
if errorlevel 1 ( echo [!] build failed & pause & exit /b 1 )
echo [+] built rivals-ext.exe
