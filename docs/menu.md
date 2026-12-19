[← Back to the README](../README.md)

# Menu

Press **Insert** to open or close it. The panels and sounds come from your own game files, nothing is bundled.

<img src="images/menu.jpg" alt="The spawn menu" width="520">

| Key | Action |
|---|---|
| Arrow keys, mouse | Move |
| **Enter** | Use or open |
| **Tab** | Next tab |
| **Esc** | Back, or close |
| Letters | Search, on the Spawn and Chaos tabs |

**Home** hides or shows the info text on the right of the screen, with the menu open or closed. The choice is kept.

## Other keys

No Insert key, or only with Fn? Choose another one:

1. Open the menu. If you cannot, type `smn_menu` into the console.
2. Go to **Menu key** on the Player tab and press **Enter**.
3. Press the key you want. **Esc** cancels.

**Info text key** on the View tab works the same way. Letters, digits and the keys of the menu itself cannot be used. A key you choose no longer does anything else in the game, so leave out F5 and F9 if you use quick save.

## Tabs

| Tab | Contents |
|---|---|
| **Player** | God mode, noclip, infinite health and stamina, bunny hop, the [inventory](inventory.md), the menu key |
| **Weapons** | Infinite ammo, no recoil, no spread, no reload, full auto, fire rate, infinite penetration, melee speed and reach, offhand pairing, no view shake, first draw, one-hit kills, damage multiplier, [blood stage](weapon-blood.md) and shortcuts to weapons and ammunition |
| **View** | Triggers, hitboxes, the event log, the info text and vertical sync |
| **Entity** | Select, inspect, carry, move, rotate and freeze |
| **Spawn** | Create things |
| **Positions** | Save and load positions |
| **Chaos** | [Chaos mode](chaos-mode.md) |

Options that change how the game itself plays are not in here, but in the game's own menu under **Options → Gameplay**: [Half-Life movement, the bunny hop speed cap, door fades](movement.md) and [weapon blood](weapon-blood.md).

## Extra weapon pairs

Enable **Dual wield anything** under **Weapons**. Hold a weapon and choose **Pin or release offhand**, then equip a different weapon. Primary fire uses the visible weapon. Secondary fire (`+attack2`) uses the pinned weapon. Turn on **Full auto** to repeat shots. Equip the pinned weapon to reload it.

Use the regular inventory pairing for built-in combinations with two animated hands. Extra pairs show only the main weapon. The offhand uses the weapon's primary attack. Special actions like aiming through a scope stay with the main weapon. Changing maps clears the pin.

## Spawn menu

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
- **Right** or a click on the small picture puts a weapon or an item straight into your inventory.
- **Weapons** includes the Pickaxe, Shovel, Browning HP and the AK-47 from Out of It. The Pickaxe, Shovel and Sledgehammer count as one weapon, and so do the AK-47 and the M16. Drop the one you have before you take another, or turn on [Unlimited inventory](inventory.md) to carry all of them.
- **Items** includes the Old flashlight and the Doctor and Simon lanterns. Character variants change the first-person model and keep the base weapon's stats.
- **Quest items** lists keys and puzzle pieces by inventory name. Search by script name to distinguish similar items. Spawning one does not replay its original map triggers.
- **Items → Medkit** heals like a syringe. It needs the [asset files](../assets/cryoffear).
- Medkits and syringes share one inventory stack, unless one of the options for the [inventory](inventory.md) is on. Without them, pick up the Medkit first to see its name, icon and animation. If you already have syringes, use or drop them first.
- [Your own weapons and items](custom-items.md) are listed here, too.
- **Undo** removes the last thing you created, then the one before.
- Every weapon can be used before it is unlocked, including the TMP and the MP5.

The roof boss is left out because it crashes every map except its own.

## Commands

| Command | What it does |
|---|---|
| `smn_menu` | Opens or closes the menu. |
| `smn_menu_key` | Virtual key code of the menu key. Default is `45` (Insert), `0` disables it. Easier to set in the menu. |
| `smn_info_key` | Virtual key code of the key for the info text. Default is `36` (Home), `0` disables it. |
