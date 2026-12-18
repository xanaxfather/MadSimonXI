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

set "COF_LAUNCHER=%~f0"
set "COF_MODE=keep"
if exist "cryoffear\scriptsettings.dat.maxquality-session" (
	echo Restoring unlocks from an interrupted session...
	call :unlocks restore || goto unlockError
)
echo.
echo Launch with all unlockables?
echo   Y   Yes, for this session only
echo   N   No, keep my current progress
echo   R   Reset my unlocked items and modes
choice /c YNR /n /m "Choose [Y/N/R]: "
if errorlevel 4 exit /b 1
if errorlevel 3 goto confirmReset
if errorlevel 2 goto launch
if not errorlevel 1 exit /b 1
call :unlocks all || goto unlockError
goto launch

:confirmReset
choice /c YN /n /m "Clear unlocks permanently? A backup will be saved. [Y/N]: "
if errorlevel 2 goto launch
if not errorlevel 1 exit /b 1
call :unlocks reset || goto unlockError

:launch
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
if "%COF_MODE%"=="all" (
	call :unlocks restore || goto unlockError
)
exit /b 0

:unlockError
echo Could not update unlocks. Check the game files and backups in cryoffear.
pause
exit /b 1

:unlocks
set "COF_MODE=%~1"
rem Keep the PowerShell helper in this file so the launcher is still portable.
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $body=[IO.File]::ReadAllText($env:COF_LAUNCHER); & ([scriptblock]::Create(($body -split '(?m)^# Unlock helper\r?$',2)[1]))"
exit /b %errorlevel%

# Unlock helper
$file = Join-Path (Get-Location) 'cryoffear\scriptsettings.dat'
$session = "$file.maxquality-session"
$mode = $env:COF_MODE
if ($mode -eq 'restore') {
    if ([IO.File]::Exists($session)) {
        [IO.File]::Replace($session, $file, [NullString]::Value)
    }
    return
}
if ($mode -notin 'all','reset') { throw 'Unknown unlock option.' }

# The Steam build stores pairs of locked and unlocked 20-byte records in hl.dll.
# Match the full current record before changing it. Keep all other bytes intact.
$dll = [IO.File]::ReadAllBytes((Join-Path (Get-Location) 'cryoffear\cl_dlls\hl.dll'))
$data = [IO.File]::ReadAllBytes($file)
$original = $data.Clone()
$rows = @(46,47,14,6,44,21,2,38) + (50..61) + (69..82)
for ($i = 0; $i -lt $rows.Count; $i++) {
    $at = 22 * $rows[$i]
    $pair = 0x1dc124 + 48 * $i
    $locked = [BitConverter]::ToString($dll, $pair, 20)
    $open = [BitConverter]::ToString($dll, ($pair + 24), 20)
    $current = [BitConverter]::ToString($data, $at, 20)
    if ($locked -eq $open -or $current -notin $locked,$open) {
        throw "Unrecognized unlock record on line $($rows[$i]+1). No changes made."
    }
    if ($mode -eq 'all') { $pair += 24 }
    [Array]::Copy($dll, $pair, $data, $at, 20)
}
if ([Convert]::ToBase64String($data) -eq [Convert]::ToBase64String($original)) { return }
$backup = $session
if ($mode -eq 'reset') { $backup = "$file.before-reset-$(Get-Date -Format yyyyMMdd-HHmmss-fff).bak" }
if ([IO.File]::Exists($backup)) { throw 'Backup already exists.' }
$temp = "$file.$([guid]::NewGuid()).tmp"
try {
    [IO.File]::WriteAllBytes($temp, $data)
    [IO.File]::Replace($temp, $file, $backup)
    Write-Host "Unlock backup saved to $backup"
} finally {
    if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) }
}
