[← Back to the README](../README.md)

# Skins and sounds

Play with the monsters, music and weapon sounds of another mod, without replacing any file of the game. Each mod is a pack of its own. You can have as many as you like, and switch between them in the middle of a game.

<img src="images/monster-skins.jpg" alt="A Slower, a Faceless, a Suicider and a Stranger in the subway tunnel, original on the left and custom on the right" width="820">

## Options

**Setup → Skins and sounds**. They are independent of each other and start with **Original**. **Setup â†’ Custom content** lists the packs with what they are used for, and uses everything of one at once.

| Option | Values |
|---|---|
| **Monster skins** | **Original**, one of your packs, or **All packs**: every monster gets one of them when it appears. Its sounds always match its looks |
| **Mix with the original** | Each independent monster roll has a 50% chance to stay original. The other half is shared across compatible versions in the selected pack or packs. |
| **Music** | **Original**, one pack or all. The song that plays starts again in its other version |
| **Weapon sounds** | **Original**, one pack or all: shots, reloading, hits and the empty gun |

<img src="images/skins-menu.jpg" alt="The options on the Setup tab" width="420">

- A monster keeps its looks for as long as it exists, also in a saved game.
- A custom model with several versions uses all of them, and several models can belong to one monster.
- When you switch in the middle of a game, the monsters change one after the other, the nearest first. The files are read in the background, so the game keeps running.
- What has no custom version stays original.
- Cutscenes belong to **Monster skins**. Simon wears [your outfit](outfits.md) in them, except where the story gives him another one. With several packs, all figures of a map's cutscenes are of the same kind, drawn anew each time you load.
- The Slower that attacks Simon in a cutscene is a random one of all custom ones, with the hammer that he drags behind him. The one you fight afterwards is the same.
- If a figure of a cutscene turns into a real monster, it keeps its looks.
- Saved games also load without the custom files.
- In co-op the monsters stay original.

## Movement and reloads

The game's **Gameplay** tab has six independent switches, all on by default.

- **Enhanced footsteps** builds each step from the game's own recordings instead of playing one of them in the middle of your head. Left and right foot come from their side, and no recording repeats within three steps. Sneaking rolls the foot down softly, running has weight, sprinting hits short and hard, and a landing brings down both feet. When you stop, the other foot follows with a last quiet step.
- **Footstep reflections** lets the place around you answer. The nearest walls send each step back from their direction, later the further away they are. Rooms, tunnels and halls ring on, longer the bigger they are. Under the open sky you only hear the walls. Carpet and snow swallow most of it. `smn_step_reflections 2` makes it twice as loud, `0.5` half as loud. It works with and without Enhanced footsteps.
- **Room echo** does the same for all other sounds: shots, monsters, doors and things that fall. The nearest walls answer first, then the whole room. Where a map asks for an echo of its own, there is at least as much as before. Under water and in the strange places of nightmares the effect of the game stays.
- **Muffled sounds behind walls** takes the high part away from what is behind a wall or a closed door, more the thicker the wall is. Open the door, and it is clear again. Something that is just around a corner stays almost as it is. Padlocks, keypads and other riddles that Simon has in front of him are always clear.
- **Lower weapon near walls** moves the first-person model down and back as you face a wall. Your aim stays the same.
- **Physical magazine drops** uses the magazine removal sound cue in first-person animations. The magazine bounces and fades after 14 seconds. It holds no usable ammo. The Glock, VP70, P345, TMP, G43 and M16 use their own models. The MP5, FAMAS and Browning cues use similar magazines. Custom animations without a supported cue skip the effect.

## Packs

Every folder in `cryoffear\madsimon\skins` is a pack. To add a mod, copy its folder there. It does not matter if the files are a few folders deeper, like in `My mod\cryoffear\models`. Then choose **Setup â†’ Custom content â†’ Look at all files again**.

| In the pack | Contents |
|---|---|
| `models` | Monsters, with the same names as in the `models` folder of the game |
| `sound` | Sounds, like in `sound`. The folders `weapons` and `weapons_new` belong to **Weapon sounds**, all others to **Monster skins** |
| `mp3` | Music, like in `mp3` |
| `pack.txt` | Optional: `name`, `author`, `link` and `help`, each on its own line and in quotes |
| `variants.txt` | Optional: which models belong to which monster |
| `descriptions.txt` | Optional: a short story about each monster, shown in the Spawn menu |
| `models/*.skin` | Optional display name, texture replacements and poses for the corresponding model |

A pack does not need all of them, and other files in it do no harm. A pack in the old folder `madsimon\custom` still works. The tool keeps short names for long paths in `madsimon\cache`, which you can delete at any time.

### After Hours

Select **Setup → Skins and sounds → Monster skins → After Hours**. In **Spawn → Monsters and entities**, highlight Sawrunner for Wrong Number, Boss: chainsaw for Last Stop, Citalopram for Withdrawal, Flyer for Face Down, Lights Out, Bedridden V2 and Bedridden V1, or Crazy woman for Under the Ice and Mouthful. Citalopram appears where a map uses its model and has a preview-only row. All of them keep the game's behavior, sounds and hitboxes.

Choose **All packs** when two or more monster packs are installed. Turn on **Mix with the original** to include the retail look too. Use Left and Right to browse the eligible versions without choosing the next spawn. For example, with one eligible skin from each of two packs, the original gets 50% and each skin gets 25%. Packs with more versions get more chances.

To make a skin, place a file such as [citalopram.skin](../assets/cryoffear/madsimon/skins/afterhours/models/citalopram.skin) under your pack's `models` folder. Its filename matches the original model. The game uses the pack's matching MDL if present, otherwise it reads the installed model. A `.skin` listed in `variants.txt` under another name, like the four Flyers, uses the model of the monster it is listed for. A `name` line alone gives an existing pack model a label. Without a name the menu uses the usual monster name. Put indexed BMPs alongside the file and follow the [texture and pose rules](custom-entities.md#textures-and-poses).

```
name    "Withdrawal"
texture head_tex.bmp withdrawal_head.bmp
pose    "Bip01 Head" 1.08 0 -8 15 0.31
```

The Spawn menu tells a short story about every look of both packs, below its picture. They are in the `descriptions.txt` of each pack, one line for each model file. A number means one look inside of a model that has several. Keep them below 170 letters, so that they fit:

```
lightsout: He lived under a little girl's bed for years.
slower 2: Worked at the slaughterhouse.
```

Monsters of the game itself keep their usual help text.

[Eyes in the dark](world-camera.md) knows the heads of the game and of both packs. If you paint the eyes in another place on such a head, add a line `eyes` with three numbers for each of one or two eyes. They are seen from the bone of the head, before its pose:

```
eyes    1.47 6.87 4.79 -1.25 6.88 4.79
```

`smn_eyes_places` prints where they end up in the picture.

### Ariel Kruger's Modding Pack

It comes with the [assets](installation.md), in `skins\arielkruger`: the monsters and weapon sounds of the [Modding Pack](https://www.moddb.com/mods/modding-pack) by ArielKruger on ModDB. The pack itself collects work of others: its author gives the credit for the skins and models to their original creators.

The music is too large for this repository (650 MB). To have it as well, download the pack and put its songs into `skins\arielkruger\mp3`. Without them you hear the original music.

### Details

For a file that is missing, the original one is used. With two files `slower_pain1.wav` and `slower_pain1~2.wav`, every custom monster stays with one of the two. Models work the same way: `slower~2.mdl` is a second one for the Slower.

**`variants.txt`** names the original model, then all custom ones for it:

```
slower: slower sloweraxe slowerhammer
```

Behind a `=` can be models of another kind that show the same figure, such as `cutscene/both2=sloweraxe`. An enemy that follows on a cutscene then looks like the one in it.

A model without a line uses the custom one with the same name. 

| Command | |
|---|---|
| `smn_skins` | Lists the packs and which ones are used |
| `smn_skins use <pack>` | Uses a pack for everything. Its name, a part of it or its number, `all` or `original` |
| `smn_skins use <pack> monsters` | Only for its monsters, `music` or `weapons` |
| `smn_skins map` | The monsters of the map with what they wear |
| `smn_skins reload` | Reads the folders again |

### From a mod that replaces files

`tools/skins/make_pack.py` makes a pack out of one or more of these mods. It needs Python with numpy and the untouched files of the game:

```
python -B tools/skins/make_pack.py <cryoffear> <output folder> <mod> [<another mod>]
```

It leaves out what is the same as in the game. It also makes models that the mod does not have: both cutscenes with a Slower, with every custom Slower and Simon's own clothes, and the scare of the Dreamer. `recast.py` moves the Slowers onto the skeleton of the cutscene. Copy [variants.txt](../assets/cryoffear/madsimon/skins/arielkruger/variants.txt) next to the result.

Single sounds of your own do not need a pack, see [custom sounds](custom-sounds.md).
