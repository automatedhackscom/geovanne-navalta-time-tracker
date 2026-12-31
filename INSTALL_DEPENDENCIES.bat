@echo off
echo ============================================================
echo   Geo Time Tracker v1.1.0 - Dependency Setup Guide
echo ============================================================
echo.
echo Required official tools (Windows 10/11 x64):
echo   1. MSYS2 from https://www.msys2.org/
echo   2. Open the MSYS2 UCRT64 shell and run:
echo        pacman -Syu
echo        pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sqlite3 mingw-w64-ucrt-x86_64-binutils
echo.
echo Optional (if you prefer bundled SQLite amalgamation instead of MSYS2 sqlite3):
echo   Download from https://www.sqlite.org/download.html
echo   Extract sqlite3.c and sqlite3.h into: third_party\sqlite\
echo   BUILD.bat will automatically detect and compile it.
echo.
echo No Python, Node.js, Electron, Visual Studio, or external API keys required.
echo SQLite is public domain.
pause
exit /b 0
