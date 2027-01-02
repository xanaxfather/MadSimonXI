[← Back to the README](../README.md)

# Launcher and max quality

<img src="images/launcher.jpg" alt="The launcher with the place of the last save, the saved games and the options" width="800">

The launcher starts the game for you. It shows the place where you saved last, as it looks in the game, and lets you choose the picture and the window first. It remembers what you chose.

It comes with the [release](installation.md) and belongs next to `cof.exe`. It needs the Mad Simon XI DLL, and starts Steam if it has to. Use the mouse, or the arrow keys, Tab and Enter.

**If your antivirus complains:** some distrust a program that few people have, and ours stopped an early version. You can build it yourself from [its source](../launcher/src), or do without it. The presets are in the menu of the tool as well.

| | |
|---|---|
| **Continue** | Starts the game and loads the saved game that is chosen on the right. The newest one is chosen at first. |
| **Main menu** | Starts the game as usual, for a new game, custom campaigns or co-op. |
| **Saved games** | Your five newest ones: the slots of the game and the quick save, each with its place and time. They are only read. |
| **Graphics** | **As in the game** changes nothing. **Low** to **Ultra** are the [presets](world-camera.md#graphics-presets). **Maximum** is the best picture the engine can show, see below. |
| **Window** | Borderless, full screen or a window, or as you set it in the game. Maximum is always borderless. |
| **Unlockables** | **All, this session** enables all 34 unlock settings and puts your own back when the game closes. |
| **Reset unlockables** | In the list of the unlockables. Asks first, then locks everything again. |

The launcher hides while you play and closes with the game.

**After a session with all unlockables**, the launcher puts your own unlock file, `scriptsettings.dat`, back as it was. What you newly unlocked in that session is lost, but your saved games stay. If the launcher was interrupted, start it again: it puts the file back first.

**To undo a reset of the unlockables**, close the game. In `cryoffear`, copy the backup `scriptsettings.dat.before-reset-*.bak` over `scriptsettings.dat`.

## Maximum

<img src="images/max-quality.jpg" alt="Attic and corridor: the original game on the left, max quality on the right" width="820">

Left the game as it comes, right max quality. Both with the same brightness.

- **Antialiasing:** draws at twice the width and height with 4 samples per pixel, then scales down. The engine has none of its own.
- **Filtering:** 16x anisotropic, so floors and walls stay sharp in the distance.
- **Textures:** up to 1024 pixels instead of 512.
- **Lighting:** the [picture options](world-camera.md#picture-options) are all on, with ambient occlusion at its strongest (300). Bloom and contrast are at least on Normal. Motion blur and depth of field stay as you set them.
- **Effects of the game:** all of them at their highest setting. Film grain stays as you set it.
- **Window:** borderless, at the size of your main screen.

Your own settings come back when the game closes.

## Too slow?

Choose Ultra or High instead. On an RTX 3050 Laptop at 2560x1440 Maximum reaches about 90 frames per second in the forest, the heaviest place measured, and about 135 in a small indoor one.

To change single values, start `cof.exe` yourself with `-maxquality` and these options:

| Launch option | Default | Range |
|---|---|---|
| `-supersample` | `2` | 1 to 2 |
| `-samples` | `4` | 0 to 16 |
| `-anisotropy` | `16` | 1 to 16 |
