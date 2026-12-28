"""Makes the small pictures of the mod, and the ones to upload to Discord.

python tools/presence/make_pictures.py              the ones of the mod (tabs of the menu, cover, badges)
python tools/presence/make_pictures.py <folder>     the ones for Discord: every map, the cover and the badges

Discord shows only pictures that were uploaded to its application: open
https://discord.com/developers/applications, choose the application, "Rich Presence", "Art Assets",
and drag the files in. Keep their names, the mod looks for them. 300 are allowed.
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2] / 'assets/cryoffear/madsimon'
BIG = 512


def canvas(color=(0, 0, 0, 0)):
    picture = Image.new('RGBA', (BIG, BIG), color)
    draw = ImageDraw.Draw(picture)
    at = lambda *points: [tuple(v * BIG / 24 for v in p) for p in points]
    line = lambda points, width=2.0, color='white': draw.line(at(*points), fill=color, width=round(width * BIG / 24), joint='curve')
    return picture, draw, at, line


def dot(draw, x, y, r, color='white', width=0):
    k = BIG / 24
    draw.ellipse([(x - r) * k, (y - r) * k, (x + r) * k, (y + r) * k], **({'outline': color, 'width': round(width * k)} if width else {'fill': color}))


# The tabs of the Glass menu, white on nothing. In a field of 24 by 24.

def tab(name):
    picture, draw, at, line = canvas()
    if name == 'favorites':
        draw.polygon(at(*[(12 + r * math.sin(i * math.pi / 5), 12.8 - r * math.cos(i * math.pi / 5)) for i in range(10) for r in [11 if i % 2 == 0 else 4.7]]), fill='white')
    elif name == 'player':
        dot(draw, 12, 7, 4.8)
        draw.pieslice([v * BIG / 24 for v in (2.5, 13.5, 21.5, 32)], 180, 360, fill='white')
    elif name == 'weapons':
        draw.polygon(at((1, 6), (22, 6), (22, 11), (13, 11), (12, 14), (9.5, 14), (7.5, 21), (2.5, 21), (4, 11), (1, 11)), fill='white')
    elif name == 'spawn':
        line([(12, 2.5), (12, 21.5)], 4)
        line([(2.5, 12), (21.5, 12)], 4)
    elif name == 'entity':
        draw.polygon(at((12, 1.5), (21.5, 6.5), (12, 11.5), (2.5, 6.5)), fill='white')
        draw.polygon(at((2.5, 8.8), (11, 13.2), (11, 22.5), (2.5, 17.8)), fill='white')
        draw.polygon(at((21.5, 8.8), (13, 13.2), (13, 22.5), (21.5, 17.8)), fill='white')
    elif name == 'world':
        dot(draw, 12, 12, 10.5, width=2.2)
        line([(2, 12), (22, 12)])
        draw.ellipse([v * BIG / 24 for v in (7, 1.6, 17, 22.4)], outline='white', width=round(2 * BIG / 24))
    elif name == 'camera':
        draw.rounded_rectangle([v * BIG / 24 for v in (1, 6, 23, 21)], round(3 * BIG / 24), fill='white')
        draw.polygon(at((7, 7), (9, 2.8), (15, 2.8), (17, 7)), fill='white')
        dot(draw, 12, 13.3, 5, (0, 0, 0, 0))
        dot(draw, 12, 13.3, 2.8)
    elif name == 'chaos':
        draw.polygon(at((14, 0.8), (3.5, 13.5), (10.8, 13.5), (9.5, 23.2), (20.5, 9.8), (13, 9.8)), fill='white')
    elif name == 'setup':
        for i in range(8):
            a = i * math.pi / 4
            line([(12 + 6 * math.cos(a), 12 + 6 * math.sin(a)), (12 + 10.8 * math.cos(a), 12 + 10.8 * math.sin(a))], 4)
        dot(draw, 12, 12, 7.8)
        dot(draw, 12, 12, 3.4, (0, 0, 0, 0))
    return picture


def gamepad():
    """The one that Discord puts before the time of a game."""
    picture, draw, at, line = canvas()
    k = BIG / 24
    draw.rounded_rectangle([3 * k, 4 * k, 21 * k, 15 * k], 4.5 * k, fill='white')
    for side in (1, -1):  # The grips
        x = lambda v: v if side == 1 else 24 - v
        draw.polygon(at((x(3.2), 7), (x(0.9), 16.5), (x(3.6), 19.6), (x(6.2), 18.2), (x(8.6), 14.6), (x(8.6), 7)), fill='white')
        dot(draw, x(3.6), 16.9, 2.75)
    none = (0, 0, 0, 0)
    line([(8, 6.8), (8, 12.4)], 1.9, none)
    line([(5.2, 9.6), (10.8, 9.6)], 1.9, none)
    dot(draw, 17.6, 7.9, 1.25, none)
    dot(draw, 14.8, 11.2, 1.25, none)
    return picture


def badge(name):
    colors = {'health_good': '#3f9e5c', 'health_hurt': '#c98a2b', 'health_bad': '#b3262b', 'mode_story': '#3d4048', 'mode_chaos': '#c4561e',
              'mode_plus': '#6a4bb0', 'mode_coop': '#2f6db3', 'mode_ghost': '#2a8a86'}
    picture, draw, at, line = canvas(colors[name])
    if name.startswith('health'):
        points = [(1, 12), (7, 12), (9, 8.5), (12, 18), (15, 5), (17, 12), (23, 12)] if name != 'health_bad' else [(1, 12), (9, 12), (10.5, 15), (13, 7), (14.5, 12), (23, 12)]
        line(points, 1.9)
    elif name == 'mode_story':
        draw.polygon(at((5, 5.5), (11.3, 7), (11.3, 19), (5, 17.5)), fill='white')
        draw.polygon(at((19, 5.5), (12.7, 7), (12.7, 19), (19, 17.5)), fill='white')
    elif name == 'mode_chaos':
        draw.polygon(at((13.5, 3.5), (6, 13.2), (11, 13.2), (10, 20.5), (18, 10.4), (12.8, 10.4)), fill='white')
    elif name == 'mode_plus':
        line([(12, 5), (12, 19)], 3.2)
        line([(5, 12), (19, 12)], 3.2)
    elif name == 'mode_coop':
        for x in (8.4, 15.6):
            dot(draw, x, 8.6, 2.7)
            draw.pieslice([v * BIG / 24 for v in (x - 4, 12.5, x + 4, 23)], 180, 360, fill='white')
    elif name == 'mode_ghost':
        draw.pieslice([v * BIG / 24 for v in (6, 4, 18, 16)], 180, 360, fill='white')
        draw.polygon(at((6, 10), (18, 10), (18, 20), (15, 17.6), (12, 20), (9, 17.6), (6, 20)), fill='white')
        for x in (9.8, 14.2):
            dot(draw, x, 10.5, 1.2, colors[name])
    return picture


BADGES = ('health_good', 'health_hurt', 'health_bad', 'mode_story', 'mode_chaos', 'mode_plus', 'mode_coop', 'mode_ghost')
TABS = ('favorites', 'player', 'weapons', 'spawn', 'entity', 'world', 'camera', 'chaos', 'setup')


def square(path):
    picture = Image.open(path).convert('RGB')
    side = min(picture.size)
    left, top = (picture.width - side) // 2, (picture.height - side) // 2
    return picture.crop((left, top, left + side, top + side)).resize((BIG, BIG), Image.LANCZOS)


def cover():
    return Image.open(Path(__file__).with_name('cover.jpg')).convert('RGB')


def main():
    if len(sys.argv) < 2:
        for folder in ('menu/icons', 'discord'):
            (ROOT / folder).mkdir(parents=True, exist_ok=True)
        for name in TABS:
            tab(name).resize((64, 64), Image.LANCZOS).save(ROOT / 'menu/icons' / (name + '.png'), optimize=True)
        for name in BADGES:
            badge(name).convert('RGB').resize((64, 64), Image.LANCZOS).save(ROOT / 'discord' / (name + '.png'), optimize=True)
        gamepad().resize((64, 64), Image.LANCZOS).save(ROOT / 'discord/gamepad.png', optimize=True)
        cover().resize((256, 256), Image.LANCZOS).save(ROOT / 'discord/cover.png', optimize=True)
        print('Done, in %s' % ROOT)
        return
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    cover().save(out / 'cover.png')
    for name in BADGES:
        badge(name).convert('RGB').save(out / (name + '.png'))
    maps = {path.stem.lower(): path for path in (ROOT / 'maps').glob('*.jpg')}
    for name, path in maps.items():
        square(path).save(out / (name + '.jpg'), quality=88)
    print('%d pictures in %s' % (len(maps) + len(BADGES) + 1, out))


if __name__ == '__main__':
    main()
