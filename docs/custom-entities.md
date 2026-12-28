[← Back to the README](../README.md)

# Custom entities

Make your own monsters and things from those of the game, with one small text file each. They can have another model, more health, other sounds, or fight on your side.

## Make one

1. Look at a monster or a thing in the game, open the menu and choose **Entity → Make an entity of your own from it**. Or type `smn_entities new my_monster monster_slower`.
2. Open the new file in `cryoffear\madsimon\entities`. **Setup → Custom content → Open the folder** gets you there.
3. Change it, and choose **Look at all files again**. The game does not have to be restarted.

Your entity is in the **Spawn** tab, under **Your own** and at the end of its list. The name of the file is its name for the console: `ent_create brute`.

The [assets](installation.md) include [Brute](../assets/cryoffear/madsimon/entities/brute.txt), a big Slower, and [Guardian](../assets/cryoffear/madsimon/entities/guardian.txt), a Faster that helps you.

For the three enemy prototypes, expand **Spawn → Your own** and highlight a name. The model turns in its idle pose with the new textures and bone movement. Press Enter to spawn it. Use a quantity of one and give the chainsaw boss room.

| Name | Base | Console |
|---|---|---|
| Wrong Number | Sawrunner in a yellow work jacket, with a quiet saw and phone sounds | `ent_create wrongnumber` |
| Last Stop | Sawer in railway work clothes, with a tilted mask | `ent_create laststop` |
| Withdrawal | Citalopram model with Slower melee behavior, taped eyes and restless hands | `ent_create withdrawal` |

```
name    "Brute"
base    monster_slower

model   brute.mdl
health  400
speed   1.3
damage  2
size    1.25
sound   "slower/slower_attack*"  growl.mp3
drop    weapon_syringe
```

## Keys

Only `base` is needed.

| Key | |
|---|---|
| `base` | What it is made from: a name of the spawn menu, or any class of the game (`ent_dump` lists them) |
| `name`, `help` | Name and description in the spawn menu |
| `kind` | Where it is in the spawn menu: `monster`, `item`, `weapon`, `ammo` or `misc`. Without it, where its base is |
| `model` | A `.mdl` file next to the text file, or in `models` |
| `texture` | Name inside the model and an indexed BMP next to the text file. Repeat for each slot. |
| `pose` | Bone name, scale, vertical offset, angle, swing and cycles per second. Only affects the drawing. |
| `animation` | The name of an animation of that model, for things that are no monsters |
| `health` | Health points |
| `speed` | How fast it walks and attacks, from 0.1 to 4 times |
| `damage` | How hard it hits, from 0 to 100 times |
| `size` | From 0.1 to 5 times. Only the looks: it is hit where the normal one would be |
| `opacity` | From 0, not to be seen, to 1 |
| `glow` | A shell of light: red, green and blue from 0 to 255 |
| `body`, `skin` | Which version of the model |
| `side` | `normal`, `passive` (leaves you alone) or `ally` (fights the others) |
| `sound` | A sound of the game and what to hear instead: a file of [madsimon/sounds](custom-sounds.md), another sound of the game, or `Muted`. A `*` at the end means all that begin like this. Several lines for the same sound: one of them at random |
| `drop` | What it leaves behind when it dies: names of the spawn menu |
| `set` | A key and its value, like in the level editor |
| `place` | Where it stands on a map, see below |

Put quotes around anything with spaces. `//` starts a comment.

A statue, a lamp or any other thing is best made from `env_model`:

```
name       "Statue of Simon"
base       env_model
model      models/cutscene/player.mdl
animation  look_idle
```

## Textures and poses

```
model   models/citalopram.mdl
texture head_tex.bmp withdrawal_head.bmp
texture hand.bmp withdrawal_hand.bmp
pose    "Bip01 Head" 1.08 0 -8 15 0.31
```

Use the model's UV layout and exact dimensions for each slot. Here the head is 512×512 and the hand is 132×124. Resize before converting to an uncompressed 8-bit Windows BMP with a 256-entry palette. For masked textures reserve index 255 for transparent pixels. Use a self-contained model with embedded textures and one sequence group. The tool builds a local version in `madsimon/cache` and leaves the original alone. Reload the files and spawn a fresh instance to see changes.

Each pose affects the vertices attached to that bone. Scale runs from 0.1 to 4, lift from −48 to 48 game units, rotation from −360 to 360 degrees, swing from −180 to 180 degrees and frequency from 0 to 10 Hz. Set swing and frequency to zero for a fixed angle. Hitboxes stay in their usual places.

## Put it on a map

Look at the place and type `smn_entities place brute`. From now on it stands there whenever the map starts anew. A map that is already in your saved game stays as it was. `smn_entities unplace brute` takes back all of its places on this map.

## Good to know

- Saved games keep your entities, and also load without the files, and without this tool. Without them, you see the normal monster.
- A mistake never takes the whole file away: the line is left out, and **Setup → Custom content → Problems** says what is wrong.
- Models need the format of this game: at most 128 bones and 2048 points in each part. A monster should have the animations of its base, others are matched by their name.
- `monster_custom`, the monster for map makers, cannot be a base. The game itself forgets one of its sounds in saved games, and then cannot load them.
- Chaos mode does not pick them. In co-op, all entities stay as the game has them.
- `smn_entities` lists yours, `smn_entities reload` reads the files again.
