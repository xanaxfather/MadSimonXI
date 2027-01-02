[← Back to the README](../README.md)

# Development

## Building

You need **Visual Studio** with the C++ desktop workload. The project is set to the 2022 toolset (v143). With a newer one, right-click the solution and choose **Retarget solution**; v145 is known to work.

1. Open `msvc/Cry of Fear.sln`.
2. Choose **Release** and **x86**.
3. Build. The result is `msvc/bin/Release/Win32/CrashRpt.dll`.

## Source

Everything is in `MadSimonXI/src`. Files named `*_internal.hpp` are only for the files of their own folder. Third-party code is in `MadSimonXI/vendor`.

| Folder | What is in it |
|---|---|
| [`core`](#core) | Start, hooks, addresses of the game, frame rate and vertical sync |
| [`common`](#common) | What the other folders share |
| [`utils`](#utils) | Drawing, memory, text, files |
| [`menu`](#menu) | The menu and the outfit screen |
| [`player`](#player) | Movement, ladders, weapon controls, god mode, saved positions, raw mouse input, locked doors, and the save reminder |
| [`entities`](#entities) | Creating, finding and changing entities |
| [`npc`](#npc) | [Enemy control](menu.md#npc-and-enemy-control) |
| [`bots`](#bots) | [Bots](bots.md) |
| [`world`](#world) | The [World and Camera tabs](world-camera.md), [New Game+ and ghost races](new-game-plus.md) |
| [`picture`](#picture) | How the world looks |
| [`speed`](#speed) | [Speed](menu.md#speed), and the light of lamps |
| [`feel`](#feel) | How the game answers to you |
| [`chaos`](#chaos) | [Chaos mode](chaos-mode.md) |
| [`blood`](#blood) | [Weapon blood](weapon-blood.md), blood and bullet marks on walls |
| [`skins`](#skins) | [Skins and sounds](skins-and-sounds.md), footsteps and echo |
| [`inventory`](#inventory) | [Inventory](inventory.md) |
| `items` | [Custom items](custom-items.md): reading their files, and the hooks that make them work |
| [`stats`](#stats) | [Statistics](statistics.md) |
| [`discord`](#discord) | [The card on Discord](discord.md) |
| [`log`](#log) | What helps with [finding a bug](#finding-a-bug) |
| [`fixes`](#fixes) | [Bug fixes](fixes.md) of the game |

<details>
<summary><b>What each file does</b></summary>

#### core

| File | What it does |
|---|---|
| `graphics.cpp` | The graphics presets |
| `quality.cpp` | Supersampling and max quality |
| `sync.cpp` | Finds out whether the graphics card settings force vertical sync |
| `global.cpp` | The addresses of the game |

#### common

| File | What it does |
|---|---|
| `settings.cpp` | Saved settings |
| `simon.cpp` | Simon |
| `comfort.cpp` | The small options of the Gameplay tab |
| `ui.cpp` | What our own screens have in common |
| `content.cpp` | The page and the command for everything that players add |

#### utils

| File | What it does |
|---|---|
| `gfx*.cpp` | Drawing |
| `catalog.cpp` | The list for the spawn menu |
| `clock.hpp` | Real time |
| `text_utils.hpp` | Text |
| `shader_functions.hpp` | Functions for shaders |
| `file_utils.cpp` | Files and the name of the map |
| `picture_file.cpp` | Turns any picture into one that the game can read |

#### menu

| File | What it does |
|---|---|
| `menu.cpp` | Runs it |
| `menu_rows.cpp` | All rows with their help texts |
| `menu_draw.cpp` | Draws it |
| `menu_glass.cpp` | The Glass style |
| `game_options.cpp` | The tab in the options of the game |
| `main_menu.cpp` | The entry in the pause menu, and what surrounds the Unlockables |
| `own_outfits.cpp` | Finds the outfits of the player and gives their pictures to the game |
| `presence_card.cpp` | The preview of the card on Discord |

#### player

| File | What it does |
|---|---|
| `door_skip.cpp` | Skips the black screen of doors |

#### entities

| File | What it does |
|---|---|
| `entity_commands.cpp`, `entity_editor.cpp`, `entity_info.cpp` | Creating, finding and changing entities |
| `precache.cpp` | Loads models that maps don't have |
| `trigger_viewer.cpp` | Draws triggers and hitboxes |
| `own_entities.cpp` | Makes the [entities of the player](custom-entities.md) |
| `own_entity_files.cpp` | Reads their files |

#### npc

| File | What it does |
|---|---|
| `npc.cpp` | Options, freezing, speed, bodies and respawning |
| `sides.cpp` | Who fights whom, and the multipliers of health and damage |
| `possess.cpp` | Playing as a monster |
| `jumpscares.cpp` | Hides jumpscares |

#### bots

| File | What it does |
|---|---|
| `bots.cpp` | Options, orders and who is there |
| `brain.cpp` | What they see and decide |
| `aim.cpp` | Where they aim and when they shoot |
| `tactics.cpp` | What they know about each enemy |
| `rescue.cpp` | Who helps, who is the bait, and whether they can beat the ones with a saw |
| `carry.cpp` | Their lights and what they bring you |
| `navigation.cpp` | How they get to you |
| `party.cpp` | The players of a co-op game and what they hand to each other |
| `page.cpp` | The page in the main menu |
| `companion.cpp` | The partners in the story. Each is a `monster_generic` that is moved and drawn as a player |
| `talk.cpp` | Names and lines |

#### world

| File | What it does |
|---|---|
| `world.cpp` | Time, light, fog and weather |
| `barriers.cpp` | Doors, walls and cutscenes |
| `coop_scenes.cpp` | The cutscenes of co-op and how they are skipped |
| `maps.cpp` | Chapters and the map browser |
| `campaigns.cpp` | Finds out which campaign and chapter a map belongs to |
| `camera.cpp` | Views, the weapon and the crosshair |
| `highlight.cpp` | The outlines |
| `smooth_monsters.cpp` | The movement of monsters and doors |
| `new_game_plus.cpp`, `ghost_races.cpp` | [New Game+ and ghost races](new-game-plus.md) |

#### picture

| File | What it does |
|---|---|
| `picture.cpp` | The texture filter, the light that comes back from walls, and what the others share |
| `water.cpp` | Draws the water |
| `surroundings.cpp` | Keeps a small picture of the surroundings, for what a mirror shows beyond the screen |
| `ambient_occlusion.cpp` | Works out how dark corners are |
| `layers.cpp` | Lays this shade, wet ground and fog over the picture, and decides which of them is worked out anew in a frame |
| `camera_blur.cpp` | Motion blur and depth of field |
| `final_pass.cpp` | Smooth edges, bloom and contrast |
| `soft_smoke.cpp` | Soft smoke |
| `light_shafts.cpp` | Light shafts and fog |
| `fire_light.cpp` | The light of shots and fire |
| `film_grain.cpp` | Film grain |
| `glowing_eyes.cpp` | Eyes in the dark |
| `eye_faces.hpp` | Where each face has its eyes |
| `sky_dome.cpp` | Smooths the sky straight above |
| `materials.cpp` | How each material shines, and wet blood |
| `wet_ground.cpp` | What wet ground mirrors, and drops on the screen |
| `auto_quality.cpp` | Saves work when the graphics card can't keep up |
| `resolution.cpp` | Draws the world smaller for it |

#### speed

| File | What it does |
|---|---|
| `wall_batches.cpp` | Collects walls and draws them in groups. The light of lamps is here as well |
| `gpu_models.cpp` | The models |
| `shadows.cpp` | The shadows of the flashlight and of lamps |
| `more_memory.cpp` | The 4 GB of memory |
| `startup.cpp` | The intro and the loading picture |
| `preload_maps.cpp` | Reads the maps behind the exits. The list of their files is in `assets/cryoffear/madsimon/map_files.txt` |
| `fast_loading.cpp` | Faster textures and checksums |
| `preload_effects.cpp` | Loads what would stutter later |
| `frame_pacing.cpp` | Waits for the right moment to read the mouse |
| `frame_graph.cpp` | Draws the frame time graph |
| `option_lookups.cpp` | Remembers options by their name while the picture is drawn |
| `mipmaps.cpp` | Makes the smaller pictures of scenery |
| `speed.cpp` | The effect files, and the measurement `smn_frame_times` |

#### feel

| File | What it does |
|---|---|
| `hit_feedback.cpp` | Hit feedback |
| `input_buffer.cpp` | Keeps buttons that were pressed too early |
| `controller.cpp` | The [controller](controller.md) |

#### chaos

| File | What it does |
|---|---|
| `chaos.cpp` | Runs it |
| `events_*.cpp` | The events. Each file holds one or more categories |
| `toolbox*.cpp` | What the events may use |
| `shaders.hpp` | The screen effects |
| `shapes.cpp` | Draws rings and balls in the world |
| `sound_mix.cpp` | Changes the finished sound |

#### blood

| File | What it does |
|---|---|
| `blood.cpp` | Counts hits |
| `blood_paint.cpp` | Paints textures |
| `blood_pictures.cpp` | Displays them |
| `clean_button.cpp` | The button in the inventory |
| `decals.cpp` | Blood and marks of bullets on walls, with pictures from `gfx/decals`: gray 128 leaves the wall as it is |

#### skins

| File | What it does |
|---|---|
| `skins.cpp` | Finds the custom files, chooses what each monster wears and puts it on. The name of the model stays the original one, only its number changes, so saved games work without it |
| `packs.cpp` | Finds the packs and remembers the choice |
| `sounds.cpp` | Exchanges sounds and music |
| `own_sounds.cpp` | The [sounds of the player](custom-sounds.md) |
| `audio_file.cpp` | Makes them readable for the game |
| `footsteps.cpp` | Mixes Simon's footsteps and their echoes into the sound of the engine |
| `echo.cpp` | The echo and the walls for all other sounds |
| `room.hpp` | The echo itself |

#### inventory

| File | What it does |
|---|---|
| `pages.cpp` | Keeps the pages around the six places of the game, and the variants of a weapon |
| `stacks.cpp` | The limits |
| `saved_pages.cpp` | Adds both to saved games |
| `clear.cpp` | Clears and undoes |
| `gear.cpp` | Lists what Simon carries, for New Game+ |
| `panel.cpp` | Draws into the inventory screen |

#### stats

| File | What it does |
|---|---|
| `statistics.cpp` | Counts and keeps the numbers, also for the card on Discord |
| `statistics_page.cpp` | The entry and the page in the main menu |

#### discord

| File | What it does |
|---|---|
| `connection.cpp` | Talks to the Discord app on a thread of its own |
| `presence.cpp` | The statistics, the options and the layouts |

#### log

| File | What it does |
|---|---|
| `session_log.cpp` | The timeline |
| `stutter_log.cpp` | Measures the parts of each frame and writes down the long ones |
| `event_log.cpp` | Shows what entities do |
| `crash.cpp` | Writes the [crash reports](menu.md#when-the-game-crashes) |
| `crash_window.cpp` | Shows them. Windows starts this DLL once more for it, as the game itself is gone then |
| `outside.cpp` | Does the same to wait for the end of the game, and has the memory that both share |
| `black_box.cpp` | Keeps the last minute in there |
| `details.cpp` | Describes everything nearby |
| `problems.cpp` | Looks for bugs, and reads the hidden warnings of the game |
| `report.cpp` | Packs the bug report |
| `text_log.cpp` | Writes files in the background |

#### fixes

| File | What it does |
|---|---|
| `limits.cpp` | More room for objects, effects and sounds |
| `files.cpp` | Gives the game the repaired files of `assets/cryoffear/madsimon/fixed`. `files.txt` there lists the size of each original |

Each fix checks the code of the game first, and stays off if it is not what it expects.

</details>

### The launcher

The launcher is a program of its own in `launcher/src` (`msvc/launcher.vcxproj`). It is built along as `Mad Simon XI Launcher.exe`.

| Option | What it does |
|---|---|
| `-play` | Starts the game at once with the last choice |
| `-continue` | With `-play`: from the newest save |
| `-picture file.png` | Saves its window as a picture |
| `-save 2`, `-open 1`, `-ask` | Written before `-picture`: with the second save, the first list or the question |

`assets/cryoffear/madsimon/places/places.txt` has a line for each tape recorder: the map, where it is, its picture and the name of the place. A save shows the one next to the player.

### Tools

| Script | What it does |
|---|---|
| `tools/test` | Builds the DLL, starts a copy of the game with it and checks things in it. The comments at the top of the scripts explain how |
| `python tools/test/patches.py` | Looks for other code that jumps into the middle of a change, which crashes. Needs the running test copy |
| `python -B tools/test/bugs.py` | Looks in the running test copy whether old bugs have come back. `bugs.py coop` does it with bots. Add a check for each bug that is fixed |
| `python tools/crash/names.py <report.txt>` | Puts the names of functions into a crash report, out of DeCoF and the map file of the same build |
| `bash tools/install.sh` | Puts a build into the Steam game. It keeps the `.map` and `.pdb` of the last 30 builds in `../builds`, for the script above |
| `tools/presence/make_pictures.py` | Makes the icons of the Glass menu and the pictures for [Discord](discord.md#pictures-of-maps) |
| `assets/cryoffear/madsimon/tools/make_icons.py` | Makes the [pictures of weapons](custom-items.md#pictures) |
| `tools/skins` | Makes [skin packs](skins-and-sounds.md#make-a-pack-from-a-mod-that-replaces-files) out of other mods |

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

Each line of the log is `time  KIND  text`:

| Kind | What it is |
|---|---|
| `MAP`, `SCENE`, `EVENT` | Maps, cutscenes, events of Chaos mode |
| `SCREEN`, `HAND`, `OPTION` | Inventory and notes, the weapon in hand, changed options |
| `HURT`, `DEATH`, `BOT` | Damage, deaths, bots |
| `SAVE` | Saved and loaded games |
| `MINUTE` | Frame rate and memory, once a minute |
| `HITCH` | A stop of over 100 ms |
| `GAME`, `WARN` | What the game complains about, and warnings |
| `MARK`, `PICTURE` | F8, and its picture |
| `TRIGGER` | Only in the details |
| `CRASH`, `END` | How the session ended. Without either, it hung or was stopped by force |

To write into the logs from code:

| Function | What it does |
|---|---|
| `Session::Note` | Adds a line |
| `Session::Detail` | Adds a line to the details |
| `BlackBox::Event` | Adds a line that is only written when something goes wrong |
| `Problems::Report` | Writes down a bug together with the last minute |

**Black boxes.** A mark and each bug that is noticed name a file in `cryoffear/blackbox`. It starts with the reason. Then come Simon, the bots and everything within 1000 units, each with what the game believes (`game`), how it should be drawn (`drawn`) and what is in the picture (`picture`). Bugs are often where these differ. After that comes the last minute, line by line.

### Weapon blood textures

The DLL embeds `MadSimonXI/resources/blood.gray` as `BLOOD_MASK`. Keep it at 512 × 512 pixels with one byte per pixel and no file header. Players only need the DLL for this effect.

`resources/nightstick.rle` (`NIGHTSTICK_BLOOD`) says how thick the blood of the nightstick is at stages 2 to 7: six pictures of 1024 × 1024 with one byte per pixel, one after the other, where a run of zeros is a zero and its length. `PaintNightstick` works out the colors. `IsStockNightstick` compares the texture coordinates first, as the blood only fits the model of the game.

These functions in `blood_paint.cpp` paint the weapons:

- **`OnNightstick`** handles both ends of the baton if its model was replaced.
- **`OnAtlas`** paints the axe, branch and shovel directly on their texture sheets so overlapping faces share one pattern.
- **`OnWeapon`** projects stains onto the hammer, pickaxe and dropped models. The pickaxe takes the hammer's path, since it has the same handle: its axis follows the handle up to the head, its size is measured on the handle, and `tip` coats its point.
- **The stock shovel** gets wood and steel detail from `resources/shovel.gray`, a generated 1024 × 1024 luminance map blended with the original shading before any blood is applied.
- **The switchblade** uses `SwitchbladeColor` on its original stage 4 texture.

`blood_pictures.cpp` prepares stages in the background on equip and reuses them when the stage changes.

To check a change, compare both sides at [stages 2, 4 and 7](weapon-blood.md#settings) and check the switchblade separately at stages 5–7.

## Adding an event

Add an entry to the `events_*.cpp` file that fits. It has an id, a name, a category, its length in seconds, flags, a list of variations, and a function that runs every frame. What it sets for a frame is gone when it ends.

Ask `Buttons()` for the keys, not the player himself: the input buffer hides jumps that are pressed in the air. A monster that has just died still has health, so look at its `deadflag` too, as `IsDead` does.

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
