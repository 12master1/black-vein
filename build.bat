@echo off
rem ============================================================
rem  BLACK VEIN - C++ native build (MinGW-w64 g++, static link)
rem  Output: black_vein.exe (self-contained, double-click to run)
rem ============================================================
setlocal
cd /d "%~dp0"

set "TC="
if exist "%~dp0_toolchain\msys\ucrt64\bin\g++.exe" set "TC=%~dp0_toolchain\msys\ucrt64"
if exist "C://bvtc//ucrt64//bin//g++.exe" set "TC=C://bvtc//ucrt64"/r/nif not defined TC goto notc

rem g++ must see its own bin on PATH, otherwise cc1plus is not found
set "PATH=%TC%\bin;%PATH%"
set "CXX=%TC%\bin\g++.exe"

echo [1/2] compiling with %TC% ...
"%CXX%" -std=c++17 -O2 -ffast-math -static -o black_vein.exe src\main.cpp src\world.cpp src\mesh.cpp src\render.cpp src\game.cpp src\hud.cpp -lopengl32 -lgdi32 -luser32
if errorlevel 1 goto fail

echo [2/2] done: black_vein.exe
goto end

:notc
echo No MinGW-w64 toolchain found. Install it, or put g++ on PATH.
goto end

:fail
echo build FAILED.

:end
endlocal
