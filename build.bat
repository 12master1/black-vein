@echo off
rem ============================================================
rem  BLACK VEIN - C native build (MinGW-w64 gcc, C11)
rem  Output: black_vein.exe (statically linked, no DLL needed)
rem ============================================================
setlocal
cd /d "%~dp0"

set "TC="
if exist "C://bvtc//ucrt64//bin//gcc.exe" set "TC=C://bvtc//ucrt64"
if not defined TC if exist "%~dp0_toolchain\msys\ucrt64\bin\gcc.exe" set "TC=%~dp0_toolchain\msys\ucrt64"

if defined TC set "PATH=%TC%\bin;%PATH%"
if defined TC set "CC=%TC%\bin\gcc.exe"
if not defined TC set "CC=gcc"

echo [1/2] compiling with %CC% ...
"%CC%" -std=c11 -O2 -ffast-math -static -o black_vein.exe src\main.c src\world.c src\mesh.c src\render.c src\game.c src\hud.c -lopengl32 -lgdi32 -luser32
if errorlevel 1 goto fail

echo [2/2] done: black_vein.exe
goto end

:fail
echo build FAILED.

:end
endlocal
