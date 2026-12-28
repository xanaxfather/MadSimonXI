@echo off
title Weapon icons
cd /d "%~dp0"
set PY=
where py >nul 2>nul && set PY=py -3
if not defined PY where python >nul 2>nul && set PY=python
if not defined PY (
  echo Python is missing. Get it from https://www.python.org/downloads/ and tick "Add python.exe to PATH".
  pause
  exit /b 1
)
%PY% -c "import numpy, PIL" >nul 2>nul || %PY% -m pip install --user numpy pillow
%PY% make_icons.py %*
echo.
pause
