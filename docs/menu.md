[← Back to the README](../README.md)

# Menu

Press **Insert** to open or close it. The panels and sounds come from your own game files, nothing is bundled.

<img src="images/menu.jpg" alt="The spawn menu" width="520">

| Key | Action |
|---|---|
| Arrow keys, mouse | Move |
| Mouse wheel | Scroll three rows in long lists, or one in short lists |
| **Shift** + wheel | Scroll one row |
| Scrollbar | Drag the thumb or click the track to jump |
| **Page Up** / **Page Down** | Move one page |
| **Enter** | Use or open |
| **Tab** | Next tab |
| **Esc** | Back, or close |
| **F4**, right mouse button | [Pin or unpin](#favorites) the row |
| Letters | Search, on the Spawn and Chaos tabs and in the lists of maps |

**Home** hides or shows the info text on the right of the screen, with the menu open or closed. The choice is kept.

## Style

On the **Setup** tab, **Menu style** switches between **Default**, dark and gritty, and **Glass**, a rounded window with the tabs on the left and a help line below every option. Everything works the same in both, and the colors of **Menu theme** apply to both.

<img src="images/glass-weapons.png" alt="The weapons in the Glass style, as tiles with pictures" width="620">

In Glass, weapons, ammunition and items are tiles. The arrow keys move between them, **Enter** spawns one and **Shift+Enter** puts it into the inventory. The right mouse button pins it.

**Weapon pictures** chooses how they look: **Inventory** is tilted with a soft shadow, **Studio** is bright and from the side, **From the game** uses the pictures of the game itself. [Your own weapons](custom-items.md#pictures) get theirs with a script.

## Finding and adjusting cheats

<img src="images/weapon-sliders.png" alt="Weapons tab in Amber with fire rate set to 3 and F2 to bind a key" width="480">

Press **Ctrl+F** or **F3** in the menu and type a name. Search includes inventory controls, spawn entries and chaos events. **Esc** leaves search. On a slider, drag the bar to change the value immediately or use the arrow keys for single steps.

When **F2 Bind key** appears above a description, press **F2** and then the key you want. **Delete** clears the binding and **Esc** cancels. With the menu closed, a bound key toggles the cheat or steps a multiplier up by one and wraps back to 1 at its limit. Choose unused keys to avoid replacing a game action.

On the **Setup** tab, **Active cheats overlay** uses a small upper-right counter. **Compact** briefly shows names after a change. **List** keeps up to six names visible. **Menu theme** changes the menu and overlay accents between Crimson, Amber, Frost and Jade. Bindings, overlay preference and theme persist between sessions.

**Reset all cheats** disables gameplay cheats and the options of the World and Camera tabs, restores the multipliers, stops chaos events and releases grabbed or frozen entities. It keeps your items, hotkeys, theme and overlay preference. It cannot undo earlier actions such as spawning or removing entities.

## Player controls

![Player tab with its categories and the health editor](images/player-controls.png)

In single player, drag **Health editor** or use the arrow keys for one HP at a time. This sets HP once. Use **Infinite health** to keep it from dropping.

**Movement speed**, **Sprint speed**, **Jump height** and **Player scale** use percentages. Set them to 100 for normal play. Half-Life movement has no sprint. Scale changes the third-person model and eye level while keeping the original collision box.

**No slowdown** removes the injury penalty. **No fall damage** protects against hard landings. **Infinite flashlight** keeps the handheld light charged. **No breathing** mutes heavy breathing without changing stamina.

Press **F2** on either movement action to bind a key. Use **Unstuck** to search nearby for clear ground. **Teleport to crosshair** moves you beside a visible surface. Aim at the floor for a safe landing. Walls can leave you in midair and map triggers still work.

[Console commands and ranges](commands.md#player)

## Other keys

No Insert key, or only with Fn? Choose another one:

1. Open the menu. If you cannot, type `smn_menu` into the console.
2. Go to **Menu key** on the Setup tab and press **Enter**.
3. Press the key you want. **Esc** cancels.

**Info text key** on the Setup tab works the same way. Letters, digits and the keys of the menu itself cannot be used. A key you choose no longer does anything else in the game, so leave out F5 and F9 if you use quick save.

## Favorites

<img src="images/favorites.png" alt="Favorites tab with two cheats, two sliders and a monster" width="480">

Pin what you use often and it appears on the **Favorites** tab. Select a row on any tab or in the search and press **F4**, or click it with the right mouse button. The same again removes it. Pinned rows have a small square in front of them.

- Cheats, sliders, actions, things to spawn, chaos events, maps and whole pages can be pinned. They work on the **Favorites** tab as they do on their own one. **Esc** leads back from a page that you opened there.
- Favorites are in the order you pinned them, and are kept in `madsimon_favorites.txt` for the next time you play.
- "Not here now" means that the row exists only at times, like the ones for the entity in front of Simon.
- The questions before something is cleared can't be pinned, only the page that asks.

## Tabs

| Tab | Contents |
|---|---|
| **Favorites** | [What you have pinned](#favorites) |
| **Player** | The [inventory](inventory.md), [health and protection, movement, teleportation and saved positions](#player-controls), the size of Simon |
| **Weapons** | Shortcuts to weapons and ammunition, infinite ammo, full auto, recoil and spread, damage, melee, [blood stage](weapon-blood.md), and how the weapon is held |
| **Spawn** | [Create things](#spawn-menu), several at once, and repeat what you have created before |
| **Entity** | [Control enemies](#npc-and-enemy-control), select, inspect, carry, freeze, move and turn |
| **World** | [Endings, placement randomizer, chapters, maps, time, gravity, light, fog, weather and doors](world-camera.md#world) |
| **Camera** | [Views, photo mode, crosshair, highlights](world-camera.md#camera), triggers and hitboxes |
| **Chaos** | [Chaos mode](chaos-mode.md) |
| **Setup** | [Presets](#presets), reset, [custom content](#custom-content), [skins and sounds](#skins-and-sounds), theme and keys of the menu, info text, event log, [speed](#speed), mouse and vertical sync |

Every tab is sorted into categories. The number at the right says how many options are inside. **Enter**, or **Left** and **Right**, closes and opens one, and the menu remembers it. The search looks into all of them.

## Presets

**Setup → Presets** has eight places for your cheats and options. Open one to **save** everything as it is now, **load** it, give it a **name** or **delete** it. Loading also switches off what was off when you saved it. Keys, the theme and the overlay are not a part of it. The files are in `cryoffear/madsimon_presets` and can be copied to another PC.

Options that change how the game itself plays are not in here, but in the game's own menu under **Options → Gameplay**: [Half-Life movement, the bunny hop speed cap, door fades](movement.md) and [weapon blood](weapon-blood.md).

## Speed

**Setup → Speed** makes the game need less processor time. The picture stays the same. For the graphics card there are the [presets](world-camera.md#graphics-presets).

| | |
|---|---|
| **Soft wall highlights** | Softens bright reflections that move over glossy tiles as you turn. Uses the existing high-quality specular pass with Faster walls enabled. On by default. |
| **Faster walls** | Draws walls, fences and leaves in large groups, and their light on the graphics card. Helps most with lamps, the flashlight and night vision. On by default. |
| **Faster models** | The graphics card moves and lights monsters and weapons. On scenery such as scattered papers, light falls across the surface and fades briefly when the last lamp disappears. Helps most in a crowd. On by default. |
| **Less input delay** | Reads the mouse and the keys as late as possible, just before the picture is needed, and never lets finished pictures wait in a line. When the graphics card is the limit, the way from the mouse to the picture took 20 instead of 30 ms on one PC. Where frames would come too late because of it, it stays off for a while. On by default. |
| **Frame time graph** | A small panel at the top left: the time of the last pictures, how much the graphics card and the processor need, the way from the mouse to the picture, and which effects cost the most. It also says when the graphics card settings force vertical sync on or off, and when the resolution is lowered. Off by default. |
| **Steady distance** | Trees and other things far away use smaller versions of their pictures, so they flicker less while you move. Requires Faster models. On by default. |
| **Full speed in background** | The game keeps its frame rate while another window is in front. Without it, the game slows down to about 30 frames per second there. When the window is minimized, it always rests. Off by default. |
| **Stutter log** | Writes down every frame that takes much longer than the others: where you were, what the processor and the graphics card did, which files were loaded, which effects took the longest, how many monsters, bots and wet blood were nearby, and the most likely reason. The file is `cryoffear/madsimon_stutters.txt` and stays small. Send it along when you report stutters. On by default. |
| **Session log** | Writes down what happens and when: maps, cutscenes, chaos events and when their name was shown, damage and deaths and who did it, the weapon in hand, changed options, long hitches, saved and loaded games, bots that go down or come back, problems that the game reports, also those that it only shows its developers, and once a minute the frame rate and the free memory. It also works in the main menu and as a guest in co-op, where only what you see is known. It notices bugs by itself and writes them down with the last minute: a screen that stays black, Simon held still or inside of a wall, keys that do nothing, monsters in front of you that are not drawn, bodies that vanish, missing models and animations, bots that can't get to you, little memory and a map that is almost full. The file is `cryoffear/madsimon_session.txt`. `madsimon_details.txt` next to it has what each bot does and why, and every door, trigger and scene that the map starts. See [Finding a bug](development.md#finding-a-bug). Both are written in the background. On by default. |
| **Black box** | Remembers the last minute, ten times a second: where Simon and the things close to him were, their animations, the keys of the game that you held, what was heard and fired. It stays in memory, and is only written into `cryoffear/blackbox` when you press the key below, when the game crashes, or when the tool notices a bug. What you type is never in it. On by default. |
| **Something is wrong key** | F8. Press it when you see a bug, also a moment later. It takes a picture, writes the last minute and the next three seconds into a file of its own, with everything nearby and how it is drawn, and the place, what you carry, the lamps, the running chaos events and all changed options into the session log. |
| **Make a bug report** | Puts the logs, crash reports, black boxes, options and the last four pictures into one zip file in `cryoffear/bugreports` and shows it in the Explorer, ready to send. The names of the players, of your computer and of its user, Steam numbers and network addresses are covered with stars. Pictures are as they are, so look at them first. Nothing is sent by itself. |
| **Quick start** | Any key or click skips the intro, and the loading picture shows at once instead of being painted for seconds. The game reads both before the tool is loaded, so this swaps two small text files, `media/StartupVids.txt` and `resource/BackgroundLoadingLayout.txt`, and keeps the real ones next to them as `.original.txt`. It works from the second start on. Off puts them back. `-novid` still leaves the intro out. On by default. |
| **Faster map changes** | While you play, the maps behind the exits are read in the background, slowly and only with enough free memory. Going through an exit then takes less than a second in our test instead of up to two. On by default. |
| **4 GB of memory** | The game normally stops at 2 GB, which can mean crashes and black textures. This changes one flag in `cof.exe` and works from the next start. Press it again to undo it. When Steam checks the files of the game, it goes back to 2 GB. |

**When vertical sync is forced.** The settings of the graphics card can decide about vertical sync, whatever the game wants. If they force it on, a picture that comes a moment too late waits for a whole refresh, and slow places stutter more. The tool tests this once after the start, for a third of a second, and tells you. To change it on NVIDIA: NVIDIA Control Panel → Manage 3D settings → Program Settings → Cry of Fear → Vertical sync → Use the 3D application setting.

If something looks wrong, switch off the first two and tell us. [What they bring](fixes.md#speed-and-memory) has numbers.

## When the game crashes

A window says what went wrong, where, and what may help. It can copy the report, open its folder or start the game again.

The reports are in `cryoffear/crashes`, the last ten of them. Each one has a text to read and a `.dmp` file for a debugger. The text has the place in the code, the map, the memory, the graphics card, the changed options and the last lines of the console. Your Windows user name is left out of the text, but the `.dmp` file is a copy of parts of the memory and may still have it. Nothing is sent anywhere.

Some crashes give a game no chance to say anything. So a small second process (`rundll32.exe`) waits for its end, and writes the report then. It uses no processor time and ends together with the game. Next to each report is the last minute before the crash, as `.blackbox.txt`. A crash while the game is being closed gets a report, but no window, as nothing is lost.

If the game stands still for 25 seconds, the same window opens with the choice to end it, to end and restart it, or to keep waiting. It closes by itself when the game goes on.

`-nocrashreport` in the launch options turns all of this off.

## Skins and sounds

**Setup → Skins and sounds** switches the monsters, the music and the weapon sounds between the original ones and your packs, or mixes the monsters. [Skins and sounds](skins-and-sounds.md) says where the files go.

## Custom content

**Setup → Custom content** shows everything that you have added: [skin packs](skins-and-sounds.md#packs), [sounds](custom-sounds.md), [outfits](outfits.md#your-own-outfits) and [entities](custom-entities.md), and what is wrong with a file that does not work. **Look at all files again** takes in new files without a restart, **Open the folder** shows it in the Explorer.

<img src="images/custom-content.jpg" alt="The page Custom content" width="420">

## NPC and enemy control

Open **Entity → NPC and enemy control**. It only works in single player. With everything off or at x1, the game is as it was.

| For everybody | What it does |
|---|---|
| Freeze all enemies | Nobody moves or thinks. They can still be hurt, and scenes go on |
| Disable enemy spawning | No new monsters. Some fights of the story wait for theirs: turn it off again if nothing happens |
| Everyone's side | **Normal**, **Passive** (leave you alone), **Allied** (fight the others for you) or **Two teams** (fight each other) |
| Enemy health, speed, damage | Multipliers. Your own damage is in **Weapons** |
| Enemy health bars | Over everybody you can see. Green ones are passive or allied, blue ones are team B |
| Keep corpses | Bodies stay instead of disappearing after 20 seconds |
| Disable jumpscares | Hides the sudden figures of the maps and silences their screams. Doors and events still work. Scares made in another way, such as a monster that attacks or music, stay |

The other rows are for one enemy: the one you selected with **Select enemy**, or else the one you look at.

| For one | What it does |
|---|---|
| Possess enemy | You control it: walk, run, and **attack** with the fire key. The **use** key brings you back to Simon, who can not be hurt meanwhile. Bosses work as well: they walk or fly and use their own attacks. The help on the screen says how. Not for those in a scene |
| Freeze enemy | Stops only this one |
| Side of enemy | Normal, Passive, Allied, Team A or Team B |
| Turn enemy to you | Makes it look at you |
| Respawn last killed, all killed | They come back where they were first, if nobody stands there. Only those killed since you entered the map, and no bosses |

Sides are kept in your saved games. **Everybody back to normal** takes them back.

## Spawn menu

<img src="images/spawn-preview.gif" alt="The Spawn tab with a turning 3D preview of a Glock, a Slower and the Sawrunner" width="620">

Highlight a spawn entry to see a rotating 3D preview beside the menu. It reads the installed model and texture, and shows the parts that the game shows. Entries without a usable model keep their existing artwork when available.

| Category | Entries |
|---|---|
| Weapons | 33 including aliases and variants |
| Ammunition | 10 |
| Monsters and entities | 32 |
| Items | 15 with the Medkit installed |
| Miscellaneous | 35 |
| Quest items | 65 with the original campaigns installed |

The menu checks your installation, so counts can vary. Weapons, ammunition and items show a small picture in the list and a larger one beside the description. The pictures come from the inventory scripts or the actual pickup models, including the night vision mask.

- **Enter** creates it where you are looking.
- **Quantity** creates up to 20 at once. They stand around that place, as many as fit.
- **Recently spawned** keeps the last eight things you have created, also for the next time you play. **Spawn the last one again** can have a key with **F2**.
- **Right** or a click on the small picture puts a weapon or an item straight into your inventory.
- **Weapons** includes the Pickaxe, Shovel, Browning HP and the AK-47 from Out of It. The [three heavy melee weapons](inventory.md#heavy-melee-weapons) fit together in regular slots. Turn on [Unlimited inventory](inventory.md#unlimited-inventory) to carry the AK-47 and M16 together.
- **Items** includes the Old flashlight and the Doctor and Simon lanterns. Character variants change the first-person model and keep the base weapon's stats.
- **Quest items** lists keys and puzzle pieces by inventory name. Search by script name to distinguish similar items. Spawning one does not replay its original map triggers.
- **Items → Medkit** heals like a syringe. It needs the [asset files](../assets/cryoffear).
- Medkits and syringes share one inventory stack, unless one of the options for the [inventory](inventory.md) is on. Without them, pick up the Medkit first to see its name, icon and animation. If you already have syringes, use or drop them first.
- [Your own weapons and items](custom-items.md) are listed here, too.
- Expand **Your own** and highlight a [custom entity](custom-entities.md) to see its textures and moving pose. Enter spawns it.
- In **Monsters and entities**, use Left and Right to browse skins from the active packs. The preview shows the name of the skin and a short [story](skins-and-sounds.md#after-hours) about it. Browsing leaves the spawn roll unchanged. Citalopram is a map model with a preview only.
- **Undo** removes the last thing you created, then the one before.
- Every weapon can be used before it is unlocked, including the TMP and the MP5.

The roof boss is left out because it crashes every map except its own.

## Commands

| Command | What it does |
|---|---|
| `smn_reset_cheats` | Reset active gameplay cheats and multipliers. |
| `smn_preset_save 1`, `smn_preset_load 1` | Saves or loads a preset, 1 to 8. |
| `smn_active_cheats` | 0 off, 1 compact, 2 list. |
| `smn_menu_theme` | 0 Crimson, 1 Amber, 2 Frost, 3 Jade. |
| `smn_menu` | Opens or closes the menu. |
| `smn_menu_key` | Virtual key code of the menu key. Default is `45` (Insert), `0` disables it. Easier to set in the menu. |
| `smn_info_key` | Virtual key code of the key for the info text. Default is `36` (Home), `0` disables it. |
