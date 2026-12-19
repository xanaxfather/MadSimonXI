[← Back to the README](../README.md)

# Custom items

Every file in `cryoffear\madsimon\items` adds a weapon or an item. No code is needed. The item works like one of the game, with its own models, pictures and texts.

## Example

The file of the Medkit, [weapon_medkit.txt](../assets/cryoffear/madsimon/items/weapon_medkit.txt), in short:

```
name         "Medkit"
kind         item
help         "Syringe healing with a new animation."

base         weapon_syringe
view_model   models/weapons/medkit/v_medkit.mdl
world_model  models/weapons/medkit/w_medkit.mdl
script       inventoryitems/weapons/weapon_medkit.txt

hud_icon     cof_syringe_icon  sprites/cof_medkit_icon.spr  -8

text  "Picked up a syringe"  "Picked up a medkit"
```

The name of the file is the name for the console: `give weapon_medkit`.

## Keys

| Key | |
|---|---|
| `base` | **Needed.** The weapon of the game that it works like. Damage, ammunition, healing and sounds come from it. |
| `view_model` | **Needed.** The model in the hand. It must have the same animations in the same order as the one of the base. |
| `world_model` | **Needed.** The model on the ground |
| `script` | **Needed.** Name, description and pictures for the inventory, in the format of the files in `inventoryitems/weapons` |
| `name` | Name in the spawn menu |
| `help` | Description in the spawn menu |
| `kind` | Where it is in the spawn menu: `weapon` (default), `item` or `ammo` |
| `hud_icon` | An icon of the game, the sprite to show instead, and how far to move it down. Can be used several times. |
| `text` | A text of the game, letter for letter, and the one to show instead. Can be used several times. |

Paths start in `cryoffear`. Put quotes around anything with spaces. `//` starts a comment.

## Good to know

- Restart the game after a change.
- Each item needs **its own script file**. The game takes two weapons with the same script for one.
- If something is wrong, the item is left out and the console says why.
- An item shares its stack and ammunition with its base. If you carry syringes, a Medkit joins them, so use or drop them first. With one of the options for the [inventory](inventory.md) on, every item has its own stack and place, and only the spare ammunition is shared.
- Everybody who loads a saved game with the item needs its files.
