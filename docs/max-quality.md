[← Back to the README](../README.md)

# Max quality

Starts the game with the best picture its engine can show.

<img src="images/max-quality.jpg" alt="Attic and corridor: the original game on the left, max quality on the right" width="820">

Left the game as it comes, right max quality. Both with the same brightness.

## Use it

Copy [`Cry of Fear - Max Quality.bat`](../launcher/Cry%20of%20Fear%20-%20Max%20Quality.bat) next to `cof.exe` and double-click it. It needs the MadSimon X DLL.

## Unlockables

Choose an option before the game starts.

- **Y** enables all 34 unlock settings for this session. Closing the game restores your previous unlocks. If the launcher gets interrupted, run it again to restore them before playing.
- **N** leaves your current unlocks alone. Use this for normal progress.
- **R** asks for confirmation before clearing unlocks. Answering No launches with your current progress. A reset that changes progress saves the old file as `cryoffear/scriptsettings.dat.before-reset-*.bak`. To undo it, close the game and copy that backup over `cryoffear/scriptsettings.dat`.

Keep the launcher open until the game exits. The temporary session restores the entire `scriptsettings.dat` file, so new unlocks from that session do not carry over. Campaign save slots are separate.

## What it does

- **Antialiasing:** draws at twice the width and height with 4 samples per pixel, then scales down. The engine has none of its own.
- **Filtering:** 16x anisotropic, so floors and walls stay sharp in the distance.
- **Textures:** up to 1024 pixels instead of 512.
- **Lighting:** the [picture options](world-camera.md#picture-options) are all on, with ambient occlusion at its strongest (300). Bloom and contrast are at least on Normal. Motion blur and depth of field stay as you set them.
- **Effects of the game:** all of them at their highest setting. Film grain stays as you set it.
- **Window:** borderless, at the size of your main screen.

Your own settings come back when the game closes.

## Too slow?

Lower these at the top of the file, the first one first:

| Setting | Default | Range | Launch option |
|---|---|---|---|
| `SUPERSAMPLE` | `2` | 1 to 2 | `-supersample` |
| `SAMPLES` | `4` | 0 to 16 | `-samples` |
| `ANISOTROPY` | `16` | 1 to 16 | `-anisotropy` |

The launch options only work together with `-maxquality`. On an RTX 3050 Laptop at 2560x1440 the defaults reach about 90 frames per second in the forest, the heaviest place measured, and about 135 in a small indoor one.
