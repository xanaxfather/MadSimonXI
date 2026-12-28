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

This one comes with Mad Simon XI. Simon wears it in the cutscene with the Slower of another story, and it is open from the start. The sleeves that you see behind your weapon have the same purple, charcoal and pale bands as the hoodie, in straight rings around the arm, and its purple cuff. It needs the files `Striped_hoodie.tga` and `Striped_hoodie_sleeve.tga` in `models\costumes\custom`, from the [assets](installation.md).

## Your own outfits

The game itself has room for one custom hoodie, `custom_hoodie.tga` in `models\costumes`, and it still works. Here you can have as many as you like, and change the sleeves, the jeans and the face as well.

Put them into `cryoffear\models\costumes\custom`. **Setup â†’ Custom content â†’ Open their folder** gets you there.

**One picture** is a hoodie. `Purple_Camo.png` becomes **Purple Camo**. Pictures with the same name and `_sleeve`, `_jeans` or `_face` at its end belong to it.

**A folder** is a whole outfit, with any of these pictures in it:

```
custom\My suit\hoodie.png
custom\My suit\sleeve.png
custom\My suit\jeans.png
custom\My suit\face.png
custom\My suit\outfit.txt     (optional)
```

In `outfit.txt` you can write a `name`, an `author` and a `help` text, each on its own line and in quotes.

- Pictures can be PNG, JPG, BMP, TGA and whatever else Windows can read, in any size.
- What an outfit does not have stays as it is. The sleeves behind your weapon are a picture of their own, `Striped_hoodie_sleeve.tga` shows where the parts go.
- New files show up without a restart, at the end of the list in the wardrobe.
- You can also put one on without a wardrobe: **Setup â†’ Custom content â†’ Your outfits**, or `smn_outfit <name>`. `smn_outfit none` puts the normal clothes back on, `smn_outfit` lists them all.
- A picture that cannot be read is grey, and the description says why.

## Pickaxe

The game's Pickaxe comes with other arms than Simon's, so it never showed his outfit. With the [assets](installation.md), it shows Simon's arms and sleeves like every other weapon, and in co-op the police officer's sleeves. In the doctor's maps and in Out of It it keeps the arms it came with.
