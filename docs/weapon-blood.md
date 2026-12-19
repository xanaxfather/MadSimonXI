[← Back to the README](../README.md)

# Weapon blood

The switchblade gets bloody when you hit a monster. With MadSimon X every melee weapon does, and the blood goes further: there are seven stages instead of four, and the last one reaches Simon's hands and sleeves.

![The axe at the stages 1, 3, 5 and 7](images/weapon-blood.jpg)

It works for the switchblade, nightstick, branch, axe, sledgehammer, shovel and pickaxe, also when you hold one in each hand.

The blood starts at the end that hits and runs along the weapon in streaks and drops. Thick blood is dark and shines, and gloves and sleeves soak it up.

## How it builds up

| Stage | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| Hits with the switchblade, nightstick or branch | 0 | 1 | 4 | 7 | 10 | 14 | 18 |
| Hits with the axe | 0 | 1 | 2 | 4 | 5 | 7 | 9 |
| Hits with the sledgehammer, shovel or pickaxe | 0 | 1 | 2 | 3 | 4 | 5 | 6 |

- Only hits on monsters with red blood count, as in the game itself.
- Every weapon remembers its own blood, also when you put it away, drop it, or save and load. The original switchblade gets cleaner each time you put it away.
- Guns, the phone and the radio stay clean, also when you hit with them.

## Cleaning

Select the weapon in the inventory and choose **CLEAN**, below COMBINE. The other buttons move down a row.

<img src="images/clean-button.jpg" alt="The CLEAN button in the inventory" width="560">

## Settings

Switch it off under **Options → Gameplay → Blood on every melee weapon**, or with `smn_weapon_blood 0`. The switchblade then works like in the original game, and the blood comes back when you switch it on again.

`smn_blood` tells you the stage of the weapon in your hand. `smn_blood 7` sets it, from 1 (clean) to 7.

## Good to know

- No file of the game is changed. The blood is painted over the weapon's own pictures while you play, in the background, so it also fits replaced models, textures and [outfits](outfits.md).
- The game has four pictures of the switchblade. The stages 2 to 4 show those, and 5 to 7 add to the last one.
- In co-op, the host and the players who join all need MadSimon X to see it. For players who join, the switchblade stops at stage 4.
