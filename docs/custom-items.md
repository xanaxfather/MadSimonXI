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

## Pictures

The [Glass style](menu.md#style) of the menu shows a picture of every weapon. For your own ones, double-click `Make weapon icons.bat` in `cryoffear\madsimon\tools`. It renders the `world_model` of every item that has no picture yet, in both looks. It needs [Python](https://www.python.org/downloads/) and installs what else it needs by itself. Without it, the menu uses the picture of your script or turns the model into a simple one.

You can also drop a `.mdl` onto the file. For more, use the script from a command line in the same folder:

| Command | |
|---|---|
| `python make_icons.py` | Everything without a picture |
| `python make_icons.py weapon_mygun --again` | One item, also if it has a picture |
| `--style inventory` or `--style studio` | Only one of the two looks |
| `--mirror`, `--flip`, `--turn 90`, `--spin 15`, `--light 1.3` | If it faces the wrong way, stands on its head or is too dark |
| `--inventory` | Also makes the two pictures for the inventory of the game, and says what to write into your script |

The pictures are normal PNG files in `madsimon\icons` and `madsimon\icons\studio`, 300 x 220, named after the item. You can paint your own.

## Good to know

- Restart the game after a change.
- Each item needs **its own script file**. The game takes two weapons with the same script for one.
- If something is wrong, the item is left out and the console says why.
- An item shares its stack and ammunition with its base. If you carry syringes, a Medkit joins them, so use or drop them first. With one of the options for the [inventory](inventory.md) on, every item has its own stack and place, and only the spare ammunition is shared.
- Everybody who loads a saved game with the item needs its files.
