# Puts the build into the test copy and starts it. Run it in a terminal tab of the
# app, see "Authentication error" in CLAUDE.md.
param([string]$more = '', [string]$size = '-windowed -w 1280 -h 720')

$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$game = Join-Path (Split-Path $repo) 'test-game'
$exe = "$game\cof.exe"

# Only ever the test copy, never the player's own game
Get-Process cof -ErrorAction Ignore | Where-Object Path -eq $exe | Stop-Process -Force
if (Get-Process cof -ErrorAction Ignore | Where-Object Path -ne $exe) { 'The player is in the game, not starting.'; exit 1 }

Start-Sleep 1
Copy-Item "$repo\msvc\bin\Release\Win32\CrashRpt.dll" "$game\cryoffear\cl_dlls\CrashRpt.dll" -Force -ErrorAction Stop
Start-Process $exe -ArgumentList "-game cryoffear $size -condebug -console -dev -nojoy $more" -WorkingDirectory $game
