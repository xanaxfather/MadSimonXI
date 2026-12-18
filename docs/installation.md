[← Back to the README](../README.md)

# Installation

## Install

1. [Build](development.md#building) `CrashRpt.dll`.
2. Copy it into `Cry of Fear\cryoffear\cl_dlls`.
3. Start the game. The window title now says **MadSimonX**.

The game loads a file with this name by itself, so nothing else has to be changed.

For the best picture, also copy the [max quality launcher](max-quality.md) next to `cof.exe`.

## Remove

Delete `CrashRpt.dll` from `cl_dlls`. These files in `cryoffear` hold your settings and can go, too:

| File | Contents |
|---|---|
| `madsimon.cfg` | Optional. Your own commands, run when the game starts. |
| `madsimon_positions.txt` | Saved positions |
| `madsimon_chaos.txt` | Chaos mode settings |

## Problems

| Problem | Reason |
|---|---|
| Nothing happens | The game is not the current Steam version, or it runs on another engine. The tool then stays inactive. |
| The game does not start | Steam has to be running. |
| Insert does nothing | Another key may be set. See [`smn_menu_key`](menu.md#commands). |
