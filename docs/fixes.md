# Bug fixes

MadSimon X fixes bugs of Cry of Fear while it runs. There is nothing to turn on, and no file of the game is changed. The fixes only repair mistakes. They don't change how the game is meant to look or play.

Most of these bugs were found and first fixed by caixax for [ReCoF](https://github.com/caixax/ReCoF), which is built on [DeCoF](https://github.com/caixax/DeCoF), a reconstruction of the game's source. The fixes here are written again for the original game. The numbers are the ones of ReCoF's bug list.

## Start, menus and sound

| | |
|---|---|
| Letters in menus are no longer cut off ("1.00" looked like "1.CC") | own |
| The game no longer freezes for about 18 seconds before the main menu | B301 |
| Closing the window ends the game properly instead of with a crash | B352 |
| Sounds and voices go on where they stopped when you leave the pause menu | B544 |
| The game may use all processor cores, not only the first | B254 |

## Crashes and getting stuck

| | |
|---|---|
| Crashes in the statue puzzle, the fight on the roof and with companions | B066, B069, B092 |
| A crash between two maps | B573 |
| Doors of the last map could be drawn on the next one | B177 |
| You can't get stuck in the wheelchair again after the last fight | B123, B006 |

## Monsters

| | |
|---|---|
| Monsters no longer walk through thin walls, or end up in one after a scene | B118, B119 |
| They turn at the same speed at any frame rate | B117 |
| They see from their eyes, not from a random place | B085 |
| Exploding heads hurt those nearby, not somewhere else | B051 |
| Crawlers make their crawling sounds | B303 |
| The saw hits at its own pace instead of with every frame | B047 |
| Dead babies stay dead | B048 |
| The fourth Twitcher and the Faceless use their own health and damage | B025, B026 |
| Monsters of custom campaigns keep all of their sounds after loading | B050 |

## Player and story

| | |
|---|---|
| The nightstick's three attacks work as intended | B022 |
| The doctor's mask stays off after a level change | B289 |
| A morphine trip and the blur of a map no longer end each other | B569 |
| A score of 9 to 12 gets its grade | B080 |
| Hoodies and book pages no longer disappear because of a later one | B567 |
| The right player sets off a trigger with three players | B079 |
| Combining two items no longer affects the next click | B151 |
| Flickering lights come back whole after loading | B227 |
| A tape recorder that refuses to save no longer allows saving from the console | B242 |

## Picture

| | |
|---|---|
| One map without its sky no longer turns off all later skies | B586 |
| Smoke, sparks and other effects no longer go missing at random | B542 |
| They face the camera in scenes | B543 |
| The light of the night vision is no longer doubled | B198 |

## Speed and memory

| | |
|---|---|
| The water no longer takes new memory with every map, up to about 100 MB | B182, B192, B568 |
| Maps without water no longer pay for its effect | B194 |
| A lamp out of sight no longer makes the game draw most walls twice | B291 |
| Less work for the blur, for effects and for the pictures in the inventory | B196, B334, B342 |

## Left out

- **Changes to the look or the rules, and new features.** ReCoF has many of them, such as its options, menus, fonts and the movement of Half-Life. They are not bugs.
- **Most bugs that only happen in co-op.**
- **Fixes that rebuild large parts of the renderer, or load files in the background.** They are too big to add to the running game.
- **Fixes for `cof.exe` itself**, such as its memory limit. MadSimon X is only loaded later.
- **B086**, which would change the format of saved games.
- **Bugs that can't be seen in this version of the game.**

If a fix doesn't fit your copy of the game, it stays off and its number is shown in the console when the game starts.
