[← Back to the README](../README.md)

# Skins and sounds

Play with the monsters, music and weapon sounds of other mods, without replacing any file of the game. Each mod is a **pack**. You can have as many as you like, and switch between them in the middle of a game.

<img src="images/monster-skins.jpg" alt="A Slower, a Faceless, a Suicider and a Stranger in the subway tunnel, original on the left and custom on the right" width="820">

On this page: [choose a pack](#choose-a-pack) · [the packs that are included](#included-packs) · [add a pack](#packs) · [make a skin](#make-a-skin) · [movement and reloads](#movement-and-reloads)

## Choose a pack

Open **Setup → Skins and sounds**. Everything starts with **Original**, and you can set each option on its own.

| Option | Values |
|---|---|
| **Monster skins** | **Original**, one of your packs, or **All packs**. Every monster gets a random look when it appears, and its sounds always match |
| **Mix with the original** | Half of the monsters stay original. The other half wears the skins that you chose |
| **Music** | **Original**, one pack or all. The song that plays starts again in its other version |
| **Weapon sounds** | **Original**, one pack or all: shots, reloading, hits and the empty gun |

<img src="images/skins-menu.jpg" alt="The options on the Setup tab" width="420">

To use everything of one pack at once, go to **Setup → Custom content**. It lists your packs and what each one is used for.

### What to expect

- **A monster keeps its look** for as long as it exists, also in a saved game.
- **Switching takes a moment.** The monsters change one after the other, the nearest first, while the game keeps running.
- **What a pack doesn't have** stays original.
- **Saved games** also load without the packs.
- **In co-op** the monsters stay original.

### In cutscenes

- Cutscenes follow the option **Monster skins**. With several packs, all figures in the cutscenes of a map match each other. They are picked anew each time you load.
- The Slower that attacks Simon in a cutscene has a random custom look, with the hammer that he drags behind him. You then fight the same one.
- Other figures keep their look as well when they turn into a real monster.
- Simon wears [your outfit](outfits.md), except where the story gives him another one.

## Included packs

Both come with the [assets](installation.md).

### After Hours

Choose it under **Setup → Skins and sounds → Monster skins → After Hours**. It changes how these monsters look. Their behavior, sounds and hitboxes stay the same.

| In the Spawn menu | Looks |
|---|---|
| Sawrunner | Wrong Number |
| Boss: chainsaw | Last Stop |
| Flyer | Face Down, Lights Out, Bedridden V2, Bedridden V1 |
| Crazy woman | Under the Ice, Mouthful |
| Citalopram | Withdrawal |

Highlight a monster under **Spawn → Monsters and entities** and press **Left** or **Right** to look at each one. This is only a preview: what you spawn still gets a random look.

Citalopram can only be looked at there, not spawned. You meet it on the maps that use its model.

### Ariel Kruger's Modding Pack

The monsters and weapon sounds of the [Modding Pack](https://www.moddb.com/mods/modding-pack) by ArielKruger on ModDB. The pack collects work of others: its author gives the credit for the skins and models to their original creators.

The music is not included, as it is too large (650 MB). To have it as well, download the pack and put its songs into `skins\arielkruger\mp3`. Without them you hear the original music.

### How often you see each look

With **Mix with the original** on, half of the monsters are original and the looks share the rest. If one pack has one look for a monster and another pack has one too:

| Look | Chance |
|---|---|
| Original | 50% |
| The one of the first pack | 25% |
| The one of the second pack | 25% |

Every look has the same chance, so a pack with more looks for a monster shows up more often.

## Packs

### Add a pack

1. Copy the folder of the mod into `cryoffear\madsimon\skins`. It may have a few folders inside, like `My mod\cryoffear\models`.
2. Choose **Setup → Custom content → Look at all files again**.
3. Choose it under **Setup → Skins and sounds**.

### What can be in a pack

A pack needs only one of the first three. Other files in it do no harm.

| In the pack | What it is for |
|---|---|
| `models` | Monsters, with the same names as in the `models` folder of the game |
| `sound` | Sounds, with the same names as in `sound`. The folders `weapons` and `weapons_new` belong to **Weapon sounds**, all others to **Monster skins** |
| `mp3` | Music, with the same names as in `mp3` |

These text files are optional:

| File | What it is for |
|---|---|
| `pack.txt` | About the pack: `name`, `author`, `link` and `help`, each on its own line and in quotes |
| `variants.txt` | [Several models for one monster](#several-looks-for-one-monster) |
| `descriptions.txt` | [A short story](#a-story-for-the-spawn-menu) about each monster, for the Spawn menu |
| `models/*.skin` | [New textures and poses](#make-a-skin) for a model, or a name for it |

Packs in the old folder `madsimon\custom` still work. The tool also keeps short names for long paths in `madsimon\cache`, which you can delete at any time.

### Several looks for one monster

**The simple way:** add `~2`, `~3` and so on to the file name. `slower~2.mdl` is a second model for the Slower. This works for sounds too: with `slower_pain1.wav` and `slower_pain1~2.wav`, each custom monster uses one of the two and stays with it.

**With `variants.txt`:** write the name of the original model, a colon, and all the models it may use:

```
slower: slower sloweraxe slowerhammer
```

Now every Slower looks like one of these three. A model that has no line uses the custom one with the same name.

**For cutscenes:** the model of a cutscene has the monster built in. Write a `=` and the matching monster behind it, and the one you fight next looks the same:

```
cutscene/both: cutscene/both2=sloweraxe
```

### A story for the Spawn menu

Both included packs tell a short story about every look, below its picture. To write your own, put one line for each model into `descriptions.txt`:

```
lightsout: He lived under a little girl's bed for years.
slower 2: Worked at the slaughterhouse.
```

If a model has several looks inside, add a number: `slower 2` is the second one. Stay below 170 letters, so that the text fits. Original monsters keep their usual help text.

## Make a skin

A `.skin` file repaints a model that already exists, so you don't need a model of your own.

1. Make a folder for your pack in `madsimon\skins`, with a folder `models` inside.
2. Put a text file in there, named after the model that you want to change. For `citalopram.mdl` it is `citalopram.skin`.
3. Put your painted textures next to it. They must be BMP files of a certain kind, see [textures and poses](custom-entities.md#textures-and-poses).
4. Write what to change, as below.
5. Choose **Look at all files again**, and then your pack.

```
name    "Withdrawal"
texture head_tex.bmp withdrawal_head.bmp
pose    "Bip01 Head" 1.08 0 -8 15 0.31
```

| Line | What it does |
|---|---|
| `name` | The name in the Spawn menu. Without it, you see the usual name of the monster |
| `texture` | First the texture inside the model, then your picture |
| `pose` | Bends or resizes a part of the body. The numbers are [explained here](custom-entities.md#bend-a-part-pose) |
| `eyes` | Only if you moved the eyes, see below |

For a finished example, look at [citalopram.skin](../assets/cryoffear/madsimon/skins/afterhours/models/citalopram.skin).

- **Which model it uses:** the one in your pack if there is one with this name, otherwise the one of the game.
- **Only a name:** a file with nothing but a `name` line gives a label to a model of your pack.
- **Several skins for one monster:** give them any names and list them in [variants.txt](#several-looks-for-one-monster). After Hours does this with its four Flyers.

### If you moved the eyes

With [Eyes in the dark](world-camera.md#picture-options), the eyes of monsters shine in the flashlight. The tool knows where they are on the heads of the game and of both included packs. If you paint them in another place, add an `eyes` line:

```
eyes    1.47 6.87 4.79 -1.25 6.88 4.79
```

These are three numbers for each eye, for one or two eyes: where it is, seen from the bone of the head and before any `pose`. `smn_eyes_places` shows where they end up in the picture.

## Make a pack from a mod that replaces files

This is for people who have the source of Mad Simon XI. `tools/skins/make_pack.py` turns one or more of these mods into a pack. It needs Python with numpy and the untouched files of the game:

```
python -B tools/skins/make_pack.py <cryoffear> <output folder> <mod> [<another mod>]
```

Then copy [variants.txt](../assets/cryoffear/madsimon/skins/arielkruger/variants.txt) next to the result.

- It leaves out every file that is the same as in the game.
- It makes some models that the mod doesn't have: both cutscenes with a Slower, with every custom Slower and Simon's own clothes, and the scare of the Dreamer. `recast.py` moves the Slowers onto the skeleton of the cutscene for this.

## Commands

| Command | What it does |
|---|---|
| `smn_skins` | Lists the packs and which ones are used |
| `smn_skins use <pack>` | Uses a pack for everything. Write its name, a part of it or its number, or `all` or `original` |
| `smn_skins use <pack> monsters` | Uses only its monsters. `music` and `weapons` work as well |
| `smn_skins map` | Shows what each monster on the map wears |
| `smn_skins reload` | Reads the folders again |

To change single sounds you don't need a pack, see [custom sounds](custom-sounds.md).

## Movement and reloads

Six options on the **Gameplay** tab of the game's own options. All are on by default, and each works without the others.

**Sound**

| Option | What it does |
|---|---|
| **Enhanced footsteps** | Your left and right foot come from their own side, and steps don't repeat themselves. You hear whether you sneak, run, sprint or land |
| **Footstep reflections** | Your steps echo from the walls around you, and ring on in rooms and tunnels. The bigger the room, the longer. Carpet and snow swallow most of it |
| **Room echo** | The same echo for all other sounds: shots, monsters, doors and things that fall |
| **Muffled sounds behind walls** | What is behind a wall or a closed door sounds dull. Open the door, and it is clear again |

**Weapons**

| Option | What it does |
|---|---|
| **Lower weapon near walls** | Simon pulls the weapon back when he stands right in front of a wall. Your aim stays the same |
| **Physical magazine drops** | The empty magazine falls to the ground when you reload, and fades after 14 seconds. It holds no ammunition |

<details>
<summary><b>More about these options</b></summary>

- **Enhanced footsteps** are made from the game's own recordings. No recording repeats within three steps, and when you stop, the other foot follows with a last quiet step.
- **Footstep reflections** work with and without Enhanced footsteps. The echo of a near wall comes sooner than that of a far one. Under the open sky you only hear the walls. `smn_step_reflections 2` makes the echo twice as loud, `0.5` half as loud.
- **Room echo** never makes a place quieter than before: where a map asks for an echo of its own, there is at least that much. Under water and in the strange places of nightmares, the effect of the game stays.
- **Muffled sounds:** the thicker the wall, the duller the sound. What is just around a corner stays almost as it is. Padlocks, keypads and other riddles in front of Simon are always clear.
- **Magazine drops:** the Glock, VP70, P345, TMP, G43 and M16 have their own magazines. The MP5, FAMAS and Browning use similar ones. With a custom reload animation that the tool doesn't know, no magazine drops.

</details>
