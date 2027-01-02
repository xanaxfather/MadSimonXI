[← Back to the README](../README.md)

# Custom entities

Make your own monsters and objects. You start from one that the game already has, and change what you want in a small text file: its model, health, speed, sounds, or the side it fights on. No code is needed.

On this page: [make your first one](#make-your-first-one) · [all keys](#all-keys) · [objects](#statues-lamps-and-other-objects) · [textures and poses](#textures-and-poses) · [put it on a map](#put-it-on-a-map) · [if something is wrong](#if-something-is-wrong)

## Make your first one

1. In the game, look at a monster or an object.
2. Open the menu and choose **Entity → Make an entity of your own from it**. This writes a text file for you.
3. Choose **Setup → Custom content → Open the folder**. It opens `cryoffear\madsimon\entities`, where the new file is.
4. Open the file in Notepad, change what you like, and save it.
5. Back in the game, choose **Setup → Custom content → Look at all files again**. You don't have to restart.
6. Spawn it: open the **Spawn** tab and look under **Your own**. It is also at the end of the list of its own category.

You can do steps 2 and 6 in the console as well. The name of the file is the name of the entity, so `brute.txt` is `brute`:

| Command | What it does |
|---|---|
| `smn_entities new my_monster monster_slower` | Makes the file `my_monster.txt`, based on the Slower |
| `ent_create brute` | Spawns the entity from `brute.txt` |

Two finished examples come with the [assets](installation.md). Copy one if you want a head start:

- [Brute](../assets/cryoffear/madsimon/entities/brute.txt), a big Slower
- [Guardian](../assets/cryoffear/madsimon/entities/guardian.txt), a Faster that helps you

> [!TIP]
> Do you only want an existing monster to **look** different? Then a [skin pack](skins-and-sounds.md#make-a-skin) is the easier way.

## What a file looks like

Each line is a key, then its value:

```
name    "Brute"                                  // its name in the spawn menu
base    monster_slower                           // it is made from a Slower

model   brute.mdl                                // its own model
health  400                                      // 400 health points
speed   1.3                                      // 30% faster
damage  2                                        // hits twice as hard
size    1.25                                     // looks 25% bigger
sound   "slower/slower_attack*"  growl.mp3       // growls when it attacks
drop    weapon_syringe                           // leaves a syringe behind
```

- Only `base` is needed. What you leave out stays as it is in the base.
- Put quotes around anything with spaces.
- Everything after `//` is a comment. The tool skips it.

## All keys

### Basics

| Key | What it does |
|---|---|
| `base` | **Needed.** What it is made from: a name from the spawn menu, or any class of the game. `ent_dump` lists them |
| `name`, `help` | Its name and description in the spawn menu |
| `kind` | Its category in the spawn menu: `monster`, `item`, `weapon`, `ammo` or `misc`. Without it, the category of the base |

### Looks

| Key | What it does |
|---|---|
| `model` | A `.mdl` file, either next to the text file or in `models` |
| `size` | From `0.1` to `5` times as big. Only the looks change: shots hit where they would hit the normal one |
| `opacity` | From `0` (invisible) to `1` (solid) |
| `glow` | A shell of light in a color. Red, green and blue, each from 0 to 255: `glow 255 0 0` is red |
| `body`, `skin` | For models with several versions: which one to show |
| `animation` | The name of an animation in the model. For objects, not for monsters |
| `texture`, `pose` | Repaint parts of the model, or turn and resize its limbs. See [textures and poses](#textures-and-poses) |

### Strength and behavior

| Key | What it does |
|---|---|
| `health` | Health points |
| `speed` | How fast it walks and attacks, from `0.1` to `4` times |
| `damage` | How hard it hits, from `0` to `100` times |
| `side` | `normal`, `passive` (leaves you alone) or `ally` (fights the others) |
| `drop` | What it leaves behind when it dies. Names from the spawn menu |
| `sound` | Swaps one of its sounds, see below |

### Advanced

| Key | What it does |
|---|---|
| `set` | Sets a key of the level editor to a value |
| `place` | Where it stands on a map. [The console writes this for you](#put-it-on-a-map) |

### Sounds

A `sound` line has two parts: the sound of the game, then what to play instead.

```
sound   "slower/slower_pain1.wav"  my_scream.mp3
sound   "slower/slower_attack*"    growl.mp3
```

- The new sound can be a file from [madsimon/sounds](custom-sounds.md), another sound of the game, or `Muted`.
- A `*` at the end covers every sound that begins like this. The second line above changes all attack sounds of the Slower.
- Write several lines for the same sound, and one of them is picked at random each time.

Only this entity sounds different. To change a sound everywhere, use [custom sounds](custom-sounds.md).

## Statues, lamps and other objects

For anything that just stands there, use `env_model` as the base:

```
name       "Statue of Simon"
base       env_model
model      models/cutscene/player.mdl
animation  look_idle
```

## Textures and poses

This is the advanced part. You can repaint a model and bend its body without editing the model itself. The same lines work in the `.skin` files of [skin packs](skins-and-sounds.md#make-a-skin).

```
model   models/citalopram.mdl
texture head_tex.bmp withdrawal_head.bmp
texture hand.bmp withdrawal_hand.bmp
pose    "Bip01 Head" 1.08 0 -8 15 0.31
```

To try this example, copy `withdrawal_head.bmp` and `withdrawal_hand.bmp` from `madsimon/skins/afterhours/models` next to your entity file.

### Repaint a part: `texture`

Write the name of the texture inside the model, then your picture. Use one line for each texture.

Your picture has to be made like this:

1. Paint over the original texture, so that everything stays in the same spot.
2. Keep **exactly** the same width and height. In this example the head is 512×512 and the hand is 132×124. If you have to resize, do it before the next step.
3. Save it as an uncompressed **8-bit BMP** with a palette of **256 colors**.
4. Does the texture have see-through parts? Then the last color of the palette (number 255) is the see-through one. Use it for nothing else.

The model needs its textures inside the `.mdl` file, and all of its animations in one sequence group.

### Bend a part: `pose`

Write the name of a bone, then five numbers. Everything attached to that bone moves along.

| Number | In the example | What it does | Range |
|---|---|---|---|
| 1. Size | `1.08` | 1 is normal, so this head is 8% bigger | 0.1 to 4 |
| 2. Height | `0` | Moves the part up, or down with a minus. In game units | −48 to 48 |
| 3. Angle | `-8` | Tilts the part, in degrees | −360 to 360 |
| 4. Swing | `15` | How far the part sways back and forth, in degrees | −180 to 180 |
| 5. Speed | `0.31` | How many times it sways per second | 0 to 10 |

Set the last two to `0` if the part should hold still.

A pose only changes what you see. Shots still hit where the part would normally be.

### See your changes

Choose **Look at all files again**, then spawn a new one. Those that already stand on the map keep their old look.

Your original model is never changed. The tool builds its own copy in `madsimon/cache`.

## Put it on a map

Look at the spot and type `smn_entities place brute`. From now on it stands there whenever the map starts anew.

`smn_entities unplace brute` removes all of them from this map.

A map that you have already visited in a saved game stays as it was.

## If something is wrong

Look at **Setup → Custom content → Problems**. It names the line and the reason. Only that line is left out, the rest of the file still works.

| Problem | Reason |
|---|---|
| The model doesn't work | It needs the format of this game: at most 128 bones, and 2048 points in each part |
| The monster moves strangely | Its model should have the animations of its base. Others are matched by their names |
| `monster_custom` is refused | This monster for map makers can't be a base. The game forgets one of its sounds in saved games, and then can't load them |

## Good to know

- **Saved games** keep your entities. They also load without your files, and even without this tool. You then see the normal monster.
- **Chaos mode** does not pick your entities.
- **In co-op**, all entities stay as the game has them.
- `smn_entities` lists your entities, and `smn_entities reload` reads the files again.
- **Coming from the prototype build?** Wrong Number, Last Stop and Withdrawal are now part of the [After Hours](skins-and-sounds.md#after-hours) skin pack. Delete `wrongnumber.txt`, `laststop.txt` and `withdrawal.txt` from `madsimon/entities`. If you changed them, make a copy first.
