<div align="center">

# Mad Simon XI

**A practice, debugging and chaos toolkit for [Cry of Fear](https://store.steampowered.com/app/223710/Cry_of_Fear/)**

![Platform](https://img.shields.io/badge/platform-Windows%20x86-8b0000?style=flat-square)
![Language](https://img.shields.io/badge/C%2B%2B-20-8b0000?style=flat-square)
![Engine](https://img.shields.io/badge/engine-GoldSrc-8b0000?style=flat-square)
![License](https://img.shields.io/badge/license-BSD--2--Clause-8b0000?style=flat-square)

<img src="docs/images/chaos-mode.jpg" alt="Nine chaos events in the game" width="820">

[Install](docs/installation.md) · [Menu](docs/menu.md) · [Chaos mode](docs/chaos-mode.md) · [Practice tools](docs/practice-tools.md) · [Launcher](docs/max-quality.md) · [Commands](docs/commands.md)

</div>

---

Mad Simon XI is the continuation of [MadSimonX](https://github.com/kohtep/MadSimonX) by kohtep. It keeps the original debugging tools and adds a menu, chaos, a better picture, bug fixes, and room for your own content. Everything is optional and can be changed while you play.

## Quick start

1. Download the zip of the [latest release](https://github.com/xanaxfather/MadSimonXI/releases/latest).
2. In Steam, right-click Cry of Fear and choose **Manage → Browse local files**.
3. Extract the zip into that folder, next to `cof.exe`. Merge the folders.
4. Start the game and press **Insert**. Find **Medkit** under **Spawn → Items**.

> [!IMPORTANT]
> Only the current Steam version on its original engine is supported. With any other version the tool stays inactive.

## What it does

### Play

- **[Chaos mode](docs/chaos-mode.md)**: 505 random events with 1210 variations that overlap and combine.
- **[New Game+ and ghost races](docs/new-game-plus.md)**: play the story again with your weapons against tougher enemies, or race against your own best time.
- **[Inventory](docs/inventory.md)**: larger and easier to read, with quick heal, document search and a reminder to save.
- **[Movement](docs/movement.md)**: walk, duck and climb like in Half-Life 1, and skip the fades of doors.
- **[Controller](docs/controller.md)**: Xbox controllers, with vibration and every menu.

<p align="center"><img src="docs/images/smoke-trail.gif" alt="Walking down a hallway while wisps of red smoke lead around the corner" width="406"> <img src="docs/images/compass.gif" alt="The compass at the top of the screen: its mark moves to the side as Simon looks around, and the distance counts down as he walks" width="406"><br><sub>The save reminder shows the way to the nearest tape recorder: as a smoke trail or a compass</sub></p>

<p align="center"><img src="docs/images/comfort.jpg" alt="Document search, marks on the scissor halves, and a remembered locked door" width="820"><br><sub>Small additions that make the game easier to read and use</sub></p>

### Practice and experiment

- **[Menu](docs/menu.md)**: every cheat and option, with search, favorites, presets and your own keys. In a dark or a [Glass style](docs/menu.md#style).
- **[Statistics](docs/statistics.md)**: your playtime, kills, deaths, boss fights and favorite weapon, for each campaign. In the main menu.
- **[Discord profile](docs/discord.md)**: friends see your map, playtime, health and more. You choose what is on the card.
- **[Spawn menu](docs/menu.md#spawn-menu)**: weapons, monsters and items with turning 3D previews.
- **[Bots](docs/bots.md)**: partners who follow you, fight and help in every campaign. They also fill up your co-op games. Their skill goes from noob to aimbot.
- **[Enemy control](docs/menu.md#npc-and-enemy-control)**: play as a monster, let teams fight, make enemies friendly, freeze them.
- **[World and camera](docs/world-camera.md)**: chapters, maps, weather, time, photo mode and outlines.
- **[Practice tools](docs/practice-tools.md)**: saved positions, triggers, hitboxes and an event log.

<p align="center"><img src="docs/images/spawn-preview.gif" alt="The Spawn tab with a turning 3D preview of a Glock, a Slower and the Sawrunner" width="720"></p>

<p align="center"><img src="docs/images/god-mode.gif" alt="The Sawer attacks Simon twice: without god mode he dies, with it he stands through every swing" width="820"><br><sub>God mode survives the Sawer</sub></p>

### Your own content

Drop files into a folder and choose them in the menu, under **Setup → Custom content**. No file of the game is replaced. Each page shows you how, step by step.

| | |
|---|---|
| **[Skin packs](docs/skins-and-sounds.md)** | New looks for the monsters. Two packs are included: After Hours and Ariel Kruger's Modding Pack. |
| **[Sounds](docs/custom-sounds.md)** | Replace or mute any sound of the game, with any format that Windows can play. |
| **[Outfits](docs/outfits.md)** | New clothes for Simon: hoodie, sleeves, jeans and face. As many as you like. |
| **[Entities](docs/custom-entities.md)** | Your own monsters and objects, with their own model, health, sounds and more. |
| **[Items](docs/custom-items.md)** | Your own weapons and items. All it takes is a text file and models. |

### Picture and speed

- **[Better picture](docs/world-camera.md#picture-options)**: softer lamps, real shadows, reflections, ambient occlusion, bloom, light shafts, wet ground and more, with [presets](docs/world-camera.md#graphics-presets) from Low to Ultra.
- **[Launcher](docs/max-quality.md)**: go on right from your last save, and choose the picture and the window before the game starts.
- **[Weapon blood](docs/weapon-blood.md)**: builds up over seven stages on all melee weapons.
- **[Speed](docs/menu.md#speed)**: faster start and map changes, fewer stutters, less input delay, 4 GB of memory.
- **[Bug fixes](docs/fixes.md)**: more than 100, also in co-op, and [repaired models](docs/fixes.md#repaired-models-icons-and-sounds) from the Unofficial Patch.
- **[Help when something goes wrong](docs/menu.md#when-the-game-crashes)**: crash reports that say what happened, and one button that [packs everything for a bug report](docs/menu.md#for-finding-out-what-went-wrong).

<p align="center"><img src="docs/images/max-quality.jpg" alt="Attic and corridor: the original game on the left, max quality on the right" width="820"><br><sub>The original game, and <a href="docs/max-quality.md">max quality</a> with all lighting options</sub></p>

<details>
<summary><b>More pictures</b>: lighting, water, light shafts, wet ground, motion blur, menu</summary>

<p align="center"><img src="docs/images/better-lighting.jpg" alt="The flashlight on a wall: a dark spot and hard rings without the options, one bright soft beam with them" width="820"><br><sub>Better lighting and flashlight</sub></p>

<p align="center"><img src="docs/images/better-water.jpg" alt="A pond in the park, without and with a mirror of the van, the trees and the lamps" width="820"><br><sub>Better water and reflections</sub></p>

<p align="center"><img src="docs/images/light-shafts.jpg" alt="Street lamps in the park and lamps in a subway tunnel, without and with visible light in the air" width="820"><br><sub>Light shafts and fog</sub></p>

<p align="center"><img src="docs/images/wet-ground.jpg" alt="A path in the rain, dry without the option, with puddles that mirror the street lamps with it" width="820"><br><sub>Wet ground in the rain</sub></p>

<p align="center"><img src="docs/images/motion-blur.gif" alt="Turning around in the street without and with motion blur" width="820"><br><sub>Motion blur, if you want it</sub></p>

<p align="center"><img src="docs/images/menu.jpg" alt="The spawn menu" width="720"><br><sub>The spawn menu</sub></p>

All comparisons are under [picture options](docs/world-camera.md#comparison).

</details>

## More documentation

[Installation and problems](docs/installation.md) · [All commands](docs/commands.md) · [Chaos event guide](docs/chaos-events.html) · [Building and source](docs/development.md)

## Credits and license

Most of the bug fixes are based on [ReCoF](https://github.com/caixax/ReCoF) and [DeCoF](https://github.com/caixax/DeCoF) by caixax, under the [MIT License](MadSimonXI/src/fixes/LICENSE).

The fonts in `assets/cryoffear/madsimon/fonts` are Public Sans and IBM Plex Mono, under the SIL Open Font License that is beside them.

The idea of the [bots](docs/bots.md) comes from the CoF Bots in [CryOfFear-Coop-Mods](https://github.com/gitAngelHub123/CryOfFear-Coop-Mods) by Angel (gitAngelHub123). The code here is new.

The repaired models, icons and sounds in `assets/cryoffear/madsimon/fixed` are from the [Cry of Fear: Unofficial Patch](https://www.moddb.com/mods/cry-of-fear-unofficial-patch) by Kralich, Jane Thrace and Maximustheone, who made them free for every project. Thank you! They are not covered by the license of this project.

The custom monsters and weapon sounds in `assets/cryoffear/madsimon/skins/arielkruger` are from the [Modding Pack](https://www.moddb.com/mods/modding-pack) by ArielKruger on ModDB, which collects the work of several authors. The credit for the skins and models belongs to their original creators. They are not covered by the license of this project.

The original MadSimonX is by Aleksandr Belkin ([kohtep](https://github.com/kohtep)), under the [BSD 2-Clause License](LICENSE), which also covers this project. Third-party code: [HDE](MadSimonXI/vendor/hde/LICENSE) by Vyacheslav Patkov and the [Half-Life SDK](MadSimonXI/vendor/hlsdk/LICENSE) by Valve, each under its own license.
