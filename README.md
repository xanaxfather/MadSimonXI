<div align="center">

# MadSimon X

**A practice, debugging and chaos toolkit for [Cry of Fear](https://store.steampowered.com/app/223710/Cry_of_Fear/)**

![Platform](https://img.shields.io/badge/platform-Windows%20x86-8b0000?style=flat-square)
![Language](https://img.shields.io/badge/C%2B%2B-20-8b0000?style=flat-square)
![Engine](https://img.shields.io/badge/engine-GoldSrc-8b0000?style=flat-square)
![License](https://img.shields.io/badge/license-BSD--2--Clause-8b0000?style=flat-square)

<img src="docs/images/chaos-mode.jpg" alt="Nine chaos events in the game" width="820">

[Install](docs/installation.md) · [Menu](docs/menu.md) · [Chaos mode](docs/chaos-mode.md) · [Practice tools](docs/practice-tools.md) · [Launcher](docs/max-quality.md) · [Commands](docs/commands.md)

</div>

---

This is a revamp and continuation of [MadSimonX](https://github.com/kohtep/MadSimonX) by kohtep. It keeps the original debugging tools and builds a lot on top of them.

## What's new

| | |
|---|---|
| **[In-game menu](docs/menu.md)** | Pin [favorites](docs/menu.md#favorites) with **F4**, search every tab with **Ctrl+F**, bind cheats with **F2**, drag sliders and choose a theme. Press **Insert**, or [choose a key](docs/menu.md#other-keys). |
| **[Easier inventory](docs/inventory.md#easier-to-read-and-use)** | Ammunition and amounts on the slots, a syringe gauge, page dots, notes for what was picked up, marks on items that can be combined, a pause while reading, Simon remembering locked doors, Esc for keypads and notes, and an optional hold to drop. All under **Options → Gameplay**. |
| **[Quick heal and save reminder](docs/inventory.md#quick-heal)** | One key heals with the weakest item. After a while without saving, a red smoke trail, Simon's words or a compass show the way to the nearest tape recorder. |
| **[Document search](docs/inventory.md#the-documents)** | Type to search the documents, sort them A to Z, and see which ones are new by a drop of blood in the margin. |
| **[Player controls](docs/menu.md#player-controls)** | Set HP, adjust walking, sprinting, jump height and player scale, or teleport to your crosshair. |
| **Screen** | A borderless window, ultrawide and every other resolution in the video options, used without a restart, and a [larger HUD](docs/commands.md) for high resolutions. |
| **[Chaos mode](docs/chaos-mode.md)** | 405 random events with 1007 variations that overlap and combine. |
| **[Spawn menu](docs/menu.md#spawn-menu)** | Weapons, ammunition, monsters and items with rotating 3D previews, search and undo. |
| **[True god mode](docs/commands.md)** | `god` now also stops the attacks that kill at once, like the grab of the Taller and the Sawer's chainsaw, and stays on while climbing ladders. |
| **[Outfit screen](docs/outfits.md)** | A new wardrobe with room for [your own hoodies](docs/outfits.md). |
| **[Skins and sounds](docs/skins-and-sounds.md)** | Monsters, music and weapon sounds of another mod next to the original ones. Switch at any time, or mix them: every monster looks and sounds like one or the other. |
| **[Sound of the room](docs/skins-and-sounds.md#movement-and-reloads)** | Shots, screams and doors echo from the walls around you, and what is behind a wall or a closed door sounds dull. |
| **[Inventory](docs/inventory.md)** | [More pages, larger stacks](docs/inventory.md), map keys, infinite cassette tapes, clearing with undo and Simon's backpack. |
| **[Your own items](docs/custom-items.md)** | Add weapons and items [with a text file](docs/custom-items.md). The Medkit is one. |
| **[Half-Life movement](docs/movement.md)** | Walk, duck and climb [like in Half-Life 1](docs/movement.md), and skip the fades of doors. |
| **[Weapons](docs/commands.md#weapons)** | Control recoil, spread, reloads, full auto, fire rate, penetration, melee speed, reach, and damage, toggle one-hit kills, change the blood stage or jump straight to weapons and ammo in Spawn. |
| **[Weapon blood](docs/weapon-blood.md)** | Blood builds up across seven stages on all melee weapons. [Compare the in-game stages](docs/weapon-blood.md#comparison) or use **CLEAN** in the inventory. |
| **[Practice tools](docs/practice-tools.md)** | Save positions, see triggers and hitboxes, inspect and move entities, log events. |
| **[Enemy control](docs/menu.md#npc-and-enemy-control)** | Play as a monster or a boss, let two teams fight, make enemies passive or allied, change their health, speed and damage, freeze or respawn them, and hide jumpscares. |
| **[World](docs/world-camera.md#world)** | [Track endings and unlockables](docs/world-camera.md#endings-and-progress), shuffle pickups and enemies, start at any chapter, browse maps, slow or freeze the time, change gravity, light, fog and weather, unlock doors and skip cutscenes. |
| **[Camera](docs/world-camera.md#camera)** | Third person, free camera, photo mode, field of view, your own crosshair, and outlines around enemies, items and keys. |
| **[Presets](docs/menu.md#presets)** | Save all of your cheats and options at once, and load them again. |
| **[Bug fixes](docs/fixes.md)** | More than 100 [bugs of the game](docs/fixes.md) fixed, also in co-op, from cut-off letters to the 18-second freeze at the start. |
| **[New Game+](docs/new-game-plus.md)** | Finish the story, then play it again with your weapons, against tougher enemies in other places. Five levels. |
| **[Ghost races](docs/new-game-plus.md#ghost-races)** | Run against a recording of your own best time through each map. |
| **[Better picture](docs/world-camera.md#picture-options)** | Softer lamps, a better flashlight with real shadows, shadows from lamps, water with real reflections, ambient occlusion, smooth edges, bloom and contrast, light shafts, soft smoke, better fog, muzzle flashes and fire, no stripes in dark gradients, wet ground in the rain, tiles, metal and wet blood that catch the flashlight, eyes in the dark, smoother monsters, more blood and bullet holes, and motion blur and depth of field if you want them. All of it under **Options → Gameplay**. |
| **[Better feel](docs/world-camera.md#picture-options)** | Hits that you can feel, and buttons that still count when you press them a moment too early. |
| **[Controller](docs/controller.md)** | Play with an Xbox controller: walk and look with the sticks, vibration, and every menu. |
| **[Fewer stutters](docs/fixes.md)** | The first shot, hit and effect on a map no longer make the game stop for a moment. A [stutter log](docs/menu.md#speed) writes down what causes the ones that are left, and **F8** notes everything about a moment when something looks wrong. |
| **[Faster drawing](docs/menu.md#speed)** | Walls, lamps, monsters and weapons need a fraction of the processor time, with the same picture. The game can use 4 GB of memory. |
| **[Quick start](docs/menu.md#speed)** | Skip the intro with any key, and reach the menu in about half the time. |
| **[Faster map changes](docs/menu.md#speed)** | The next maps are read while you play. |
| **[Raised limits](docs/fixes.md#limits-of-the-engine)** | Room for many more monsters, effects and sounds at the same time. |
| **[Crash reports](docs/menu.md#when-the-game-crashes)** | A window that says what went wrong and what may help, and a report to send along. |
| **[Smooth frame rates](docs/commands.md#other)** | No more limit of 100 frames per second, and vertical sync against tearing. |
| **[Launcher](docs/max-quality.md)** | Choose the picture, the window and the unlockables before the game starts. Its Maximum has real antialiasing, 16x filtering, full-size textures and all lighting effects at their best. |
| **[Graphics presets](docs/world-camera.md#graphics-presets)** | Low to Ultra, or let the tool measure what fits your PC. When a scene gets too heavy, the effects get a little coarser, and then the resolution a little lower, instead of stuttering. |
| **[Less input delay](docs/menu.md#speed)** | The mouse is read just before the picture is needed, and a frame time graph shows what costs how much. |

<p align="center"><img src="docs/images/max-quality.jpg" alt="Attic and corridor: the original game on the left, max quality on the right" width="820"><br><sub>The original game, and <a href="docs/max-quality.md">max quality</a> with all lighting options</sub></p>

<p align="center"><img src="docs/images/better-lighting.jpg" alt="The flashlight on a wall: a dark spot and hard rings without the options, one bright soft beam with them" width="820"><br><sub>Better lighting and flashlight</sub></p>

<p align="center"><img src="docs/images/better-water.jpg" alt="A pond in the park, without and with a mirror of the van, the trees and the lamps" width="820"><br><sub>Better water and reflections</sub></p>

<p align="center"><img src="docs/images/motion-blur.gif" alt="Turning around in the street without and with motion blur" width="820"><br><sub>Motion blur, if you want it</sub></p>

<p align="center"><img src="docs/images/light-shafts.jpg" alt="Street lamps in the park and lamps in a subway tunnel, without and with visible light in the air" width="820"><br><sub>Light shafts and fog</sub></p>

<p align="center"><img src="docs/images/wet-ground.jpg" alt="A path in the rain, dry without the option, with puddles that mirror the street lamps with it" width="820"><br><sub>Wet ground in the rain</sub></p>

More comparisons are under [picture options](docs/world-camera.md#comparison).

<p align="center"><img src="docs/images/smoke-trail.gif" alt="Walking down a hallway while wisps of red smoke lead around the corner" width="406"> <img src="docs/images/compass.gif" alt="The compass at the top of the screen: its mark moves to the side as Simon looks around, and the distance counts down as he walks" width="406"><br><sub>The save reminder shows the way to the nearest tape recorder: as a smoke trail or a compass</sub></p>

<p align="center"><img src="docs/images/god-mode.gif" alt="The Sawer attacks Simon twice: without god mode he dies, with it he stands through every swing" width="820"><br><sub>God mode survives the Sawer</sub></p>

<p align="center"><img src="docs/images/comfort.jpg" alt="Document search, marks on the scissor halves, and a remembered locked door" width="820"><br><sub>Small additions that make the game easier to read and use</sub></p>

<p align="center"><img src="docs/images/spawn-preview.gif" alt="The Spawn tab with a turning 3D preview of a Glock, a Slower and the Sawrunner" width="720"></p>

<p align="center"><img src="docs/images/menu.jpg" alt="The spawn menu" width="720"><br><sub>The spawn menu</sub></p>

## Quick start

1. [Build the DLL](docs/development.md#building). It comes out as `CrashRpt.dll`.
2. Copy it into `Cry of Fear\cryoffear\cl_dlls`.
3. Merge [assets/cryoffear](assets/cryoffear) into `Cry of Fear\cryoffear` for the Medkit, the Striped hoodie, the pictures and arms of the Pickaxe, the beam of the better flashlight, and the additional blood and bullet marks.
4. Start the game and press **Insert**. Find **Medkit** under **Spawn → Items**.

> [!IMPORTANT]
> Only the current Steam version on its original engine is supported. With any other version the tool stays inactive.

## Documentation

| Page | |
|---|---|
| [Installation](docs/installation.md) | Install, remove, fix problems |
| [Menu](docs/menu.md) | Keys, tabs, presets and the spawn menu |
| [World and camera](docs/world-camera.md) | Chapters, maps, weather, fog, lights, photo mode and highlights |
| [Inventory](docs/inventory.md) | Pages, stacks, the backpack, clearing and what the slots show |
| [Outfits](docs/outfits.md) | The wardrobe and your own hoodies |
| [Skins and sounds](docs/skins-and-sounds.md) | Custom monsters, music and weapon sounds, and where their files go |
| [Custom items](docs/custom-items.md) | Add your own weapons and items |
| [Chaos mode](docs/chaos-mode.md) | Settings, categories and the full event guide |
| [Practice tools](docs/practice-tools.md) | Positions, triggers, hitboxes, entities, event log |
| [Launcher and max quality](docs/max-quality.md) | What it offers, and the best picture |
| [Movement and doors](docs/movement.md) | Half-Life movement, the bunny hop cap, doors without fades |
| [Controller](docs/controller.md) | Buttons, options, other controllers |
| [Weapon blood](docs/weapon-blood.md) | The seven stages and the CLEAN button |
| [Bug fixes](docs/fixes.md) | What is fixed, and what is not |
| [Commands](docs/commands.md) | General console commands |
| [Development](docs/development.md) | Building and the layout of the source |

## Credits and license

Most of the bug fixes are based on [ReCoF](https://github.com/caixax/ReCoF) and [DeCoF](https://github.com/caixax/DeCoF) by caixax, under the [MIT License](MadSimonX/src/fixes/LICENSE).

The custom monsters and weapon sounds in `assets/cryoffear/madsimon/custom` are from the [Modding Pack](https://www.moddb.com/mods/modding-pack) by ArielKruger on ModDB, which collects the work of several authors. The credit for the skins and models belongs to their original creators. They are not covered by the license of this project.

The original MadSimonX is by Aleksandr Belkin ([kohtep](https://github.com/kohtep)), under the [BSD 2-Clause License](LICENSE), which also covers this project. Third-party code: [HDE](MadSimonX/vendor/hde/LICENSE) by Vyacheslav Patkov and the [Half-Life SDK](MadSimonX/vendor/hlsdk/LICENSE) by Valve, each under its own license.
