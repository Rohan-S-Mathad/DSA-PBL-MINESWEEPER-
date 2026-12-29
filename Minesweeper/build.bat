@echo off
setlocal
cd /d "%~dp0"
set "CC=gcc"
where zig >nul 2>nul && set "CC=zig cc"
if exist "..\.tools\ziglang\zig.exe" (
    set "CC=..\.tools\ziglang\zig.exe cc"
    set "ZIG_GLOBAL_CACHE_DIR=%CD%\..\.tools\zig-cache"
)
%CC% -std=c11 -O2 -Wall -Wextra -Wpedantic minesweeper.c raylib\libraylib.a -lopengl32 -lgdi32 -lwinmm -Wl,--subsystem,windows -s -o Minesweeper.exe
exit /b %errorlevel%
