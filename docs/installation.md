[← Back to the README](../README.md)

# Installation

## Install

1. Close the game and download the zip of the [latest release](https://github.com/xanaxfather/MadSimonXI/releases/latest).
2. In Steam, right-click Cry of Fear and choose **Manage → Browse local files**.
3. Extract the zip into that folder, so that `Mad Simon XI Launcher.exe` is next to `cof.exe`. Merge the folders. It adds `CrashRpt.dll`, the monster pack, the [repaired models](fixes.md#repaired-models-icons-and-sounds), the Medkit, the Striped hoodie, the inventory pictures of the Pickaxe and Simon's arms for it and the pictures of the map browser, and replaces none of the game's files.
4. Start the game. The window title now says **Mad Simon XI**.

The game loads a file with this name by itself, so nothing else has to be changed.

Start `Mad Simon XI Launcher.exe` instead of the game to choose the picture, the window and the unlockables before the game starts. See [the launcher](max-quality.md).

To update, extract the new zip over the old files. Your settings stay.

To build it yourself, see [Building](development.md#building). Then copy `CrashRpt.dll` into `cryoffear\cl_dlls`, the contents of [assets/cryoffear](../assets/cryoffear) into `cryoffear`, and the launcher next to `cof.exe`.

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
| `madsimon/places` | Pictures of the places where you can save, for the launcher |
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
