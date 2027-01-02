[← Back to the README](../README.md)

# Commands

Open the console and type them in. To look for one, type `find` and a part of its name.

- **Playing:** [player](#player) · [weapons](#weapons) · [movement and view](#movement-and-view) · [campaign and placement](#campaign-and-placement) · [entities](#entities) · [world and camera](#world-and-camera) · [bots](#bots) · [general](#general)
- **Your files:** [your own content](#your-own-content)
- **Picture and sound:** [presets and quality](#graphics-presets-and-quality) · [light and shadows](#light-and-shadows) · [water, weather and air](#water-weather-and-air) · [movement and blood](#movement-of-the-picture-and-blood) · [echo, footsteps and reloads](#echo-footsteps-and-reloads)
- **Speed and bugs:** [speed and frame rate](#speed-and-frame-rate) · [logs and bug reports](#logs-and-bug-reports) · [measuring and testing](#measuring-and-testing)

Other pages have their own lists: [menu](menu.md#commands), [inventory](inventory.md#commands), [chaos mode](chaos-mode.md#commands), [Discord profile](discord.md#commands), [practice tools](practice-tools.md).

`noclip`, `god` and `notarget` work as well. With `god` nothing can kill Simon: not the grab of the Taller, the chainsaw of the Sawer, or the sledgehammer of the book Simon. It stays on while you climb ladders. Only `kill` and the weapons that end it yourself still work.

<img src="images/god-mode.gif" alt="The Sawer attacks Simon twice: without god mode he dies, with it he stands through every swing" width="820">

**"1 by default"** usually means that it is on. To switch it off, type the name and `0`, like `smn_bloom 0`.

## Player

| Command | What it does |
|---|---|
| `give` | Gives the player an item. Example: `weapon_rifle`. Works for every weapon, also before it is unlocked, and for the TMP and the MP5, which the game otherwise keeps for its donators. |
| `hurtme` | Deals damage to the player. |
| `smn_nofear` | Meant to stop Simon's breathing in the forest scene. |
| `smn_infinite_stamina` | Infinite stamina. |
| `smn_stamina_recovery` | How fast stamina comes back in percent, 50 to 400. 150 by default, 100 is the original. The pause after you used all of it gets shorter as well. |
| `smn_infinite_health` | Infinite health. |
| `smn_health [1-100]` | Shows your health, or sets it once. Maps that limit your health still do. |
| `smn_move_speed` | Walking speed, 25–300 percent. |
| `smn_sprint_speed` | Sprint speed, 25–300 percent. Requires normal Cry of Fear movement. |
| `smn_jump_height` | Jump height, 25–400 percent of the normal jump. |
| `smn_no_fall_damage` | Prevent landing damage. Map hazards still apply. |
| `smn_infinite_flashlight` | Keep the handheld flashlight at full charge. The phone follows story events. |
| `smn_no_breathing` | Mute local player breathing and exhaustion sounds. Stamina still runs down. |
| `smn_no_slowdown` | Ignore the walking speed penalty at low health. |
| `smn_player_scale` | Scale the local player model and camera height, 50–200 percent. Collision stays unchanged. |
| `smn_unstuck` | Moves you to the nearest clear place within 256 units. |
| `smn_teleport` | Moves you to the surface under the crosshair, if there is room. |

## Weapons

| Command | What it does |
|---|---|
| `smn_damage_multiplier` | How much damage your weapons do to monsters, from 0 to 100 times. 1 by default. Single player only. |
| `smn_one_hit_kills` | `1`: every hit kills, whatever the multiplier says. Monsters that the story protects can still survive. |
| `smn_no_recoil` | Shots no longer push your aim up. Other camera effects can still play. |
| `smn_no_spread` | Fire along the aim direction, including all shotgun pellets. |
| `smn_no_reload` | Shots don't use up the magazine. An empty gun has to be loaded once first. |
| `smn_full_auto` | Hold fire to keep shooting with semi-automatic guns. With two weapons, primary fire is the left hand and secondary the right. |
| `smn_weapon_stats` | Shows numbers for testing: melee swings, how far the last one reached, and extra hits through walls and monsters. |
| `smn_infinite_penetration` | Bullets go through walls and monsters, as far as the weapon normally shoots. |
| `smn_melee_speed` | Melee animation and attack speed from 1 to 5, including dual wield. Default is 1. |
| `smn_melee_reach` | Multiply melee range by 1 to 10. Walls still stop swings. |
| `smn_fire_rate` | Divide the primary shot delay by 1 to 10. Default is 1. Animations can still limit the rate. |
| `smn_infinite_ammo` | Infinite ammo. |
| `smn_weapon_blood` | [Blood on every melee weapon](weapon-blood.md), on by default. `0` switches it off. |
| `smn_clean` | Wipe the blood off your equipped melee weapon. |
| `smn_blood` | Shows how bloody the weapon in your hand is. `smn_blood 1` cleans it, `smn_blood 7` is the most. |
| `smn_always_first_deploy` | Always plays the animation of drawing a weapon for the first time. |

## Movement and view

| Command | What it does |
|---|---|
| `smn_noviewpunch` | Disables view shaking, including camera shake from jumping or side dashing. |
| `smn_bhop` | When set to `1`, jumps for you for as long as you hold the key. |
| `smn_bhop_cap` | When set to `1`, the game limits the speed of bunny hopping again. |
| `smn_hl_movement` | When set to `1`, you [move like in Half-Life 1](movement.md). |
| `smn_door_skip` | When set to `1`, doors have no black screen. |
| `m_rawinput` | Raw mouse input: the movement comes straight from the mouse, without the speed and acceleration of Windows. Also under **Options → Gameplay**. |
| `smn_hit_feedback` | 2 by default. What a hit looks and feels like. 0: as in the game, 1: weak, 2: normal, 3: strong. |
| `smn_input_buffer` | 1 by default. A reload, jump, attack or dodge that is pressed a moment too early still happens. |
| `smn_pad` | 1 by default. [Controllers](controller.md). |
| `smn_pad_speed` | 1 by default. How fast the right stick turns. |
| `smn_pad_invert` | 1: push the right stick up to look down. |
| `smn_pad_aim_help` | 1 by default. The right stick turns slower while the crosshair is on an enemy. |
| `smn_pad_rumble` | 1 by default. Strength of the vibration, 0 turns it off. |
| `smn_crouch`, `smn_sprint`, `smn_quickturn` | Crouch until you press again, sprint until you stop, and turn around. Made for the controller, but you can bind them to keys too. |
| `smn_feel` | Shows how many hits and early buttons were counted. |

## Campaign and placement

| Command | Effect |
|---|---|
| `smn_ending` | Shows which ending you are heading for, and the choices behind it. Add a number from 1 to 5 to change it, in the main campaign. |
| `smn_unlock_progress` | Print the unlock flags, and those that the page of the game shows. Main Menu → Unlockables → Information shows the named rewards. |
| `smn_random_items`, `smn_random_enemies` | `1` shuffles items or enemies on every new map, `0` stops it. |
| `smn_reshuffle items`, `smn_reshuffle enemies` | Shuffles the current map once. |

## Entities

`smn_npc` controls the selected enemy, or the one you look at. Append `all` for the whole map, except for bosses and actors of scenes.

| Command | What it does |
|---|---|
| `smn_npc freeze`, `resume` | Stops it, or lets it go on |
| `smn_npc normal`, `passive`, `ally`, `team_a`, `team_b` | Its side |
| `smn_npc face` | Turns it to you |
| `smn_npc possess` | Control it, or return to Simon |
| `smn_npc respawn [all]` | Brings back the last one you killed on this map, or all |
| `smn_npc list` | All enemies with health, side and position |

| Variable | Default | What it does |
|---|---|---|
| `smn_npc_freeze` | 0 | Freezes all enemies |
| `smn_npc_no_spawn` | 0 | No new enemies |
| `smn_npc_sides` | 0 | 1: passive, 2: allied, 3: two teams |
| `smn_npc_health`, `smn_npc_damage` | 1 | Multipliers |
| `smn_npc_speed` | 1 | Multiplier, 0.1 to 4 |
| `smn_npc_health_bars` | 0 | Health bars over enemies |
| `smn_npc_keep_corpses` | 0 | Bodies stay |
| `smn_no_jumpscares` | 0 | Hides scripted scares |

| Command | What it does |
|---|---|
| `ent_create` | Spawns an entity at the position the player is currently looking at. Takes the names from `ent_dump` and any other class of the game, and loads what the map does not have. |
| `ent_create weapon_medkit` | Spawns a Medkit at the spot you aim at. Requires the [Medkit assets](../assets/cryoffear). |
| `ent_create weapon_pickaxe` | Spawns the Pickaxe. Use `weapon_sledgeshovel` for the Shovel. |
| `give weapon_ooi_ak47` | Gives the Out of It rifle. Its magazine is `ammo_ooi_ak47`. |
| `give weapon_oldflashlight` | Gives the Old flashlight. |
| `ent_create key_fuse` | Spawns a fuse. Use `ent_dump` for the other quest item IDs. |
| `give weapon_medkit` | Puts a Medkit into your inventory, if there is room. Works with every [custom item](custom-items.md). |
| `ent_remove` | Removes the entity the player is currently looking at. |
| `ent_killed` | Kills the entity the player is currently looking at. |
| `ent_setname` | Changes the entity's name. |
| `ent_fire <name>` | Uses everything with this name, as a trigger of the map would. Given a class, it uses all things of that class. |
| `ent_getname` | Retrieves the entity's name. |
| `smn_spawn_count` | How many `ent_create` spawns at once, 1 to 20. |
| `ent_again` | Spawns the last thing once more. |
| `ent_undo [all]` | Removes the last thing created with `ent_create` or the Spawn tab, then the one before, or all of them. |
| `ent_killall` | Kills all monsters near the player that can be hurt. |
| `ent_dump` | Prints everything on the Spawn tab to the console: weapons, ammunition, monsters and entities, items, and miscellaneous things. |
| `ent_find` | Collects a list of all entities with filtering. |
| `ent_info` | If set to `1`, displays information about all entities on screen. |
| `ent_info_type` | Displays only entities of the specified type. |
| `ent_info_filter` | Displays only entities with the specified name. |

## World and camera

The [menu](world-camera.md) has all of them. `smn_reset_cheats` takes them back.

| Command | What it does |
|---|---|
| `smn_map` | Starts a map as a new game |
| `smn_open_door` | Opens the door you look at |
| `smn_unlock_doors` | Unlocks every door of the map |
| `smn_skip_scene` | Ends the cutscene that is running. In co-op only for the host, who can also press Enter |
| `smn_light_add`, `smn_light_change` | Places a light where you look, or gives the settings to the nearest one |
| `smn_light_remove`, `smn_light_clear` | Removes the nearest light, or all of yours |

| Variable | Default | What it does |
|---|---|---|
| `smn_timescale`, `smn_gravity` | 100 | Speed of the game and gravity, in percent |
| `smn_freeze_time` | 0 | Everything stops except for you |
| `smn_fullbright` | 0 | No shadows |
| `smn_fog` | 0 | 0: of the map, 1: none, 2: your own |
| `smn_fog_distance`, `_density`, `_red`, `_green`, `_blue` | | Your own fog |
| `smn_weather` | 0 | 1: rain, 2: snow, 3: blood, 4: embers, 5: ash |
| `smn_weather_strength` | 100 | In percent |
| `smn_light_radius`, `_brightness`, `_flicker`, `_red`, `_green`, `_blue` | | The next light you place |
| `smn_light_carry` | 0 | That light goes with you |
| `smn_no_transitions`, `smn_skip_cutscenes`, `smn_no_invisible_walls` | 0 | Switch these off |
| `smn_thirdperson` | 0 | Third person, with `_distance`, `_side` and `_height` |
| `smn_freecam`, `smn_photo` | 0 | Free camera and photo mode |
| `smn_freecam_speed` | 250 | How fast it flies |
| `smn_fov`, `smn_weapon_fov` | 90 | Field of view of the game and of the weapon |
| `smn_weapon_x`, `smn_weapon_y`, `smn_weapon_z` | 0 | Moves the weapon |
| `smn_hide_weapon`, `smn_hide_hud` | 0 | Hides them |
| `smn_hud_size` | 1 | Size of health, stamina, ammunition and messages, up to 4. 0 is automatic: larger on every screen above 1080p. The inventory, notes and keypads keep their size |
| `smn_no_film_grain`, `smn_no_distortion`, `smn_no_head_bob`, `smn_no_damage_overlay` | 0 | Removes these effects |
| `smn_crosshair` | 0 | 1: dot, 2: cross, 3: both, 4: T, 5: circle. With `_size`, `_gap`, `_width`, `_opacity`, `_edge`, `_red`, `_green`, `_blue` |
| `smn_outline_enemies`, `smn_outline_items`, `smn_outline_keys` | 0 | Highlights |
| `smn_outline_xray`, `smn_outline_names` | 1, 0 | Through walls, and with names |
| `smn_outline_width`, `smn_outline_range` | 2, 2000 | How thick, and how far away |

## Bots

See [Bots](bots.md).

| Command | |
|---|---|
| `smn_coop_start [map] [bots]` | Starts a co-op game with bots. Without anything it is the co-op campaign, with as many as `smn_bots_count` says. |
| `smn_bot <add\|remove\|names\|weapons\|list>` | Adds or removes one, picks other names or weapons, shows what everybody does |
| `smn_bot skill <number> <0-4>` | The skill of one bot, -1 is the one of all. The number is in `smn_bot list`. |
| `smn_bots_order <follow\|come\|wait\|go\|attack\|fetch\|toggle>` | Orders. `go`, `attack` and `fetch` are for what you look at, `toggle` changes between follow and wait. |
| `smn_bots_menu` | Opens their page of the menu |
| `smn_bots_share` | 1 by default. They hand ammunition and weapons to whoever needs them |
| `smn_bots_supplies` | 1 by default. In co-op they have a magazine when they run low, and another syringe 30 seconds after the last one |
| `smn_bots_dual` | 1 by default. Good ones shoot with two pistols or other small guns |
| `smn_coop_dual` | 1 by default. You can hold two weapons in co-op, if you are the host |
| `smn_bots_story` | Partners in the story, 0 to 3. 0 by default. |
| `smn_bots_count` | Bots at the start of a co-op game, 3 by default |
| `smn_bots_skill` | 0 noob, 1 rookie, 2 regular (default), 3 veteran, 4 aimbot, 5 mixed |
| `smn_bots_style` | 0 mixed (default), 1 balanced, 2 careful, 3 bold |
| `smn_bots_distance` | How far behind you they stay, 140 by default |
| `smn_bots_weapons` | 0 pistols (default), 1 random, 2 big guns, 3 melee only |
| `smn_bots_hurt_by_you`, `smn_bots_hurt_you` | Friendly fire, both 0 by default |
| `smn_bots_damage`, `smn_bots_immortal` | Only in the story: their damage (1), nothing hurts them (0) |
| `smn_bots_hunted` | Enemies go for them: 0 never, 1 all (default), 2 all but the annoying ones |
| `smn_bots_hunted_sawrunner`, `smn_bots_hunted_sawcrazy` | 0: this one ignores the bots, whatever `smn_bots_hunted` says. Both 1 by default. |
| `smn_bots_fetch` | They bring you things: 0 only if told, 1 what you leave (default), 2 everything |
| `smn_bots_light`, `smn_bots_chaos` | Lights in the dark (1), chaos mode hits them, too (1) |
| `smn_bots_hold_fire` | 1: they only shoot at what you order them to attack |
| `smn_bots_revive`, `smn_bots_medic`, `smn_bots_loot` | Revive players (1), morphine for Simon (1), pick things up: 0 never, 1 what you leave (default), 2 everything |
| `smn_bots_catch_up` | When they come to you at once: 0 only far away, 1 when stuck (default), 2 sooner |
| `smn_bots_talk`, `smn_bots_names` | How much they talk, 0 to 2 (1), and names over their heads (1) |
| `smn_menu_bots` | 1 by default. **Co-op with Bots** in the main menu and in the pause menu |

## General

| Command | What it does |
|---|---|
| `find` | Search for console commands and variables by substring. |
| `smn_about` | Displays product information. |
| `smn_showinfo` | The info text on the right: health, speed, weapon, map. **Home** does the same, or the key you have [chosen](menu.md#other-keys). |
| `hud_nprintf_time` | How long debugging information stays on the screen, in seconds. |
| `smn_quick_start` | 1 by default. Any key skips the intro, and the loading picture shows at once. 0 puts the two files of the game back. |
| `smn_menu_statistics` | 1 by default. **Statistics** in the main menu and in the pause menu |
| `smn_statistics` | Lists what you have done in each campaign. The same is [in the main menu](statistics.md) |
| `smn_page_statistics` | Opens the page **Statistics** in the 3D menu. This leaves the game you are in |
| `smn_menu_background` | 1 by default. The 3D menu stays visible around the **Unlockables**, also when you come from the pause menu. 0 is black, as in the original |
| `smn_new_game_plus [level] [map]` | Shows the level of [New Game+](new-game-plus.md), or starts one from 1 to 5. |
| `smn_ghost` | 0 by default. [Race against your ghost](new-game-plus.md#ghost-races). |
| `smn_ghost_state` | Shows the run and the best time on this map. |
| `smn_kohtep` | The original author's favorite weapon. |
| `smn_kohtep2` | Drops weapons, items and ammunition in front of you. |

## Your own content

| Command | What it does |
|---|---|
| `smn_content [reload\|open]` | Counts everything that you have added and says what is wrong with it. `reload` looks at all files again, `open` shows the folder |
| `smn_skins [use <pack> [monsters\|music\|weapons]]` | Lists the [skin packs](skins-and-sounds.md#packs) or chooses one. `all` and `original` work as well, `reload` reads the folders again |
| `smn_skins map` | What the monsters of the map wear |
| `smn_monster_skins` | 0: original monsters, 1: those of the [chosen pack](skins-and-sounds.md), 2: mixed |
| `smn_custom_music`, `smn_custom_weapon_sounds` | 1: those of the chosen pack |
| `smn_sounds` | [Your own sounds](custom-sounds.md#good-to-know): lists, mutes and replaces |
| `smn_own_sounds` | 1 by default. 0 switches your own sounds off |
| `smn_outfit [<name>\|none]` | Lists [your outfits](outfits.md#your-own-outfits) or puts one on |
| `smn_entities [new\|place\|unplace\|reload]` | [Your own entities](custom-entities.md): lists them, makes a file for one, puts one on the map |
| `smn_fixed_files` | 1 by default. The [repaired models, icons and sounds](fixes.md#repaired-models-icons-and-sounds). Counts from the next start of the game |

## Graphics presets and quality

| Command | What it does |
|---|---|
| `smn_graphics` | `low`, `medium`, `high` or `ultra` sets all picture options, `auto` measures which one fits this PC. The start option `-graphics high` does the same for one session. See [Graphics presets](world-camera.md#graphics-presets). |
| `smn_auto_quality` | 1 by default. When the graphics card can't keep up, it draws coarser effects first and then lowers the resolution of the world in small steps. 2 always saves as much as it can, for tests. |
| `smn_lowest_resolution` | 75 by default. How far `smn_auto_quality` may lower the resolution of the world, in percent of each side, from 50 to 100. 100 never lowers it. |
| `smn_supersample`, `smn_samples`, `smn_anisotropy`, `smn_big_textures` | Supersampling from 1 to 2, samples per edge (0, 2, 4, 8), sharp floors (up to 16) and textures up to 1024 pixels from the next map on. |
| `smn_antialiasing` | 1 by default. Smooths the edges of the picture. |

## Light and shadows

| Command | What it does |
|---|---|
| `smn_better_light` | 1 by default. The flashlight and lamps fade out softly, smooth walls shine a little, and weak light comes back from what the flashlight hits. |
| `smn_better_flashlight` | 1 by default. The beam of the flashlight reaches further and has a soft, bright middle. |
| `smn_flashlight_shadows` | 1 by default. Things and monsters throw shadows in the flashlight, and the beam ends on them where it does on a wall. Needs `smn_better_light`. |
| `smn_lamp_shadows` | 1 by default. Things and monsters throw shadows in the light of up to twelve lamps around Simon. Off at low and medium quality. Needs `smn_better_light`. |
| `smn_ambient_occlusion` | Darkens corners and the ground below things, in percent from 0 to 300. 100 by default, 0 turns it off. |
| `smn_light_shafts` | 1 by default. Strength of the light in the air around lamps and the flashlight, up to 3. |
| `smn_better_fire` | 1 by default. Light for shots and fire. |
| `smn_bloom` | 1 by default. Strength of the glow around bright things, up to 3. |
| `smn_contrast` | 1 by default. Strength of the better contrast, up to 3. |
| `smn_smooth_gradients` | 1 by default. No stripes and rings in dark gradients. |
| `smn_soft_highlights` | 1 by default. Softer wall reflections with Faster walls and high-quality specular lighting. Set to 0 to compare the original highlights. |
| `smn_shiny_materials` | 1 by default. Tiles and metal catch the flashlight in their own way, and fresh blood mirrors the light around it. |
| `smn_eyes` | 1 by default. How bright the eyes of monsters shine in the flashlight, up to 2. |

## Water, weather and air

| Command | What it does |
|---|---|
| `smn_better_water` | 1 by default. Water has small waves and mirrors what stands around it. 0 is the water of the game. |
| `smn_wet_surfaces` | 1 by default. How much wet ground shines, up to 2. 0 leaves it dry. |
| `smn_better_rain` | 1 by default. Rain as thin lines that fall the right way from every angle, also when you look up. |
| `smn_rain_drops` | 1 by default. Drops on the screen while you look up in the rain. |
| `smn_better_fog` | 1 by default. Strength of the fog near the ground, and of the light that it takes on, up to 3. |
| `smn_soft_smoke` | 1 by default. Smoke, steam and fog fade out where they touch something. |
| `smn_smooth_sky` | 1 by default. Clouds straight above go on evenly instead of meeting in a star of hard wedges, and lightning shows no edges. 0 is the original sky. |

## Movement of the picture, and blood

| Command | What it does |
|---|---|
| `smn_smooth_monsters` | 1 by default. Monsters move evenly between two thoughts, and their animations flow into each other. Slow doors and lifts glide instead of stepping. Only the picture changes, not what a shot hits. |
| `smn_motion_blur` | 0 by default. Strength of the motion blur, up to 3. |
| `smn_depth_of_field` | 0 by default. Strength of the depth of field, up to 3. |
| `smn_more_decals` | Blood and marks around bullet holes. 0: as in the game, 1: more, the default, 2: a lot. |

## Echo, footsteps and reloads

| Command | What it does |
|---|---|
| `smn_footsteps` | 1 by default. Steps with a left and a right foot and a weight that fits sneaking, running, sprinting and landing. |
| `smn_step_reflections` | 1 by default. Steps echo from the walls around you and ring on in rooms. Also the strength: 0.5 is half as loud, 2 twice. |
| `smn_room_echo` | 1 by default. Strength of the echo of all other sounds, up to 2. |
| `smn_muffled_sounds` | 1 by default. How much walls and doors swallow of what is behind them. |
| `smn_weapon_obstruction` | Lowers the first-person model near solid map geometry. Aim and hit detection stay the same. |
| `smn_magazine_drops` | Drops a temporary cosmetic magazine at supported reload animation cues. |

## Speed and frame rate

| Command | What it does |
|---|---|
| `fps_max` | The game's own frame limit. The tool lets it go above 100 and keeps the walking speed right. With vertical sync on, see [below](#vertical-sync-and-the-frame-limit). |
| `smn_vsync` | 1 by default. Vertical sync, so the picture doesn't tear. 0: off, only `fps_max` counts. 1: on, but a picture that comes too late shows at once and may tear. 2: never tears. See [below](#vertical-sync-and-the-frame-limit). |
| `smn_less_input_delay` | 1 by default. Reads the mouse just before the picture is needed. Only while the game is in front; 2 always, for tests. Where the graphics card is almost too slow, it keeps one frame in reserve. |
| `smn_fast_walls`, `smn_fast_models` | 1 by default. Faster drawing of walls and models. Faster models also lights props for each pixel, so the flashlight moves evenly over newspapers and magazines. |
| `smn_smooth_distance` | 1 by default. Smaller pictures for trees and other things far away, so they flicker less. |
| `smn_background_speed` | 0 by default. 1: full speed while another window is in front. |
| `smn_fast_map_changes` | 1 by default. Reads the next maps in the background, see [Speed](menu.md#speed). |
| `smn_more_memory` | 1: the game can use 4 GB of memory, 0: the normal 2 GB. Changes one flag in `cof.exe`, after a restart. |

### Vertical sync and the frame limit

With vertical sync, every picture stays on the screen for the same number of refreshes. The tool picks the number that is closest to `fps_max`:

| Your screen | `fps_max` | The game runs at |
|---|---|---|
| 144 Hz | 111 | 144 |
| 144 Hz | 60 | 72 |

- It tries this for a second first. If the screen does not hold the pace, it stays at `fps_max`.
- If the graphics card can't keep up, it draws as fast as it can.
- The settings of the graphics card can override all of this. With **Vertical sync** on **On** in the NVIDIA settings, late pictures wait for the next refresh, and slow places drop from 144 to 72. Set it to **Use the 3D application setting** there.

## Logs and bug reports

| Command | What it does |
|---|---|
| `smn_mark [words]`, `smn_mark_key` | Writes everything about this moment into the session log, with your words, and takes a picture. The key for it is a Windows key code: `119` F8 (default), `0` none. |
| `smn_report [quiet]` | Makes one file with the logs, crash reports, black boxes, options and last pictures in `cryoffear/bugreports`, and shows it. With `quiet`, it only makes it. |
| `smn_session_log` | 1 by default. Writes what happens and when into `cryoffear/madsimon_session.txt`, and what the bots and the map do into `cryoffear/madsimon_details.txt`. |
| `smn_log` | Prints the last 40 lines of the session log into the console. |
| `smn_stutter_log`, `smn_stutters` | 1 by default. Writes each long frame and its reason to `cryoffear/madsimon_stutters.txt`. `smn_stutters` counts them since the start. |
| `smn_black_box` | 1 by default. Keeps the last minute in memory. `smn_mark`, a crash or a bug that the tool notices writes it into `cryoffear/blackbox`. [What is in it](menu.md#for-finding-out-what-went-wrong) |
| `smn_crashtest` | Crashes the game on purpose, to try the [crash report](menu.md#when-the-game-crashes). Unsaved progress is lost. 1: memory, 2: an error of the engine, 3: endless calls, 4: another thread, 5: stands still for 45 seconds, 6: a C++ error in a thread, 7: damaged memory, 8: an error where Windows ends the game at once, 9: while the game is closed. |

## Measuring and testing

| Command | What it does |
|---|---|
| `smn_frame_graph` | Shows the frame time graph. |
| `smn_frame_times` | Measures 200 frames, or the number you give: how long walls and models take, the longest frame, how many frames took a refresh of the screen longer, whether **Less input delay** waits, and what the processor does on average. |
| `smn_picture_times` | Measures how long the graphics card takes for each picture effect and for the whole frame, what the processor needs, and the delay from the mouse to the picture. `smn_picture_times 150 passes` measures every drawing step by itself, over 150 frames. |
| `smn_memory` | Memory, textures, particle systems and handles in use. They should not keep growing in a long session. |
| `smn_next_maps` | Shows which maps were read, and how much. |
| `smn_lamps` | Lists the lamps that shine right now, how strong their shadows are, and what throws shadows. |
| `smn_lights` | Shows how many lamps have a beam right now, the mist and the fires. |
| `smn_occlusion_view` | Shows only this shade, dark on white, to look for mistakes in it. 2 makes it stronger. 0 again after a restart. |
| `smn_shine_state` | Shows how many walls shine and how much blood is still wet. |
| `smn_wet_state` | Shows how wet the ground is, and whether you stand in the open. |
| `smn_eyes_state` | Shows how many eyes shine right now. |
| `smn_eyes_places` | Prints where each eye is in the picture, from 0 to 1, to check the eyes of a new skin. |
| `smn_smooth_sky_state` | Shows how many pictures of the sky are smoothed. |
