[← Back to the README](../README.md)

# Custom items

Add your own weapons and items to the game. Each one is a text file in `cryoffear\madsimon\items`, and no code is needed. It works like something the game already has, but with your models, pictures and texts.

## What you need

| | |
|---|---|
| **A base** | The weapon of the game that yours works like. Damage, ammunition, healing and sounds come from it |
| **Two models** | One for the hand and one for the ground |
| **An inventory script** | A text file with the name, description and pictures for the inventory |

## Make one

1. Put your models and your inventory script into folders below `cryoffear`. To see what a script looks like, open one of the game's in `inventoryitems/weapons`.
2. Make a text file in `cryoffear\madsimon\items`. Its name is the name for the console: `weapon_medkit.txt` becomes `weapon_medkit`.
3. Fill it in like the example below.
4. Restart the game.
5. Get your item from the **Spawn** tab, or with `give` and its name: `give weapon_medkit`.

## Example

This is the [file of the Medkit](../assets/cryoffear/madsimon/items/weapon_medkit.txt), shortened:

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

In words: the Medkit works like a syringe, but has its own models and its own page in the inventory. It shows its own icon instead of the one of the syringe, and its own text when you pick it up.

- Paths start in `cryoffear`.
- Put quotes around anything with spaces.
- Everything after `//` is a comment.

## Keys

These four are **needed**:

| Key | What it is |
|---|---|
| `base` | The weapon of the game that it works like |
| `view_model` | The model in the hand. It must have the same animations as the one of the base, in the same order |
| `world_model` | The model on the ground |
| `script` | The inventory script, in the format of the files in `inventoryitems/weapons`. Every item needs **its own**: the game takes two weapons with the same script for one |

These are optional:

| Key | What it is |
|---|---|
| `name`, `help` | Its name and description in the spawn menu |
| `kind` | Its category in the spawn menu: `weapon` (default), `item` or `ammo` |
| `hud_icon` | Swaps an icon on the screen. First the icon of the game, then your sprite, then how far to move it down |
| `text` | Swaps a message. First the text of the game, letter for letter, then yours |

You can use `hud_icon` and `text` as often as you like.

## Pictures

The [Glass style](menu.md#style) of the menu shows a picture of every weapon. A small program makes them for your items:

1. Install [Python](https://www.python.org/downloads/) if you don't have it.
2. Double-click `Make weapon icons.bat` in `cryoffear\madsimon\tools`. It installs the other things it needs by itself.

It makes a picture of the `world_model` of every item that has none yet, in both looks. To make only one, drop a `.mdl` file onto `Make weapon icons.bat`.

Without these pictures, the menu uses the one from your inventory script, or makes a simple one from the model.

You can also paint your own. They are normal PNG files of 300 x 220, named after the item: one in `madsimon\icons`, one in `madsimon\icons\studio`.

For more control, open a command line in the `tools` folder:

| Command | What it does |
|---|---|
| `python make_icons.py` | Makes every picture that is missing |
| `python make_icons.py weapon_mygun --again` | Makes the pictures of one item, even if it has some |

You can add these to either command:

| Option | What it does |
|---|---|
| `--style inventory` or `--style studio` | Only one of the two looks |
| `--mirror`, `--turn 90`, `--spin 15` | For a weapon that faces the wrong way |
| `--flip` | For one that stands on its head |
| `--light 1.3` | For one that is too dark |
| `--inventory` | Also makes the two pictures for the game's own inventory, and says what to write into your script |

## Good to know

- **Restart the game** after every change.
- **If an item is missing**, something in its file is wrong. The console says what.
- **Your item shares its stack and ammunition with its base.** If you carry syringes, a Medkit joins them and looks like one. Use or drop the syringes first.
- **To give every item its own place**, switch on one of the options for the [inventory](inventory.md). Then only the spare ammunition is shared.
- **Sharing a saved game?** Whoever loads it needs the files of the item as well.
