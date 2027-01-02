[← Back to the README](../README.md)

# Custom sounds

Replace or mute any sound of the game: monsters, weapons, doors, menus, music. Your files go into `cryoffear\madsimon\sounds`, and no file of the game is changed.

WAV, MP3 and everything else that Windows can play works, in any quality.

There are three ways to do it. Start with the first one.

| Way | Good for |
|---|---|
| [In the menu](#in-the-menu) | A sound that you have just heard |
| [With file names](#with-file-names) | Many sounds at once, when you know their names |
| [With sounds.txt](#with-soundstxt) | Volume, speed, and whole groups of sounds |

## In the menu

1. Choose **Setup → Custom content → Files**. It opens the folder. Copy your sounds into it.
2. Play until you hear the sound that you want to change.
3. Open **Setup → Custom content → Sounds heard last** and find it in the list. **Enter** plays a sound.
4. Press **←** or **→** to choose **Original**, **Muted** or one of your files.

You hear the change the next time the sound is played. Your choice is kept in `sounds.txt`.

## With file names

Give your file the same name as a sound of the game, and it takes its place. There is nothing to set up.

| Your file in `madsimon\sounds` | What it replaces |
|---|---|
| `slower\slower_pain1.wav` | Only `sound\slower\slower_pain1.wav` |
| `slower_pain1.mp3` | Every sound with this name, in any folder |
| `mp3\` and the name of a song | That song from the `mp3` folder of the game |

**More than one version:** add `~2`, `~3` and so on to the name. With `slower_pain1.wav` and `slower_pain1~2.wav`, one of the two is played at random.

## With sounds.txt

Open `sounds.txt` in the same folder. Each line has a sound of the game on the left, and what to play instead on the right:

```
"slower/slower_pain1.wav" = my_scream.mp3
"slower/slower_attack*"   = growl1.wav growl2.wav volume 0.8 speed 0.9
"ui/3d_click"             = Muted
```

In words:

1. When the Slower is hurt, play `my_scream.mp3`.
2. When it attacks, play one of two growls, a little quieter and slower. The `*` covers every sound that begins with `slower/slower_attack`.
3. Don't play the click of the menu at all.

| You can write | What it does |
|---|---|
| Several files | One of them is played at random |
| `volume 0.8` | 1 is normal, less is quieter |
| `speed 0.9` | 1 is normal, less is slower and deeper |
| `Muted` | No sound |
| `Original` | The sound of the game again |

If two lines fit the same sound, the lower one counts.

## Good to know

- **To switch all of them off or on**, use **Own sounds** on the same page.
- **If a file doesn't work**, look under **Problems**. It says why.
- **Your sounds win** over those of a [skin pack](skins-and-sounds.md).
- **To change a sound for one monster only**, make [an entity of your own](custom-entities.md#sounds).
- The tool keeps converted copies in `madsimon\cache`. You can delete that folder at any time.

## Commands

| Command | What it does |
|---|---|
| `smn_sounds` | Lists what is replaced, and what is wrong |
| `smn_sounds heard` | The sounds heard last, with numbers |
| `smn_sounds play`, `mute`, `original` | Plays, mutes or restores a sound. Add its name or number |
| `smn_sounds replace <sound> <file>` | Uses your file for a sound |
| `smn_sounds reload` | Looks at the folder again |
| `smn_own_sounds` | `0` switches your sounds off, `1` on |
