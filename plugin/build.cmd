@echo off
rem Builds ProceduralCombatScars.dll with the portable xmake; caches and packages in the toolchain folder, nothing on C:.
rem The toolchain: %PAD_TOOLCHAIN%, else the folder "toolchain" two levels above this one.
setlocal
if not defined PAD_TOOLCHAIN set "PAD_TOOLCHAIN=%~dp0..\..\toolchain"
set "TOOL=%PAD_TOOLCHAIN%"
set XMAKE_GLOBALDIR=%TOOL%\xmake-home
set XMAKE_PKG_CACHEDIR=%TOOL%\xmake-home\cache
set XMAKE_PKG_INSTALLDIR=%TOOL%\xmake-home\packages
set XMAKE_TMPDIR=%TOOL%\xmake-home\tmp
set XMAKE_STATS=n
cd /d "%~dp0"
"%TOOL%\xmake\xmake.exe" f -m release -y || exit /b 1
"%TOOL%\xmake\xmake.exe" build -y || exit /b 1
