"""Makes the pictures of the page "Statistics" out of the ones of the game, so that they look the same:
the entry of the main menu in white and in red, the one of the bots, and the plate of the Unlockables with another title.

    python tools/menu/make_statistics.py <cryoffear folder> <folder for the pictures>
"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

WORD = 'Statistics'
game, out = sys.argv[1], sys.argv[2]
menu = os.path.join(game, 'gfx', 'vgui', 'menu')


def letters(text, size, box, middle, face='arial.ttf'):
    """White letters, drawn large and made small for soft edges."""
    font = ImageFont.truetype(face, size * 8)
    left, top, right, bottom = font.getbbox(text, anchor='ls')
    big = Image.new('L', (box[0] * 8, box[1] * 8))
    ImageDraw.Draw(big).text((middle[0] * 8 - (left + right) / 2, middle[1] * 8), text, 255, font, anchor='ls')
    return np.asarray(big.resize(box, Image.BOX), float)


def smear(alpha, size=61):
    """The game's words leave a trail to both sides."""
    kernel = np.bartlett(size)
    return np.array([np.convolve(row, kernel / kernel.sum(), 'same') for row in alpha])


def fit():
    """Size, line and strength of the trail that come closest to the game's own "Unlockables"."""
    want = np.asarray(Image.open(os.path.join(menu, 'unlockables.TGA')).convert('RGBA'), float)[..., 3]
    best = None
    for size in range(18, 28):
        for line in range(22, 32):
            word = letters('Unlockables', size, (280, 38), (140, line))
            for reach in (41, 81, 121):
                trail = smear(word, reach)
                for part in (.4, .6, .8, 1.):
                    off = np.abs(np.maximum(word, trail * part) - want).mean()
                    if best is None or off < best[0]:
                        best = off, size, line, reach, part
    return best


def save(picture, name):
    picture.save(os.path.join(out, name))


off, size, line, reach, part = fit()
print('letters of %d, on line %d, trail %d x %.1f, %.2f off' % (size, line, reach, part, off))
for text, file in ((WORD, 'entry'), ('Co-op with Bots', 'entry_bots')):
    word = letters(text, size, (280, 38), (140, line))
    alpha = np.maximum(word, smear(word, reach) * part)
    for name, like in ((file + '.tga', 'unlockables.TGA'), (file + '_red.tga', 'unlockables_mo.TGA')):
        color = np.asarray(Image.open(os.path.join(menu, like)).convert('RGBA'))[line - 5, 140, :3]
        entry = np.dstack([np.full((38, 280, 3), color, np.uint8), alpha.round().astype(np.uint8)])
        save(Image.fromarray(entry, 'RGBA'), name)

# The title is painted over with the plate next to it, softly at its edges.
plate = np.asarray(Image.open(os.path.join(game, 'gfx', 'vgui', 'unlockables', 'unlockables_menu.tga')).convert('RGB'), float)
x0, x1, y0, y1 = 205, 592, 38, 92
soft = np.asarray(Image.fromarray(plate.astype(np.uint8)).filter(ImageFilter.GaussianBlur(9)), float)
grain = plate - soft
rows = np.linspace(0, 1, y1 - y0)[:, None, None]
above, below = soft[y0 - 12:y0 - 8, x0:x1].mean(0), soft[y1 + 14:y1 + 18, x0:x1].mean(0)
patch = above * (1 - rows) + below * rows + np.concatenate([grain[y1 + 2:y1 + 42, x0:x1], grain[y1 + 2:y1 + 42, x0:x1][::-1]])[:y1 - y0]
mask = Image.new('L', (800, 600))
ImageDraw.Draw(mask).rectangle((x0 + 5, y0 + 5, x1 - 6, y1 - 6), 255)
mask = np.asarray(mask.filter(ImageFilter.GaussianBlur(2.5)), float)[..., None] / 255
full = plate.copy()
full[y0:y1, x0:x1] = patch
plate = plate * (1 - mask) + full * mask

def titled(plate, words, size):
    title = letters(words, size, (800, 600), (400, 86), 'arialbd.ttf')[..., None] / 255
    light = np.roll(np.roll(title, 1, 0), 1, 1) * (1 - title)
    return plate * (1 - title * .88) + np.array([18, 15, 14]) * title * .88 + light * 16


def picture(pixels):
    return Image.fromarray(pixels.clip(0, 255).astype(np.uint8))


save(picture(titled(plate, WORD.upper(), 49)), 'statistics.tga')

# The page of the bots has two or three buttons, so the one of the plate goes: the plate left of it, mirrored.
bots = plate.copy()
bx0, bx1, by0, by1 = 292, 508, 492, 568
bots[by0:by1, bx0:bx1] = np.concatenate([plate[by0:by1, bx0 - 108:bx0][:, ::-1], plate[by0:by1, bx1:bx1 + 108][:, ::-1]], 1)
save(picture(titled(bots, 'CO-OP WITH BOTS', 45)), 'bots.tga')

# Its buttons: the one of the game with other words. The black between its letters is even enough to paint them over.
back = np.asarray(Image.open(os.path.join(out, 'back.tga')).convert('RGB'), float)
inner = back[9:45, 9:183]
red = inner[..., 0] - inner[..., 1:].mean(-1)
ink = np.median(inner[red >= np.percentile(red, 99.7)], 0)
for words, name in (('START', 'start.tga'), ('LOAD GAME', 'load.tga')):
    button = back.copy()
    row = button[9:13, 9:183]
    button[13:43, 9:183] = np.concatenate([row, row[::-1]] * 4)[:30]
    word = letters(words, 23, (192, 54), (96, 35), 'arialbd.ttf')[..., None] / 255
    save(picture(button * (1 - word) + ink * word), name)
