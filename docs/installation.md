[← Back to the README](../README.md)

# Installation

## Install

1. [Build](development.md#building) `CrashRpt.dll`.
2. Copy it into `Cry of Fear\cryoffear\cl_dlls`.
3. Copy the contents of [assets/cryoffear](../assets/cryoffear) into `Cry of Fear\cryoffear`. Merge the folders. This adds the monster pack, the Medkit, the Striped hoodie, the inventory pictures of the Pickaxe and Simon's arms for it and the pictures of the map browser, and replaces none of the game's files.
4. Start the game. The window title now says **Mad Simon XI**.

The game loads a file with this name by itself, so nothing else has to be changed.

The build also makes `Mad Simon XI Launcher.exe`. Copy it next to `cof.exe` to choose the picture, the window and the unlockables before the game starts. See [the launcher](max-quality.md).

## Remove

Delete `CrashRpt.dll` from `cl_dlls`. To remove the Medkit, delete `madsimon/items/weapon_medkit.txt`, `models/weapons/medkit`, `gfx/vgui/weapons/medkit`, `inventoryitems/weapons/weapon_medkit.txt` and `sprites/cof_medkit_icon.spr` under `cryoffear`. Keep the assets if you plan to load saves containing the Medkit.

Switch off **[Quick start](menu.md#speed)** on the Setup tab before, and close the game: it puts back two text files of the game. If you forgot it, there is no intro and no loading picture until Steam checks the files of the game.

If you switched on **4 GB of memory**, switch it off before. If you forgot it, let Steam check the files of the game.

These files in `cryoffear` hold your settings and can go, too:

| File | Contents |
|---|---|
| `madsimon.cfg` | Optional. Your own commands, run when the game starts. |
| `madsimon_positions.txt` | Saved positions |
| `madsimon_presets` | Your [presets](menu.md#presets) |
| `madsimon_recent.txt` | What you have spawned lately |
| `madsimon/maps` | Pictures of the maps |
| `madsimon/map_files.txt` | Which files each map needs, for faster map changes. Without it only a part of them is read early |
| `madsimon_chaos.txt` | Chaos mode settings |
| `madsimon_statistics.txt` | [Your statistics](statistics.md) |
| `madsimon_newgameplus.txt`, `madsimon_ghosts` | [New Game+ and your ghosts](new-game-plus.md#files) |
| `madsimon_settings.txt` | Your keys and the options of the menu |
| `madsimon_launcher.txt` | What you chose in the launcher |
| `madsimon_favorites.txt` | What is pinned on the [Favorites tab](menu.md#favorites) |
| `madsimon_packs.txt` | Which skin packs you chose |
| `madsimon/skins` | [Skin packs](skins-and-sounds.md) |
| `madsimon/sounds` | [Your own sounds](custom-sounds.md) |
| `madsimon/entities` | [Your own entities](custom-entities.md) |
| `madsimon/cache` | Made by the tool, and made again when it is needed |

## Problems

| Problem | Reason |
|---|---|
| Nothing happens | The game is not the current Steam version, or it runs on another engine. The tool then stays inactive. |
| "Failed to initalize authentication interface" | The game cannot reach Steam. Start Steam, or restart it if it is already running. |
| The picture tears | Switch on **Vertical sync** on the Setup tab. If that changes nothing, the NVIDIA settings force it off: add `cof.exe` there under **Program Settings** and set **Vertical sync** to **On**. |
| The Medkit is missing | One of its files is. The console says which one when the game starts. |
| Insert does nothing | Another key may be set. Type `smn_menu` into the console, or see [Other keys](menu.md#other-keys). |
