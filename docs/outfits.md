[← Back to the README](../README.md)

# Outfits

The wardrobes of the game open a new screen. It replaces the old list, the outfits and how you unlock them are the same.

<img src="images/outfits.jpg" alt="The outfit screen" width="640">

| Key | Action |
|---|---|
| Arrow keys, mouse | Move |
| Mouse wheel, or the bar on the right | Scroll, like in the [menu](menu.md) |
| **Enter**, click | Put it on |
| **Tab** | To the buttons and back |
| **Esc** | Close |

**Default clothes** puts the normal ones back on. **Close** keeps what you are wearing.

## Striped hoodie

This one comes with MadSimon X. Simon wears it in the cutscene with the Slower of another story, and it is open from the start. The sleeves that you see behind your weapon have the same purple, charcoal and pale bands as the hoodie, in straight rings around the arm, and its purple cuff. It needs the files `Striped_hoodie.tga` and `Striped_hoodie_sleeve.tga` in `models\costumes\custom`, from the [assets](installation.md).

## Your own hoodies

Put a picture into `cryoffear\models\costumes\custom`. Create the folder if it is missing. The picture shows up at the end of the list with the name of its file, `Purple_Camo.tga` becomes **Purple Camo**.

It has to be:

- an uncompressed **TGA** with **24 bits**
- **512 x 512** pixels or smaller

A picture that does not fit is grey, and the description says why.

The sleeves behind your weapon stay grey, unless you add a second picture with `_sleeve` at the end of its name, like `Purple_Camo_sleeve.tga`. `Striped_hoodie_sleeve.tga` shows where the parts go. The face and the jeans cannot be changed this way.

The game's own `custom_hoodie.tga` in `models\costumes` still works.

## Pickaxe

The game's Pickaxe comes with other arms than Simon's, so it never showed his outfit. With the [assets](installation.md), it shows Simon's arms and sleeves like every other weapon, and in co-op the police officer's sleeves. In the doctor's maps and in Out of It it keeps the arms it came with.
