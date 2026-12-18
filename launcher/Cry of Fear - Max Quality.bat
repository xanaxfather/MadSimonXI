@echo off
setlocal EnableExtensions
title Cry of Fear - Max Quality

rem ---------------------------------------------------------------------------
rem  Starts Cry of Fear with the best picture its engine can show.
rem  Put this file next to cof.exe. It needs the MadSimonX CrashRpt.dll
rem  in cryoffear\cl_dlls.
rem
rem  Too slow? Lower these, the first one first.
rem ---------------------------------------------------------------------------

rem  2 = draws twice as wide and high, then scales down. 1 = off.
set SUPERSAMPLE=2

rem  Antialiasing samples on top of that: 0, 2, 4 or 8. 8 looks the same and
rem  needs all of an RTX 3050 at 2560x1440 to stay at 60 frames per second.
set SAMPLES=4

rem  How sharp floors and walls stay in the distance: 1 to 16.
set ANISOTROPY=16

rem  Leave empty for the size of your main screen, or set both.
set WIDTH=
set HEIGHT=

rem ---------------------------------------------------------------------------

cd /d "%~dp0"

if not exist "cof.exe" (
	echo This file has to be in the Cry of Fear folder, next to cof.exe.
	pause
	exit /b 1
)

if not exist "cryoffear\cl_dlls\CrashRpt.dll" (
	echo MadSimonX is missing: cryoffear\cl_dlls\CrashRpt.dll
	pause
	exit /b 1
)

tasklist /fi "imagename eq cof.exe" /nh 2>nul | find /i "cof.exe" >nul
if not errorlevel 1 (
	echo Cry of Fear is already running. Close it first.
	pause
	exit /b 1
)

rem  The game does not start without Steam.
tasklist /fi "imagename eq steam.exe" /nh 2>nul | find /i "steam.exe" >nul
if errorlevel 1 (
	echo Starting Steam...
	start "" "steam://open/main"
	timeout /t 25 /nobreak >nul
)

if not defined WIDTH set HEIGHT=
if not defined HEIGHT for /f "tokens=1,2" %%a in ('powershell -NoProfile -Command "Add-Type -TypeDefinition 'using System;using System.Runtime.InteropServices;public class S{[DllImport(\"user32.dll\")]public static extern bool SetProcessDPIAware();[DllImport(\"user32.dll\")]public static extern int GetSystemMetrics(int i);}'; [void][S]::SetProcessDPIAware(); '{0} {1}' -f [S]::GetSystemMetrics(0),[S]::GetSystemMetrics(1)"') do (
	set WIDTH=%%a
	set HEIGHT=%%b
)
if not defined HEIGHT (
	set WIDTH=1920
	set HEIGHT=1080
)

rem  Real pixels, not stretched by the Windows display scale.
set __COMPAT_LAYER=HighDpiAware

rem  On laptops: the NVIDIA card, not the one in the processor.
set SHIM_MCCOMPAT=0x800000001

rem  The game remembers the size it was started with. Keeps your normal one.
set "KEY=HKCU\Software\Valve\Cry of Fear\Settings"
set "BACKUP=%TEMP%\cof_settings_%RANDOM%.reg"
reg export "%KEY%" "%BACKUP%" /y >nul 2>nul

echo Cry of Fear at %WIDTH%x%HEIGHT%, supersampling %SUPERSAMPLE%x, %SAMPLES% samples, %ANISOTROPY%x filtering.
echo This window closes by itself when you quit the game.

start "" /wait cof.exe -basedir cryoffear -game cryoffear -hw -heapsize 1536000 -windowed -w %WIDTH% -h %HEIGHT% -maxquality -supersample %SUPERSAMPLE% -samples %SAMPLES% -anisotropy %ANISOTROPY% %*

if exist "%BACKUP%" (
	reg import "%BACKUP%" >nul 2>nul
	del "%BACKUP%" >nul 2>nul
)
endlocal
