[← Back to the README](../README.md)

# Movement and doors

Three options in the game's own menu, under **Options → Gameplay**. They are off at first and are saved. You can change them at any time, also while playing: tick them and press **OK**. Saved games stay the same as without them.

The **Gameplay** tab is added by Mad Simon XI. It also has the switch for [weapon blood](weapon-blood.md).

## Half-Life movement

`smn_hl_movement 1` makes Simon move like Gordon Freeman in Half-Life 1. The idea comes from [ReCoF](https://github.com/caixax/ReCoF).

| | |
|---|---|
| Speed | 320 in every direction, with no sprint, no dodge and no loss of stamina |
| Wounds | No longer slow you down or make you trip |
| Jumping | Always the same height, and the view does not shake |
| Ducking | Takes 0.4 seconds instead of 0.6, and letting go at once lifts you up a step (the "ducktap") |
| Ladders | You climb them yourself: look up and walk into them, or press jump to let go |

- A ladder in a narrow shaft may let you off behind you. Jump at the top to get there.
- A few ladders have no room for a climber. They keep the game's own climb.
- With several players, all ladders keep the game's own climb. The host decides about the rest, for everybody who uses Mad Simon XI.
- The wheelchair keeps its own speed.

## Bunny hop speed cap

The game slows you down when you jump faster than 1.7 times your speed. Mad Simon XI has always removed that limit. `smn_bhop_cap 1` brings it back.

`smn_bhop` is something else: it jumps for you for as long as you hold the key.

## Skip door fades

`smn_door_skip 1` takes you through doors at once, in about 0.2 seconds instead of 1.6, without the black screen. The special doors of co-op maps are not changed.
