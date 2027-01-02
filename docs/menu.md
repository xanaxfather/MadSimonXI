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

**To find something:** press **Ctrl+F** or **F3** in the menu and type a name. It finds inventory controls, spawn entries and chaos events as well. **Esc** leaves the search.

**To change a slider:** drag the bar, or use the arrow keys for single steps.

**To give a cheat a key:** when **F2 Bind key** appears above its description, press **F2** and then the key you want. **Delete** removes the key and **Esc** cancels. Choose a key that the game doesn't use.

With the menu closed, the key switches the cheat on or off. A multiplier goes up by one each time, and back to 1 after its limit.

**To see what is on:** **Active cheats overlay** on the **Setup** tab shows a small counter at the upper right. **Compact** briefly shows names after a change. **List** keeps up to six names visible. **Menu theme** changes the colors of the menu and the overlay: Crimson, Amber, Frost or Jade. All of this is remembered.

**To switch everything off:** **Reset all cheats** disables the gameplay cheats and the options of the World and Camera tabs, restores the multipliers, stops chaos events and releases grabbed or frozen entities. Your items, keys, theme and overlay stay. It can't undo what has already happened, such as spawned or removed entities.

## Player controls

![Player tab with its categories and the health editor](images/player-controls.png)

In single player, drag **Health editor** or use the arrow keys for one HP at a time. This sets HP once. Use **Infinite health** to keep it from dropping.

**Movement speed**, **Sprint speed**, **Jump height** and **Player scale** use percentages. Set them to 100 for normal play. Half-Life movement has no sprint. Scale changes the third-person model and eye level while keeping the original collision box.

**No slowdown** removes the injury penalty. **No fall damage** protects against hard landings. **Infinite flashlight** keeps the handheld light charged. **No breathing** mutes heavy breathing without changing stamina.

- **Unstuck** looks for clear ground nearby.
- **Teleport to crosshair** moves you to the surface you look at. Aim at the floor for a safe landing, as a wall can leave you in midair. Triggers of the map still work.

Press **F2** on either one to give it a key.

[Console commands and ranges](commands.md#player)

## Other keys

If your keyboard has no Insert key, or only together with Fn, choose another one:

1. Open the menu. If you cannot, type `smn_menu` into the console.
2. Go to **Menu key** on the Setup tab and press **Enter**.
3. Press the key you want. **Esc** cancels.

**Info text key** on the Setup tab works the same way.

- Letters, digits and the keys of the menu itself can't be used.
- The key you choose no longer does anything else in the game. Leave out F5 and F9 if you use quick save.

## Favorites

<img src="images/favorites.png" alt="Favorites tab with two cheats, two sliders and a monster" width="480">

Pin what you use often, and it appears on the **Favorites** tab. Select a row and press **F4**, or click it with the right mouse button. Do the same again to remove it. Pinned rows have a small square in front of them.

- Cheats, sliders, actions, things to spawn, chaos events, maps and whole pages can be pinned. They work on the **Favorites** tab as they do on their own one. **Esc** leads back from a page that you opened there.
- Favorites are in the order you pinned them, and are kept in `madsimon_favorites.txt` for the next time you play.
- "Not here now" means that there is nothing to use it on at the moment. A row for the entity in front of Simon needs an entity there, for example.
- A question such as "Clear everything?" can't be pinned. Pin the page that asks it.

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

**Setup → Presets** has eight places for your cheats and options. Open one to **save** everything as it is now, **load** it, give it a **name** or **delete** it.

- Loading also switches off what was off when you saved.
- Keys, the theme and the overlay are not a part of it.
- The files are in `cryoffear/madsimon_presets`. You can copy them to another PC.

Options that change how the game itself plays are not in here, but in the game's own menu under **Options → Gameplay**: [Half-Life movement, the bunny hop speed cap, door fades](movement.md) and [weapon blood](weapon-blood.md).

## Speed

**Setup → Speed** makes the game need less processor time. The picture stays the same. For the graphics card there are the [presets](world-camera.md#graphics-presets).

### For more frames per second

| Option | What it does | Default |
|---|---|---|
| **Faster walls** | Draws walls, fences and leaves in large groups, and lets the graphics card do their light. Helps most with lamps, the flashlight and night vision | On |
| **Faster models** | Lets the graphics card move and light monsters and weapons. Helps most in a crowd. Light also falls more smoothly on scenery, such as scattered papers | On |
| **Full speed in background** | Keeps the full frame rate while another window is in front. Without it, the game slows down to about 30 frames per second there. A minimized game always rests | Off |

### For a smoother picture

| Option | What it does | Default |
|---|---|---|
| **Less input delay** | The game reacts sooner to your mouse and keys: after 20 instead of 30 ms on one PC, where the graphics card was the limit. It pauses itself when it would make frames late | On |
| **Steady distance** | Trees and other things far away flicker less while you move. Needs Faster models | On |
| **Soft wall highlights** | Softer reflections on glossy tiles as you turn. Needs Faster walls and the game's high-quality specular lighting | On |

### For faster loading

| Option | What it does | Default |
|---|---|---|
| **Quick start** | Any key or click skips the intro, and the loading picture shows at once. Works from the second start on | On |
| **Faster map changes** | Reads the next maps in the background while you play. An exit then takes less than a second in our test, instead of up to two | On |
| **4 GB of memory** | The game normally stops at 2 GB, which can mean crashes and black textures. Works from the next start. Press it again to undo it | Off |

These two change files of the game:

- **Quick start** swaps two small text files, `media/StartupVids.txt` and `resource/BackgroundLoadingLayout.txt`, as the game reads them before the tool is loaded. The real ones stay next to them as `.original.txt`, and switching it off puts them back. `-novid` still leaves the intro out.
- **4 GB of memory** changes one flag in `cof.exe`. When Steam checks the files of the game, it goes back to 2 GB.

### For finding out what went wrong

| Option | What it does | Default |
|---|---|---|
| **Something is wrong key** | Press it when you see a bug, also a moment later. It takes a picture and writes down what is going on | F8 |
| **Make a bug report** | Packs everything that helps into one zip file, ready to send | |
| **Frame time graph** | A small panel at the top left. It shows how long each picture takes, and what costs the most | Off |
| **Stutter log** | Writes down every frame that takes much longer than the others, and the most likely reason | On |
| **Session log** | Writes down what happens in the game, and when | On |
| **Black box** | Remembers the last minute, in case something goes wrong | On |

**To report a bug:** press **F8** when you see it, then choose **Make a bug report** and send the zip file. Nothing is sent by itself.

<details>
<summary><b>What is written down, and where</b></summary>

- **Something is wrong key:** the last minute and the next three seconds go into a file of their own, with everything nearby and how it is drawn. The session log gets the place, what you carry, the lamps, the running chaos events and all changed options.
- **Make a bug report:** the zip file is in `cryoffear/bugreports`, and the Explorer shows it to you. It holds the logs, crash reports, black boxes, options and the last four pictures. The names of the players, of your computer and of its user, Steam numbers and network addresses are covered with stars. Pictures are as they are, so look at them first.
- **Frame time graph:** the time of the last pictures, how much the graphics card and the processor need, and how long it takes from the mouse to the picture. It also says when the graphics card settings force vertical sync on or off, and when the resolution is lowered.
- **Stutter log:** `cryoffear/madsimon_stutters.txt`, which stays small. For each long frame it has where you were, what the processor and the graphics card did, which files were loaded, which effects took the longest, and how many monsters, bots and wet blood were nearby. Send it along when you report stutters.
- **Session log:** `cryoffear/madsimon_session.txt`. It has maps, cutscenes, chaos events, damage and deaths, weapons, changed options, long hitches, saved and loaded games, bots that go down, problems that the game reports, and once a minute the frame rate and the free memory. `madsimon_details.txt` next to it has what each bot does and why, and every door, trigger and scene that the map starts. It also works in the main menu and as a guest in co-op, where only what you see is known. Both files are written in the background.
- **Bugs that the session log notices by itself:** a screen that stays black, Simon held still or inside of a wall, keys that do nothing, monsters that are not drawn, bodies that vanish, missing models and animations, bots that can't get to you, little memory, and a map that is almost full. Each is written down with the last minute.
- **Black box:** ten times a second it notes where Simon and the things close to him are, their animations, the keys of the game that you hold, and what is heard and fired. This stays in memory. It is only written into `cryoffear/blackbox` when you press the key, when the game crashes, or when the tool notices a bug. What you type is never in it.

To read these files, see [Finding a bug](development.md#finding-a-bug).

</details>

### When vertical sync is forced

The settings of your graphics card can force vertical sync on. A picture that comes a moment too late then waits for a whole refresh of the screen, and slow places stutter more. The tool tests this once after the start, for a third of a second, and tells you.

To change it on NVIDIA:

1. Open the NVIDIA Control Panel and choose **Manage 3D settings → Program Settings**.
2. Choose **Cry of Fear**.
3. Set **Vertical sync** to **Use the 3D application setting**.

### If something looks wrong

Switch off **Faster walls** and **Faster models**, and tell us. [What they bring](fixes.md#speed-and-memory) has numbers.

## When the game crashes

A window says what went wrong, where, and what may help. It can copy the report, open its folder or start the game again.

The last ten reports are in `cryoffear/crashes`. Nothing is sent anywhere. Each one has:

- **A text to read**: the place in the code, the map, the memory, the graphics card, the changed options and the last lines of the console. Your Windows user name is left out.
- **A `.dmp` file** for a debugger. It is a copy of parts of the memory, so your Windows user name may still be in it.
- **A `.blackbox.txt`** with the last minute before the crash.

Some crashes leave the game no time to say anything. So a small second process (`rundll32.exe`) waits beside it and writes the report then. It uses no processor time and ends together with the game. A crash while you are closing the game gets a report, but no window, as nothing is lost.

If the game stands still for 25 seconds, the same window lets you end it, restart it, or keep waiting. It closes by itself when the game goes on.

`-nocrashreport` in the launch options turns all of this off.

## Skins and sounds

**Setup → Skins and sounds** switches the monsters, the music and the weapon sounds between the original ones and your packs. Monsters can also be a mix of both. [Skins and sounds](skins-and-sounds.md) explains how to add a pack.

## Custom content

**Setup → Custom content** shows everything that you have added, and says what is wrong with a file that does not work:

- [Skin packs](skins-and-sounds.md#packs)
- [Sounds](custom-sounds.md)
- [Outfits](outfits.md#your-own-outfits)
- [Entities](custom-entities.md)

**Open the folder** shows where your files go. After you add or change one, **Look at all files again** takes it in without a restart.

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
| Disable jumpscares | Hides the sudden figures of the maps and silences their screams. Doors and events still work. Other scares stay, such as music or a monster that attacks |

The other rows are for one enemy: the one you selected with **Select enemy**, or else the one you look at.

| For one | What it does |
|---|---|
| Possess enemy | You control it: walk, run, and **attack** with the fire key. The **use** key brings you back to Simon, who can't be hurt meanwhile. Bosses work as well, with their own attacks. The help on the screen says how. Enemies in a scene can't be possessed |
| Freeze enemy | Stops only this one |
| Side of enemy | Normal, Passive, Allied, Team A or Team B |
| Turn enemy to you | Makes it look at you |
| Respawn last killed, all killed | Brings them back to where they were first, if nobody stands there. Only those killed since you entered the map, and no bosses |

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
- **Recently spawned** keeps the last eight things you have created, also for the next time you play. Press **F2** on **Spawn the last one again** to give it a key.
- **Right** or a click on the small picture puts a weapon or an item straight into your inventory.
- **Weapons** includes the Pickaxe, Shovel, Browning HP and the AK-47 from Out of It. The [three heavy melee weapons](inventory.md#heavy-melee-weapons) fit together in regular slots. Turn on [Unlimited inventory](inventory.md#unlimited-inventory) to carry the AK-47 and M16 together.
- **Items** includes the Old flashlight and the Doctor and Simon lanterns. Character variants change the first-person model and keep the base weapon's stats.
- **Quest items** lists keys and puzzle pieces by inventory name. Search by script name to distinguish similar items. Spawning one does not replay its original map triggers.
- **Items → Medkit** heals like a syringe. It needs the [asset files](../assets/cryoffear).
- Medkits and syringes share one stack, unless one of the options for the [inventory](inventory.md) is on. If you already carry syringes, use or drop them first. Otherwise the Medkit looks like one of them.
- [Your own weapons and items](custom-items.md) are listed here, too.
- Expand **Your own** and highlight a [custom entity](custom-entities.md) to see its textures and moving pose. Enter spawns it.
- In **Monsters and entities**, use Left and Right to look at the skins of the active packs. The preview shows the name of each and a short [story](skins-and-sounds.md#after-hours) about it. What you spawn still gets a random look. Citalopram is a map model with a preview only.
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
