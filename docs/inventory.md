[← Back to the README](../README.md)

# Inventory

More room, larger stacks, and a way to empty the bag. Everything is in the menu under **Player → Inventory**, is off until you turn it on, and works in single player only.

<img src="images/inventory.jpg" alt="Both pages of an inventory with eleven items" width="820">

## Give all map keys

Adds every key and puzzle item that the current map uses, one of each. That includes the ones that a monster drops or that you get as a reward. Cassette tapes are left out.

This works in custom campaigns too, as long as the script of the item says `item_key`.

- **Not everything fits?** The command tells you how many did. Turn on **Unlimited inventory** and run it again.
- **The story doesn't go on?** Some events only start when you pick up the original item, so you may still have to get it.

## Infinite cassette tapes

On Nightmare, every save costs a tape. With this on, you can save with an empty bag, and your tapes are not used up. It works with or without **Unlimited stacking**.

## Heavy melee weapons

In single player, the Sledgehammer, Pickaxe and Shovel each take one normal place. You can carry all three, even with **Unlimited inventory** and **Unlimited stacking** off.

Each is a weapon of its own: you can equip, clean or drop it separately, and it keeps its own [blood](weapon-blood.md). With the [asset files](installation.md), the Pickaxe also has its own picture, name and description instead of those of the Sledgehammer.

## Unlimited inventory

When the inventory is full, the next item opens another page. A dot for each page shows where you are, with an arrow on each side. With more than six pages, or with **Pages as dots** off, you see **PAGE 1 / 2** instead.

| To turn the page | |
|---|---|
| Mouse | The arrows, or the wheel |
| Keyboard | **Page Up** and **Page Down**, or **Left** and **Right** |

- Items work the same on every page: use, drop, combine, clean.
- **Quick slots:** open the menu of an item and press **1**, **2** or **3**.
- **Two items on different pages:** to combine or dual wield them, choose the command, turn the page and click the second item.
- Empty pages disappear. A new item goes to the first free place.
- You can carry the M16 and AK-47 together. Each keeps its own magazine and they share spare ammunition.
- When you turn it off, nothing is lost. The pages stay until they are empty, but no new ones are added.

## Unlimited stacking

Carry as much ammunition and as many syringes, Medkits, flares and cassette tapes as you like, up to 30,000 of each. A number in the corner of the item shows how many you have, like **x3**. Magazines hold as much as before, and using something still uses it up.

- Dropping takes one from the stack.
- With **Unlimited inventory** or **Unlimited stacking** on, syringes and Medkits are counted separately.
- Weapons and quest items do not stack.
- When you turn it off, you keep what you have, but can't pick up more until you are below the normal limit.

## Backpack

In chapter 5 Simon loses his backpack, and the game takes away everything he carries, on every page. From then on, a page has three places instead of six.

**Backpack** gives it back or takes it away at any time. You don't lose anything: what doesn't fit moves to another page, even with **Unlimited inventory** off.

## Clearing

| Entry | Takes away |
|---|---|
| **Clear inventory** | Everything, with the spare ammunition |
| **Clear weapons** | Weapons, with what is loaded |
| **Clear ammunition** | Spare ammunition. Loaded magazines stay |
| **Clear healing items** | Syringes and Medkits |
| **Clear utility items** | Flashlights, lanterns, flares, the camera, tapes, the phone and the radio, and their parts |
| **Clear quest items** | Keys and parts |

The menu asks before it clears. **Preserve quest items** is on by default. It keeps keys, parts, the phone and the radio, because without them you may not be able to finish a map.

**Undo last clear** brings everything back to its old place, with ammunition, blood and quick slots. It works once, until the map changes or a game is loaded.

Unlocks and other saved games are never touched.

## Saved games

Pages, stacks and variants are kept in the saved game and between maps. Older saved games work as before.

A saved game with several pages also opens without the tool, but you only see the page that was open. The rest is still there when you load it with the tool again. Just don't save over it without the tool.

## Easier to read and use

Small additions that look like part of the game. Each one is an option under **Options → Gameplay** in the game's own menu, and off it leaves the game as it was.

<img src="images/comfort.jpg" alt="Document search, marks on the scissor halves, and a remembered locked door" width="820">

| Option | What it does | Default |
|---|---|---|
| **Esc closes keypads, padlocks and computers** | Esc does the same as their Close or Cancel button. A note that you are reading goes into the documents. Before, you had to click. | On |
| **Hold to drop items** | **Drop** has to be held for a moment. The button fills while you hold it, and letting go early drops nothing. | Off |
| **Show what was picked up** | Items, weapons and ammunition appear at the right edge for a few seconds, with their picture and how many there were. | On |
| **Inventory: amounts of stacked items** | **x3** in the corner of syringes, Medkits, flares and stacked tapes. | On |
| **Inventory: ammunition of guns** | Loaded and spare rounds in the corner of each gun, like **15 / 30**. | On |
| **Inventory: syringe gauge** | Ten marks under syringes and Medkits. Each one that you carry fills a mark, and the game allows ten. | On |
| **Inventory: pages as dots** | Dots for the pages of an [unlimited inventory](#unlimited-inventory) instead of **PAGE 1 / 2**. | On |
| **Documents: search, sorting and new ones** | See [the documents](#the-documents). | On |
| **Quick heal key** | See [quick heal](#quick-heal). H, Q, G, T, 6, Mouse 4, Mouse 5 or none. | H |
| **Remind me to save** | See [the save reminder](#save-reminder). Never, or after 10, 15, 20 or 30 minutes. | 15 minutes |
| **Way to the tape recorder** | Red smoke trail, Simon's words or compass. | Smoke trail |
| **Inventory: mark what can be combined** | Two small chain links on items that go together with something you have, like the two halves of the scissors. While you choose what to combine, only the matching items are marked. | On |
| **Pause while reading** | The game stands still while a note or the documents are open, so nothing can attack while you read. Pages and buttons can still be heard. Single player only. | On |
| **Remember locked doors** | See [locked doors](#locked-doors). | On |

A gun that you pick up also tells how many rounds are in it, like **+15 rounds**.

### Quick heal

Press the key, and Simon takes out a healing item, uses it, and goes back to what he held.

- All healing items heal the same. Syringes are used first, and Medkits are saved for later.
- It plays the usual animations, so it takes about three seconds and can be interrupted like any injection.
- With full health nothing is used, and Simon says that he doesn't need it.
- It does nothing while a screen of the game is open.

`smn_quick_heal` does the same and can be bound to any key.

### Save reminder

When you haven't saved for a while, Simon says so, and a hint shows the way to the nearest tape recorder for half a minute. If you still don't save, it comes back after the same time again. Saving or loading starts the time anew.

| Hint | What it is |
|---|---|
| **Red smoke trail** | Wisps of red smoke drift along the way. They follow the paths that the monsters of the map walk on. Where those end, they go in a straight line. |
| **Simon's words** | A thought in the game's own line of messages, like "There was a tape recorder up ahead, downstairs." |
| **Compass** | A thin line at the top of the screen with a mark for the way to go and the distance in meters. At its ends, the mark pulses and points to the side. |

<img src="images/smoke-trail.gif" alt="Walking down a hallway while wisps of red smoke lead around the corner" width="406"> <img src="images/compass.gif" alt="The compass at the top of the screen: its mark moves to the side as Simon looks around, and the distance counts down as he walks" width="406">

`smn_save_hint` shows the hint at once and prints how far it is.

### Locked doors

Simon remembers the locked doors that he has tried. Look at one again later, and he thinks "I already tried this door. It's locked.", so you don't walk back for nothing.

He says it at most every 45 seconds, not right after trying, and never once the door is open. The doors are kept in `madsimon_doors.txt` in the game folder, for every map and across saves.

### The documents

- **Search:** just type on the screen of the documents. It looks through the titles and the texts, but only of documents that you have read. **Backspace** deletes a letter. **Esc** clears the search, and the next **Esc** closes the screen.
- **Sort:** **Tab**, or a click on the sort order above the notebook, switches between the order in which you found them and A to Z.
- **New ones:** a drop of blood in the margin marks the documents that you found since you last opened the screen.

None of this is stored in your saved games.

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
| `smn_document_tools` | Search, sorting and marks for new documents, on by default. |
| `smn_documents_sort` | `1` sorts the documents A to Z. Tab switches it. |
| `smn_documents` | Opens the documents. |
| `smn_quick_heal` | Heals with the weakest healing item. |
| `smn_quick_heal_key` | The key for it as a Windows key code: `72` H (default), `0` none. |
| `smn_save_reminder` | Minutes without saving until the reminder, `15` by default, `0` never. |
| `smn_save_hint_style` | `1` smoke trail, `2` Simon's words, `3` compass. |
| `smn_combine_hints` | Chain links on items that can be combined, on by default. |
| `smn_pause_reading` | Pauses the game while a note or the documents are open, on by default. |
| `smn_locked_doors` | Simon remembers locked doors, on by default. |
| `smn_save_hint` | Shows the way to the nearest tape recorder now. |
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
