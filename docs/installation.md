[← Back to the README](../README.md)

# Installation

## Install

1. Close the game and download the zip of the [latest release](https://github.com/xanaxfather/MadSimonXI/releases/latest).
2. In Steam, right-click Cry of Fear and choose **Manage → Browse local files**.
3. Extract the zip into that folder and merge the folders. `Mad Simon XI Launcher.exe` should now be next to `cof.exe`.
4. Start the game. The window title now says **Mad Simon XI**.

That is all. The game loads the tool by itself, as it looks for a file with the name `CrashRpt.dll`. None of the game's own files are replaced.

**What the zip adds:** `CrashRpt.dll` and the launcher, the monster pack, the [repaired models](fixes.md#repaired-models-icons-and-sounds), the Medkit, the Striped hoodie, pictures and arms for the Pickaxe, and the pictures of the map browser.

**To use the launcher:** start `Mad Simon XI Launcher.exe` instead of the game to choose the picture, the window and the unlockables first. See [the launcher](max-quality.md).

**To update:** extract the new zip over the old files. Your settings stay.

**To build it yourself:** see [Building](development.md#building). Then copy `CrashRpt.dll` into `cryoffear\cl_dlls`, the contents of [assets/cryoffear](../assets/cryoffear) into `cryoffear`, and the launcher next to `cof.exe`.

## Remove

1. In the menu, go to the **Setup** tab and switch off [Quick start](menu.md#speed). If you switched on **4 GB of memory**, switch that off too. Both change files of the game, and this puts them back.
2. Close the game.
3. Delete `CrashRpt.dll` from `cryoffear\cl_dlls`.

**Forgot step 1?** Let Steam check the files of the game. Until then, there is no intro and no loading picture.

**To remove the Medkit as well**, delete these under `cryoffear`. Keep them if you still want to load saves with a Medkit in them:

- `madsimon/items/weapon_medkit.txt`
- `models/weapons/medkit`
- `gfx/vgui/weapons/medkit`
- `inventoryitems/weapons/weapon_medkit.txt`
- `sprites/cof_medkit_icon.spr`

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

| Problem | What to do |
|---|---|
| Nothing happens | You need the current Steam version on its original engine. With any other, the tool stays inactive. |
| "Failed to initalize authentication interface" | The game cannot reach Steam. Start Steam, or restart it if it is already running. |
| The picture tears | Switch on **Vertical sync** on the Setup tab. If that changes nothing, the NVIDIA settings force it off. Add `cof.exe` there under **Program Settings** and set **Vertical sync** to **On**. |
| The Medkit is missing | One of its files is missing. The console says which one when the game starts. |
| Insert does nothing | Another key may be set. Type `smn_menu` into the console to open the menu, or see [Other keys](menu.md#other-keys). |
