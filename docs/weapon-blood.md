[← Back to the README](../README.md)

# Weapon blood

In the original game, only the switchblade gets bloody. MadSimon X gives all seven melee weapons seven stages of blood buildup, even when you hold a weapon in each hand. At stage 7, blood reaches Simon's hands and sleeves.

The pickaxe uses a higher-resolution stain layer with worn streaks and fine droplets. At the final stage, smaller transfer marks follow the grip and fade along the sleeve on all melee weapons.

## How the weapons change

- **Nightstick (baton)** — Blood collects at both ends. Broken streaks run along the shaft, with finer droplets around the ribbed grip. Thick drops catch the light.
- **Axe, branch, sledgehammer, pickaxe and shovel** — The first splash lands near the striking end. Later hits spread flecks and smears toward the handle, leaving some of the wood grain and metal visible.
- **Switchblade** — Stages 1–4 use the original textures. Stages 5–7 deepen the existing stains and add separate splashes near the hinge, clip and grip.

## In-game comparison

Captured in `c_buscity` with the same carried light for every weapon. Click any frame for a closer look.

| Weapon | Stage 2 · First hit | Stage 4 · Midway | Stage 7 · Maximum |
|---|---|---|---|
| **Switchblade** | ![Switchblade stage 2](images/blood-switchblade-2.jpg) | ![Switchblade stage 4](images/blood-switchblade-4.jpg) | ![Switchblade stage 7](images/blood-switchblade-7.jpg) |
| **Nightstick** | ![Nightstick stage 2](images/blood-nightstick-2.jpg) | ![Nightstick stage 4](images/blood-nightstick-4.jpg) | ![Nightstick stage 7](images/blood-nightstick-7.jpg) |
| **Axe** | ![Axe stage 2](images/blood-axe-2.jpg) | ![Axe stage 4](images/blood-axe-4.jpg) | ![Axe stage 7](images/blood-axe-7.jpg) |
| **Branch** | ![Branch stage 2](images/blood-branch-2.jpg) | ![Branch stage 4](images/blood-branch-4.jpg) | ![Branch stage 7](images/blood-branch-7.jpg) |
| **Sledgehammer** | ![Sledgehammer stage 2](images/blood-sledgehammer-2.jpg) | ![Sledgehammer stage 4](images/blood-sledgehammer-4.jpg) | ![Sledgehammer stage 7](images/blood-sledgehammer-7.jpg) |
| **Pickaxe** | ![Pickaxe stage 2](images/blood-pickaxe-2.jpg) | ![Pickaxe stage 4](images/blood-pickaxe-4.jpg) | ![Pickaxe stage 7](images/blood-pickaxe-7.jpg) |
| **Shovel** | ![Shovel stage 2](images/blood-shovel-2.jpg) | ![Shovel stage 4](images/blood-shovel-4.jpg) | ![Shovel stage 7](images/blood-shovel-7.jpg) |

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

Use `smn_blood` in the console to check the stage of the weapon in your hand. To compare the stages shown above, equip a weapon and enter `smn_blood 2`, `smn_blood 4` and `smn_blood 7` in turn. Use `smn_blood 1` to clean it.

## Good to know

- No file of the game is changed. The blood is painted over the weapon's own pictures while you play, in the background, so it also fits replaced models, textures and [outfits](outfits.md).
- In co-op, the host and the players who join all need MadSimon X to see it. For players who join, the switchblade stops at stage 4.
