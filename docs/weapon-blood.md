[← Back to the README](../README.md)

# Weapon blood

In the original game, only the switchblade gets bloody. With Mad Simon XI all seven melee weapons do, in seven stages, even when you hold one in each hand. At stage 7, the blood reaches Simon's hands and sleeves.

The stains are painted in high resolution, so that drops and streaks stay sharp up close.

## How the weapons change

- **Nightstick (baton):** the blood starts at the end that you see while you hold it, then comes to the other one. Mist, drops and wiped streaks build up, and dark blood settles in the grooves.
- **Axe, branch, sledgehammer, pickaxe and shovel:** the first splash lands near the end that hits. Later ones spread toward the handle, with some of the wood and metal still visible. On the pickaxe, the long point gets the most.
- **Switchblade:** stages 1 to 4 are those of the game. Stages 5 to 7 make the stains deeper and add splashes near the hinge, clip and grip.

## Comparison

[![Seven melee weapons, clean and at blood stages 3, 5 and 7](images/weapon-blood.jpg)](images/weapon-blood.jpg)

[Open it in full size](images/weapon-blood.jpg). These are renders, not screenshots: the models of the game with the blood exactly as Mad Simon XI paints it, in studio light.

## How it builds up

| Stage | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| Hits with the switchblade, nightstick or branch | 0 | 1 | 4 | 7 | 10 | 14 | 18 |
| Hits with the axe | 0 | 1 | 2 | 4 | 5 | 7 | 9 |
| Hits with the sledgehammer, shovel or pickaxe | 0 | 1 | 2 | 3 | 4 | 5 | 6 |

- Only hits on monsters with red blood count, as in the game itself.
- Every weapon remembers its own blood, also when you put it away, drop it, or save and load. The original switchblade gets cleaner each time you put it away.
- Guns, the phone and the radio stay clean, also when you hit with them.

In single player and on the co-op host, dropped melee weapons show their own blood stage. Picking one up keeps its stage.

## Cleaning

Select the weapon in the inventory and choose **CLEAN**, below COMBINE. If you're holding it, close the inventory to see the wipe. Stowed weapons clean immediately.

You can also use `smn_clean` while holding a bloody melee weapon. Attacking interrupts the motion and the weapon stays clean.

<img src="images/clean-button.jpg" alt="The CLEAN button in the inventory" width="560">

## Settings

Switch it off under **Options → Gameplay → Blood on every melee weapon**, or with `smn_weapon_blood 0`. The switchblade then works like in the original game, and the blood comes back when you switch it on again.

Use `smn_blood` in the console to check the stage of the weapon in your hand. To compare the stages shown above, equip a weapon and enter `smn_blood 2`, `smn_blood 4` and `smn_blood 7` in turn. Use `smn_blood 1` to clean it.

## Good to know

- No file of the game is changed. The blood is painted over the weapon's own pictures while you play, in the background, so it also fits replaced models, textures and [outfits](outfits.md).
- In co-op, the host and the players who join all need Mad Simon XI to see it. For players who join, the switchblade stops at stage 4.
