[← Back to the README](../README.md)

# Inventory

More room, larger stacks, and a way to empty the bag. Everything is in the menu under **Player → Inventory**, is off until you turn it on, and works in single player only.

<img src="images/inventory.jpg" alt="Both pages of an inventory with eleven items" width="820">

## Give all map keys

Adds one of each key and puzzle item referenced by the current map, including scripted rewards and monster drops. Custom campaigns can use their own folders and filenames. The item script must declare `item_key`. Cassette tapes are excluded.

The command checks every page and reports how many items fit. If any are missing for lack of space, turn on **Unlimited inventory** and run it again. Taking a key this way skips its pickup triggers, so some story events may still need the original pickup.

## Infinite cassette tapes

On Nightmare, use a tape recorder even with an empty bag. Saving leaves your tape count alone. Turn this off to spend tape uses again. **Unlimited stacking** is independent.

## Heavy melee weapons

In single player, the Sledgehammer, Pickaxe and Shovel each take one regular slot. You can carry all three with **Unlimited inventory** and **Unlimited stacking** off. Each keeps its own [blood stage](weapon-blood.md) and can be equipped, cleaned or dropped separately. With the [asset files](installation.md), the Pickaxe also has its own picture and description instead of the Sledgehammer's. Messages about dual wielding call each of them by its own name.

## Unlimited inventory

When the inventory is full, the next item opens another page. The inventory screen then shows a dot for each page, the open one filled, with an arrow on each side. With more than six pages, or with **Pages as dots** off, it says **PAGE 1 / 2** instead.

| To turn the page | |
|---|---|
| Mouse | The arrows, or the wheel |
| Keyboard | **Page Up** and **Page Down**, or **Left** and **Right** |

- Items on every page can be used, dropped, combined, cleaned and put on a quick slot. To combine or dual wield two items from different pages, choose the command, turn the page and click the second item.
- Empty pages disappear. A new item goes to the first free place.
- You can carry the M16 and AK-47 together. Each keeps its own magazine and they share spare ammunition.
- When you turn it off, nothing is lost. The pages stay until they are empty, but no new ones are added.

## Unlimited stacking

Ammunition, syringes, Medkits, flares and cassette tapes have no limit of their own any more, only a common one of 30,000. Magazines hold as much as before, and using something still uses it up. A number in the corner of the item shows how many you have, like **x3**.

- Dropping takes one from the stack.
- Syringes and Medkits are counted separately as soon as one of the two options is on.
- Weapons and quest items do not stack.
- When you turn it off, you keep what you have, but can't pick up more until you are below the normal limit.

## Backpack

Simon loses his backpack in chapter 5 and has three places instead of six from then on. The game also takes away what he carries, on every page. After that, pages have three places each.

**Backpack** gives it back or takes it away at any time. Nothing gets lost: what does not fit moves to another page, even with *Unlimited inventory* off.

## Clearing

| Entry | Takes away |
|---|---|
| **Clear inventory** | Everything, with the spare ammunition |
| **Clear weapons** | Weapons, with what is loaded |
| **Clear ammunition** | Spare ammunition. Loaded magazines stay |
| **Clear healing items** | Syringes and Medkits |
| **Clear utility items** | Flashlights, lanterns, flares, the camera, tapes, the phone and the radio, and their parts |
| **Clear quest items** | Keys and parts |

The menu asks before it clears. **Preserve quest items** is on by default and keeps keys, parts, the phone and the radio, as a map may not be possible to finish without them.

**Undo last clear** brings everything back to its old place, with ammunition, blood and quick slots. It works once, until the map changes or a game is loaded.

Unlocks and other saved games are never touched.

## Saved games

Pages, stacks and variants are kept in the saved game and between maps. Older saved games work as before.

A saved game with several pages also opens without the tool, but then shows only the page that was open. Load it with the tool to get to the rest, and don't save over it without.

## Easier to read and use

Small additions that look like part of the game. Each one is an option under **Options → Gameplay** in the game's own menu, and off it leaves the game as it was.

| Option | What it does | Default |
|---|---|---|
| **Esc closes keypads, padlocks and computers** | Esc leaves these screens as their own Close or Cancel button does. Before, only a click did. | On |
| **Hold to drop items** | **Drop** has to be held for a moment. The button fills while you hold it, and letting go early drops nothing. | Off |
| **Show what was picked up** | Items, weapons and ammunition appear at the right edge for a few seconds, with their picture and how many there were. | On |
| **Inventory: amounts of stacked items** | **x3** in the corner of syringes, Medkits, flares and stacked tapes. | On |
| **Inventory: ammunition of guns** | Loaded and spare rounds in the corner of each gun, like **15 / 30**. | On |
| **Inventory: syringe gauge** | Ten marks under syringes and Medkits, one for each that you carry out of the ten the game allows. | On |
| **Inventory: pages as dots** | Dots for the pages of an [unlimited inventory](#unlimited-inventory) instead of **PAGE 1 / 2**. | On |

## Commands

| Command | What it does |
|---|---|
| `smn_give_keys` | Adds missing keys and puzzle items from this map. |
| `smn_infinite_tapes` | Set to `1` for free saves at Nightmare tape recorders. |
| `smn_unlimited_inventory` | When set to `1`, a full inventory gets another page. |
| `smn_unlimited_stacking` | When set to `1`, stacks have no limit of their own. |
| `smn_esc_closes` | Esc closes keypads, padlocks and computers, on by default. |
| `smn_hold_to_drop` | Drop only after holding the button. |
| `smn_pickup_notes` | Shows what was picked up at the right edge, on by default. |
| `smn_stack_sizes` | Amounts in the corner of stacked items, on by default. |
| `smn_ammo_counts` | Loaded and spare rounds on guns, on by default. |
| `smn_healing_gauge` | Marks under syringes and Medkits, on by default. |
| `smn_page_dots` | Dots for the pages, on by default. |
| `smn_preserve_quest_items` | Clearing keeps quest items, on by default. |
| `smn_clear_inventory` | Clears the inventory. The commands don't ask first. |
| `smn_clear_weapons` | Clears the weapons. |
| `smn_clear_ammo` | Clears the spare ammunition. |
| `smn_clear_healing` | Clears the healing items. |
| `smn_clear_utility` | Clears the utility items. |
| `smn_clear_quest` | Clears the quest items. |
| `smn_undo_clear` | Brings back what was cleared last. |
| `smn_backpack` | Takes the backpack away or gives it back. `1` and `0` work as well. |
| `smn_inventory` | Lists all pages and amounts in the console. |
| `smn_inventory_next`, `smn_inventory_prev` | Turn the page. Can be bound to a key. |
