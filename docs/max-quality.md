[← Back to the README](../README.md)

# Max quality

Starts the game with the best picture its engine can show.

<img src="images/max-quality.jpg" alt="Normal picture on the left, max quality on the right" width="820">

## Use it

Copy [`Cry of Fear - Max Quality.bat`](../launcher/Cry%20of%20Fear%20-%20Max%20Quality.bat) next to `cof.exe` and double-click it. It needs the MadSimon X DLL.

## What it does

- **Antialiasing:** draws at twice the width and height with 4 samples per pixel, then scales down. The engine has none of its own.
- **Filtering:** 16x anisotropic, so floors and walls stay sharp in the distance.
- **Textures:** up to 1024 pixels instead of 512.
- **Effects:** all of them at their highest setting. Film grain stays as you set it.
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
