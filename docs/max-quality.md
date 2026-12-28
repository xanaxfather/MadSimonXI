[← Back to the README](../README.md)

# Launcher and max quality

<img src="images/launcher.jpg" alt="The launcher with its rows Graphics, Window and Unlockables" width="640">

Build it along with the DLL and copy `Mad Simon XI Launcher.exe` next to `cof.exe`. It needs the Mad Simon XI DLL and starts Steam if it has to. Use the mouse, or the arrow keys and Enter. It remembers what you chose for the picture and the window.

An antivirus may distrust a program that nobody else has. Ours stopped an early version. If yours does, build it yourself from [its source](../launcher/src), or do without it: the presets are in the menu of the tool as well.

| | |
|---|---|
| **Graphics** | **As in the game** changes nothing. **Low** to **Ultra** are the [presets](world-camera.md#graphics-presets). **Maximum** is the best picture the engine can show, see below. |
| **Window** | Borderless, full screen or a window, or as you set it in the game. Maximum is always borderless. |
| **Unlockables** | **All, this session** enables all 34 unlock settings and puts your own back when the game closes. |
| **Reset unlockables** | Asks first, then locks everything again. The old file is kept as `cryoffear/scriptsettings.dat.before-reset-*.bak`. To undo it, close the game and copy that backup over `cryoffear/scriptsettings.dat`. |

The launcher hides while you play and closes with the game. After a session with all unlockables it restores the entire `scriptsettings.dat` file, so new unlocks from that session do not carry over. Campaign save slots are separate. If it was interrupted, start it again: it restores them before anything else.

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
