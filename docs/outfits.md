[← Back to the README](../README.md)

# Outfits

The wardrobes of the game open a new screen instead of the old list. The outfits and how you unlock them are the same.

<img src="images/outfits.jpg" alt="The outfit screen" width="640">

| Key | Action |
|---|---|
| Arrow keys, mouse | Move |
| Mouse wheel, or the bar on the right | Scroll, like in the [menu](menu.md) |
| **Enter**, click | Put it on |
| **Tab** | To the buttons and back |
| **Esc** | Close |

**Default clothes** puts the normal ones back on. **Close** keeps what you are wearing.

## Your own outfits

You can add as many as you like, and change the hoodie, the sleeves, the jeans and the face. Any picture that Windows can read works, such as PNG, JPG, BMP or TGA, in any size.

**Setup → Custom content → Open their folder** opens `cryoffear\models\costumes\custom`. Your pictures go there. They show up at the end of the list in the wardrobe, without a restart.

### The quick way: one picture

A single picture is a hoodie. Its file name becomes its name: `Purple_Camo.png` is **Purple Camo**.

To add more parts, use the same name with an ending:

| File | Part |
|---|---|
| `Purple_Camo.png` | The hoodie |
| `Purple_Camo_sleeve.png` | The sleeves that you see behind your weapon |
| `Purple_Camo_jeans.png` | The jeans |
| `Purple_Camo_face.png` | The face |

### The tidy way: a folder

Make a folder with the name of your outfit, and put any of these pictures into it:

```
custom\My suit\hoodie.png
custom\My suit\sleeve.png
custom\My suit\jeans.png
custom\My suit\face.png
custom\My suit\outfit.txt     (optional)
```

`outfit.txt` holds the texts for the wardrobe. Each goes on its own line, in quotes:

```
name    "My suit"
author  "Your name"
help    "What it says in the wardrobe"
```

### Good to know

- **You don't need every part.** What is missing stays as it is.
- **Painting sleeves?** They are a picture of their own, not a part of the hoodie. `Striped_hoodie_sleeve.tga` shows where everything goes.
- **You don't need a wardrobe.** Choose one under **Setup → Custom content → Your outfits**.
- **A grey picture** means that the file can't be read. The description says why.
- `custom_hoodie.tga` in `models\costumes`, the one custom hoodie that the game itself has room for, still works.

| Command | What it does |
|---|---|
| `smn_outfit` | Lists all outfits |
| `smn_outfit <name>` | Puts one on |
| `smn_outfit none` | Puts the normal clothes back on |

## Striped hoodie

This one comes with Mad Simon XI, and you can wear it from the start. Simon has it on in the cutscene with the Slower of another story. It is purple, charcoal and pale, and the sleeves behind your weapon have the same stripes and a purple cuff.

It needs `Striped_hoodie.tga` and `Striped_hoodie_sleeve.tga` in `models\costumes\custom`, from the [assets](installation.md).

## Pickaxe

In the original game, the Pickaxe never shows Simon's outfit, because it comes with somebody else's arms. With the [assets](installation.md) it has Simon's arms and sleeves, like every other weapon. In co-op it has the sleeves of the police officer.

In the maps of the doctor and in Out of It it keeps its original arms.
