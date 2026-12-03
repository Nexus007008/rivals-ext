@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
cd /d "C:\Users\Erik.DESKTOP-QRS1URT\Documents\scripts\rivals-ext"
cl /nologo /std:c++17 /EHsc /O2 /W3 /D_CRT_SECURE_NO_WARNINGS main.cpp /Fe:rivals-ext.exe /link user32.lib gdi32.lib psapi.lib
