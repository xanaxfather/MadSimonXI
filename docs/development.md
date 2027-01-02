[← Back to the README](../README.md)

# Development

## Building

You need **Visual Studio** with the C++ desktop workload. The project is set to the 2022 toolset (v143). With a newer one, right-click the solution and choose **Retarget solution**; v145 is known to work.

1. Open `msvc/Cry of Fear.sln`.
2. Choose **Release** and **x86**.
3. Build. The result is `msvc/bin/Release/Win32/CrashRpt.dll`.

## Source

Everything is in `MadSimonXI/src`:

| Folder | Contents |
|---|---|
| `core` | Start, hooks, addresses of the game, frame rate and vertical sync. `graphics.cpp` has the presets, `quality.cpp` supersampling and max quality, `sync.cpp` finds out whether the graphics card settings force vertical sync. |
| `common` | What the other folders share: saved settings (`settings.cpp`), console commands, Simon (`simon.cpp`), the size of the HUD, the small options of the Gameplay tab (`comfort.cpp`), and what our own screens have in common (`ui.cpp`). `content.cpp` is the page and the command for everything that players add |
| `menu` | The menu: `menu.cpp` runs it, `menu_rows.cpp` has all rows with their help texts, `menu_draw.cpp` draws it, `menu_glass.cpp` the Glass style. Also favorites, presets, the outfit screen and the tab in the options of the game (`game_options.cpp`). `own_outfits.cpp` finds the outfits of the player and gives their pictures to the game |
| `player` | Movement, ladders, weapon controls, god mode, saved positions, raw mouse input, doors that were found locked, skipping the black screen of doors (`door_skip.cpp`) and the save reminder |
| `entities` | Creating, finding and changing entities (`entity_commands.cpp`, `entity_editor.cpp`, `entity_info.cpp`), models that maps don't have (`precache.cpp`), and drawing triggers and hitboxes (`trigger_viewer.cpp`). `own_entities.cpp` makes the [entities of the player](custom-entities.md), `own_entity_files.cpp` reads their files |
| `log` | What helps with [finding a bug](#finding-a-bug). `session_log.cpp` is the timeline, `stutter_log.cpp` measures the parts of each frame and writes down the long ones, `event_log.cpp` shows what entities do. `crash.cpp` writes the [crash reports](menu.md#when-the-game-crashes), `crash_window.cpp` shows them: Windows starts this DLL once more for it, as the game itself is gone then. `outside.cpp` does the same to wait for the end of the game, and has the memory that both share. `black_box.cpp` keeps the last minute in there, `details.cpp` describes everything nearby, `problems.cpp` looks for bugs and reads the hidden warnings of the game, `report.cpp` packs the bug report. `text_log.cpp` writes files in the background |
| `fixes` | [Bug fixes](fixes.md) of the game. Each one checks the code first and stays off if it is not what it expects. `limits.cpp` has more room for objects, effects and sounds, `files.cpp` gives the game the repaired files of `assets/cryoffear/madsimon/fixed`, where `files.txt` lists the size of each original |
| `items` | [Custom items](custom-items.md): reading their files, and the hooks that make them work |
| `inventory` | [Inventory](inventory.md). `pages.cpp` keeps the pages around the six places of the game and the variants of a weapon, `stacks.cpp` the limits, `saved_pages.cpp` adds both to saved games, `clear.cpp` clears and undoes, `gear.cpp` lists what Simon carries for New Game+, `panel.cpp` draws into the inventory screen. |
| `stats` | [Statistics](statistics.md). `statistics.cpp` counts and keeps the numbers, also for the card on Discord, `statistics_page.cpp` has the entry and the page in the main menu. `menu/main_menu.cpp` has the entry in the pause menu and what surrounds the Unlockables |
| `world` | [World and Camera tabs](world-camera.md). `world.cpp` has time, light, fog and weather, `barriers.cpp` doors, walls and cutscenes, `coop_scenes.cpp` the cutscenes of co-op and how they are skipped, `maps.cpp` chapters and the map browser, `campaigns.cpp` finds out which campaign and chapter a map belongs to, `camera.cpp` views, the weapon and the crosshair, `highlight.cpp` the outlines, `smooth_monsters.cpp` the movement of monsters and doors, `new_game_plus.cpp` and `ghost_races.cpp` [New Game+ and ghost races](new-game-plus.md) |
| `discord` | [The card on Discord](discord.md). `connection.cpp` talks to the Discord app on a thread of its own, `presence.cpp` has the statistics, the options and the layouts. `menu/presence_card.cpp` draws the preview |
| `bots` | [Bots](bots.md). `bots.cpp` has the options, orders and who is there, `brain.cpp` what they see and decide, `aim.cpp` where they aim and when they shoot, `tactics.cpp` what they know about each enemy, `rescue.cpp` who helps, who is the bait and whether they can beat the ones with a saw, `carry.cpp` their lights and what they bring you, `navigation.cpp` how they get to you, `party.cpp` the players of a co-op game and what they hand to each other, `page.cpp` the page in the main menu, `companion.cpp` the partners in the story, who are a `monster_generic` that is moved and drawn as a player, `talk.cpp` names and lines. |
| `npc` | [Enemy control](menu.md#npc-and-enemy-control). `npc.cpp` has the options, freezing, speed, bodies and respawning, `sides.cpp` who fights whom and the multipliers of health and damage, `possess.cpp` playing as a monster, `jumpscares.cpp` hides jumpscares. |
| `speed` | [Speed](menu.md#speed). `wall_batches.cpp` collects walls and draws them in groups, `gpu_models.cpp` has the models, `shadows.cpp` the shadows of the flashlight and of lamps, `more_memory.cpp` the 4 GB of memory, `startup.cpp` the intro and the loading picture, `preload_maps.cpp` reads the maps behind the exits, with the list of their files in `assets/cryoffear/madsimon/map_files.txt`, `fast_loading.cpp` faster textures and checksums, `preload_effects.cpp` loads what would stutter later, `frame_pacing.cpp` waits for the right moment to read the mouse, `frame_graph.cpp` draws the frame time graph, `option_lookups.cpp` remembers options by their name while the picture is drawn, `mipmaps.cpp` makes the smaller pictures of scenery, `speed.cpp` the effect files and the measurement `smn_frame_times` |
| `skins` | [Skins and sounds](skins-and-sounds.md). `skins.cpp` finds the custom files, chooses what each monster wears and puts it on, `sounds.cpp` exchanges sounds and music, `footsteps.cpp` mixes Simon's footsteps and their echoes into the sound of the engine, `echo.cpp` has the echo and the walls for all other sounds, `room.hpp` the echo itself. The name of the model stays the original one, only its number changes, so saved games work without it. `packs.cpp` finds the packs and remembers the choice, `own_sounds.cpp` has the [sounds of the player](custom-sounds.md), `audio_file.cpp` makes them readable for the game |
| `picture` | How the world looks. `water.cpp` draws the water, `surroundings.cpp` keeps a small picture of the surroundings for what a mirror shows beyond the screen, `ambient_occlusion.cpp` works out how dark corners are, `layers.cpp` lays this shade, wet ground and fog over the picture and decides which of them is worked out anew in a frame, `camera_blur.cpp` has motion blur and depth of field, `final_pass.cpp` smooth edges, bloom and contrast, `soft_smoke.cpp` the soft smoke, `light_shafts.cpp` light shafts and fog, `fire_light.cpp` the light of shots and fire, `film_grain.cpp` draws the film grain, `glowing_eyes.cpp` the eyes in the dark, `eye_faces.hpp` where each face has them, `sky_dome.cpp` smooths the sky straight above, `materials.cpp` how each material shines and wet blood, `wet_ground.cpp` what wet ground mirrors and drops on the screen, `auto_quality.cpp` saves work when the graphics card can't keep up, `resolution.cpp` draws the world smaller for it, `picture.cpp` has the texture filter, the light that comes back from walls and what the others share. The light of lamps itself is in `speed/wall_batches.cpp`. |
| `feel` | How the game answers to you. `hit_feedback.cpp` has the hit feedback, `input_buffer.cpp` keeps buttons that were pressed too early, `controller.cpp` is the [controller](controller.md) |
| `chaos` | Chaos mode. `chaos.cpp` runs it, each `events_*.cpp` holds one or more categories, `toolbox*.cpp` is what the events may use. `shaders.hpp` has the screen effects, `shapes.cpp` draws rings and balls in the world, `sound_mix.cpp` changes the finished sound. |
| `blood` | [Weapon blood](weapon-blood.md) uses `blood.cpp` to count hits, `blood_paint.cpp` to paint textures, `blood_pictures.cpp` to display them and `clean_button.cpp` for the inventory button. `decals.cpp` adds blood and marks of bullets to walls, with pictures from `gfx/decals`: gray 128 leaves the wall as it is. |
| `utils` | Drawing (`gfx*.cpp`), memory, entities the list for the spawn menu (`catalog.cpp`), real time (`clock.hpp`), text (`text_utils.hpp`), functions for shaders (`shader_functions.hpp`), and files and the name of the map (`file_utils.cpp`). `picture_file.cpp` turns any picture into one that the game can read |

The launcher is a program of its own in `launcher/src` (`msvc/launcher.vcxproj`) and is built along as `Mad Simon XI Launcher.exe`. `-picture file.png` saves its window as a picture, after `-save 2`, `-open 1` or `-ask` with the second save, the first list or the question. `-play` starts the game at once with the last choice, with `-continue` from the newest save. `assets/cryoffear/madsimon/places/places.txt` has a line for each tape recorder: the map, where it is, its picture and the name of the place. A save shows the one next to the player.

Files named `*_internal.hpp` are only for the files of the same part.

`MadSimonXI/vendor` has the third-party code.

`tools/test` builds the DLL, starts a copy of the game with it and checks things in it. The comments at the top of the scripts explain how. `python tools/test/patches.py` looks through all code of the game that the running copy has changed, and tells whether other code jumps into the middle of a change, which crashes. `python tools/crash/names.py <report.txt>` puts the names of functions into a crash report, out of DeCoF and the map file of the same build. `bash tools/install.sh` puts a build into the Steam game and keeps its `.map` and `.pdb` in `../builds` for that, for the last 30 builds.

`python -B tools/test/bugs.py` looks in the running test copy whether old bugs have come back, `bugs.py coop` does it with bots. Add a check for each bug that is fixed. `tools/presence/make_pictures.py` makes the icons of the Glass menu and the pictures for [Discord](discord.md#pictures-of-maps), `assets/cryoffear/madsimon/tools/make_icons.py` the [pictures of weapons](custom-items.md#pictures). `tools/skins` makes the files for [skins and sounds](skins-and-sounds.md#from-a-mod-that-replaces-files) out of other mods.

### Finding a bug

`python tools/log.py` reads the session log of the Steam game. Without anything else it shows the build, the computer, everything that went wrong in the last session, and what happened around each mark (F8).

| Option | Shows |
|---|---|
| `--html` | A page in the browser with filters, a search and the pictures of the marks |
| `--around 18:03` | The minute before and after, for example to go with a video |
| `--kind WARN,GAME` | Only these kinds of lines |
| `--all` | Everything |
| `--back 1` | The session before |
| `--details` | What the bots did, and every door and trigger, out of `madsimon_details.txt` |
| `--test` | The log of the test copy |

Each line is `time  KIND  text`. The kinds are `MAP`, `EVENT` (Chaos mode), `SCENE` (cutscenes), `SCREEN` (inventory and notes), `HAND`, `HURT`, `DEATH`, `OPTION`, `MINUTE` (frame rate, memory), `HITCH` (over 100 ms), `GAME` (what the game complains about), `WARN`, `MARK`, `PICTURE`, `SAVE` (saved and loaded games), `BOT`, `TRIGGER` (only in the details), `CRASH` and `END`. A session without `END` or `CRASH` hung or was stopped by force. In code, `Session::Note` adds a line, `Session::Detail` one for the details, `BlackBox::Event` one that is only written when something goes wrong, and `Problems::Report` writes down a bug together with the last minute.

A mark and each bug that is noticed name a file in `cryoffear/blackbox`. It has the reason, then Simon, the bots and everything within 1000 units: what the game believes (`game`), how it should be drawn (`drawn`) and what is in the picture (`picture`). Bugs are often where those two differ. After that comes the last minute, line by line.

### Weapon blood textures

The DLL embeds `MadSimonXI/resources/blood.gray` as `BLOOD_MASK`. Keep it at 512 × 512 pixels with one byte per pixel and no file header. Players only need the DLL for this effect.

`resources/nightstick.rle` (`NIGHTSTICK_BLOOD`) says how thick the blood of the nightstick is at stages 2 to 7: six pictures of 1024 × 1024 with one byte per pixel, one after the other, where a run of zeros is a zero and its length. `PaintNightstick` works out the colors. `IsStockNightstick` compares the texture coordinates first, as the blood only fits the model of the game.

In `blood_paint.cpp`, `OnNightstick` handles both ends of the baton if its model was replaced. `OnAtlas` paints the axe, branch and shovel directly on their texture sheets so overlapping faces share one pattern. `OnWeapon` projects stains onto the hammer, pickaxe and dropped models. The pickaxe takes the hammer's path, since it has the same handle: its axis follows the handle up to the head, its size is measured on the handle, and `tip` coats its point. The stock shovel gets wood and steel detail from `resources/shovel.gray`, a generated 1024 × 1024 luminance map blended with the original shading before any blood is applied. The switchblade uses `SwitchbladeColor` on its original stage 4 texture. `blood_pictures.cpp` prepares stages in the background on equip and reuses them when the stage changes. To check a change, compare both sides at [stages 2, 4 and 7](weapon-blood.md#settings) and check the switchblade separately at stages 5–7.

## Adding an event

Add an entry to the `events_*.cpp` file that fits. It has an id, a name, a category, its length in seconds, flags, a list of variations, and a function that runs every frame. What it sets for a frame is gone when it ends.

Try it with `smn_chaos_event <id> [variation]`.

## Adding a weapon or an item

That takes a text file and no code, see [Custom items](custom-items.md).

## Testing the Medkit

Install the [assets](installation.md) and load a single-player map with no syringes in your bag. This covers everything that custom items do.

1. Run `ent_create weapon_medkit`. Check the red kit on the ground, then use `ent_undo`.
2. Run `give weapon_medkit`. Open the bag and check the Medkit name, slot art and inspection picture.
3. Equip it and check the red case next to the count. Drop it, check the world model and pick it back up. Check for “Picked up a medkit” and the same red case.
4. Use the last one with health below the maximum. Check that health increases, and that the red case stays until the count disappears.
5. With the stack empty, run `give weapon_syringe` and check the original syringe model, pickup text and icon.

## Game version

The tool uses fixed addresses of one build of `hw.dll`, `hl.dll` and `client.dll`. It stays inactive with any other. After a game update the addresses in `core/global.cpp` have to be found again.
