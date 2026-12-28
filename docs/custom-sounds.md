[← Back to the README](../README.md)

# Custom sounds

Replace or mute any sound of the game: monsters, weapons, doors, menus, music. Everything goes into `cryoffear\madsimon\sounds`, and no file of the game is changed.

## The quick way

1. Copy your files into the folder. **Setup → Custom content → Files** opens it.
2. Play until you hear the sound that you want to change.
3. Open **Setup → Custom content → Sounds heard last**. **Enter** plays a sound, **←** and **→** choose **Original**, **Muted** or one of your files.

It is remembered in `sounds.txt`, and works from the next time the sound is played.

## With names

A file that is called like a sound of the game takes its place without any setup:

| File in `madsimon\sounds` | Replaces |
|---|---|
| `slower\slower_pain1.wav` | `sound\slower\slower_pain1.wav` |
| `slower_pain1.mp3` | Every sound of the game with this name, in any folder |
| `slower_pain1~2.wav` | Is a second version: one of them is played at random |
| `mp3\` and the name of a song | Music, like in the folder `mp3` of the game |

WAV, MP3 and everything else that Windows can play works, in any quality. The tool makes a copy in the format of the game in `madsimon\cache`. You can delete that folder at any time.

## sounds.txt

For everything else, one line for each sound:

```
"slower/slower_pain1.wav" = my_scream.mp3
"slower/slower_attack*"   = growl1.wav growl2.wav volume 0.8 speed 0.9
"ui/3d_click"             = Muted
```

- Several files: one of them at random.
- `volume` and `speed` are 1 for the usual. A lower speed is also a deeper sound.
- A `*` at the end means all sounds that begin like this. A line further down wins.
- `Original` takes one out again.

## Good to know

- Your sounds come before those of a [skin pack](skins-and-sounds.md). A sound that only one kind of monster should make belongs into [its own entity](custom-entities.md).
- **Own sounds** on the same page switches all of them off and on.
- What cannot be used is listed under **Problems**, with the reason.

| Command | |
|---|---|
| `smn_sounds` | Lists what is replaced, and what is wrong |
| `smn_sounds heard` | The sounds heard last, with numbers |
| `smn_sounds play`, `mute`, `original` | With the name or the number of a sound |
| `smn_sounds replace <sound> <file>` | Uses your file for it |
| `smn_sounds reload` | Looks at the folder again |
| `smn_own_sounds` | 0 switches them off |
