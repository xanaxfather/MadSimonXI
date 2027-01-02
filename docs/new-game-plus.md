# New Game+ and ghost races

Two ways to play the story again: with your weapons against tougher enemies, or against your own best time.

Both are boxes on the difficulty screen of a new game, below "Enable developer commentary".

<img src="images/new-game-plus.jpg" alt="The difficulty screen with the boxes New Game+ and Race against your ghost" width="560">

## New Game+

The box appears once you have seen an ending.

The mod remembers the weapons that you finish the story with. For that, you have to play from the first map to the credits, in single player. A game that you started from a chapter or with the console does not count.

If you finished the story before you had this version of the mod, it doesn't know your weapons. Simon then gets a pistol, some rounds and a nightstick.

- **Your weapons stay.** What Simon carried on the last map of the story lies around him when he wakes up in the alley. Take what you want.
- **Enemies are tougher.** They take more, hit harder and are faster, a bit more with each level:

| Level | Health | Damage | Speed |
|---|---|---|---|
| 1 | 1.25x | 1.2x | 1.05x |
| 2 | 1.5x | 1.4x | 1.1x |
| 3 | 1.75x | 1.6x | 1.15x |
| 4 | 2x | 1.8x | 1.2x |
| 5 | 2.25x | 2x | 1.25x |

- **Enemies stand in other places.** On each new map they trade places with others of the same size. Bosses and enemies that belong to a scene stay where they are. Maps that you come back to, and saved games, stay as they were.

Finish it again for the next level, up to 5. The level belongs to the saved game, so you can have a normal game next to it. Your saves also load without the mod, as normal games.

`smn_new_game_plus` in the console shows the level of this game and the next one. `smn_new_game_plus 3` starts one at level 3, even if you never finished the story.

## Ghost races

Tick **Race against your ghost** on the difficulty screen, or switch it on in Options > Gameplay at any time.

<img src="images/ghost.jpg" alt="A pale, see-through Simon in a cellar" width="820">

The mod remembers your fastest way through each map, from one door to the next. When you come that way again, a pale Simon walks it in front of you. At the exit you read how much faster or slower you were, and a faster run becomes the new ghost.

- The time stands still while the game is paused or loads.
- You can save and load on the way. The run goes on from there.
- Runs with noclip or another speed don't count.
- The ghost touches nothing, and enemies don't see it.

## Files

They are in `cryoffear`, and you can delete them at any time:

| File | Contents |
|---|---|
| `madsimon_newgameplus.txt` | The level of the next game and the weapons for it |
| `madsimon_ghosts` | One file for each way through a map |
