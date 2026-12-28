"""Makes the small pictures of the mod, and the ones to upload to Discord.

python tools/presence/make_pictures.py              the ones of the mod (tabs of the menu, cover, badges)
python tools/presence/make_pictures.py <folder>     the ones for Discord: every map, the cover and the badges

Discord shows only pictures that were uploaded to its application: open
https://discord.com/developers/applications, choose the application, "Rich Presence", "Art Assets",
and drag the files in. Keep their names, the mod looks for them. 300 are allowed.
"""
import cmath
import math
import re
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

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


# The controller of Discord itself, as in its app. In a field of 24 by 24.
GAMEPAD = ('M20.97 4.06c0 .18.08.35.24.43.55.28.9.82 1.04 1.42.3 1.24.75 3.7.75 7.09v4.91a3.09 3.09 0 0 1-5.85 1.38l-1.76-3.51a1.09 1.09 0 0 0-1.23-.55'
           'c-.57.13-1.36.27-2.16.27s-1.6-.14-2.16-.27c-.49-.11-1 .1-1.23.55l-1.76 3.51A3.09 3.09 0 0 1 1 17.91V13c0-3.38.46-5.85.75-7.1.15-.6.49-1.13 1.04-1.4'
           'a.47.47 0 0 0 .24-.44c0-.7.48-1.32 1.2-1.47l2.93-.62c.5-.1 1 .06 1.36.4.35.34.78.71 1.28.68a42.4 42.4 0 0 1 4.4 0c.5.03.93-.34 1.28-.69.35-.33.86-.5 1.36-.39'
           'l2.94.62c.7.15 1.19.78 1.19 1.47Z'
           'M20 7.5a1.5 1.5 0 1 1-3 0 1.5 1.5 0 0 1 3 0Z M15.5 12a1.5 1.5 0 1 0 0-3 1.5 1.5 0 0 0 0 3Z'
           'M5 7a1 1 0 0 1 2 0v1h1a1 1 0 1 1 0 2H7v1a1 1 0 1 1-2 0v-1H4a1 1 0 1 1 0-2h1V7Z')


def outlines(path):
    """The lines of an SVG path as points: only what the one above needs."""
    parts, shapes, p, start, last, command = re.findall(r'[a-zA-Z]|-?(?:\d+\.?\d*|\.\d+)', path), [], 0j, 0j, 0j, ''
    parts.reverse()
    number = lambda: float(parts.pop())
    point = lambda: complex(number(), number()) + (p if command.islower() else 0)
    while parts:
        if parts[-1].isalpha():
            command = parts.pop()
        kind = command.lower()
        if kind == 'z':
            p = start
            continue
        if kind == 'm':
            p = start = point()
            shapes.append([p])
            command = 'l' if command == 'm' else 'L'
        elif kind == 'l':
            p = point()
        elif kind == 'h':
            p = complex(number() + (p.real if command == 'h' else 0), p.imag)
        elif kind == 'v':
            p = complex(p.real, number() + (p.imag if command == 'v' else 0))
        elif kind in 'cs':
            a = point() if kind == 'c' else 2 * p - last
            b, end = point(), point()
            shapes[-1] += [(1 - t) ** 3 * p + 3 * (1 - t) ** 2 * t * a + 3 * (1 - t) * t * t * b + t ** 3 * end for t in (i / 24 for i in range(1, 24))]
            p, last = end, b
        elif kind == 'a':
            # Circles only. The flags can stand together with the number after them.
            r, _, _, large, sweep = number(), number(), number(), number(), number()
            end = point()
            half = (end - p) / 2
            r = max(r, abs(half))
            side = 1 if (large != 0) != (sweep != 0) else -1
            middle = p + half + side * half / abs(half) * 1j * math.sqrt(max(0, r * r - abs(half) ** 2))
            a, b = cmath.phase(p - middle), cmath.phase(end - middle)
            if sweep and b < a: b += 2 * math.pi
            if not sweep and b > a: b -= 2 * math.pi
            shapes[-1] += [middle + cmath.rect(r, a + (b - a) * i / 32) for i in range(1, 32)]
            p = end
        shapes[-1].append(p)
    return shapes


def gamepad(size):
    k = 2048 / 24
    mask = Image.new('1', (2048, 2048))
    for shape in outlines(GAMEPAD):
        one = Image.new('1', mask.size)
        ImageDraw.Draw(one).polygon([(q.real * k, q.imag * k) for q in shape], fill=1)
        mask = ImageChops.logical_xor(mask, one)
    picture = Image.new('RGBA', (size, size), 'white')
    picture.putalpha(mask.convert('L').resize((size, size), Image.BOX))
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
        gamepad(96).save(ROOT / 'discord/gamepad.png', optimize=True)
        for size in (13, 16, 20, 26, 39):  # 720, 900, 1080, 1440 and 2160 lines
            gamepad(size).save(ROOT / ('discord/gamepad_%d.png' % size), optimize=True)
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
