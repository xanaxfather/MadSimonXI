"""Makes pictures of weapons from their models, for the menu and for the inventory.

Easiest: double-click "Make weapon icons.bat". It makes a picture for every file in
madsimon\\items that has none yet. A model dropped onto it gets a picture of its own.

    python make_icons.py                         what is new in madsimon\\items
    python make_icons.py weapon_ak74             this item again, also with --mirror and so on
    python make_icons.py C:\\new\\w_ak74.mdl       any model, the name is taken from its file
    python make_icons.py --all                   also every weapon of the game
    python make_icons.py weapon_ak74 --inventory the two TGA pictures for its inventory script, too

There are two looks, and the menu of the mod lets the player choose (Setup, Weapon pictures):
"inventory" is tilted with a soft shadow, like the pictures of the game. "studio" is bright and seen
from the side. Both are made, --style inventory or --style studio makes only one.

If it looks the wrong way: --mirror (left and right), --flip (upside down),
--turn 30 (around its length), --spin 15 (in the picture), --light 1.3 (brighter).

Needs Python 3 with numpy and Pillow: pip install numpy pillow
"""
import argparse, math, pathlib, re, struct, sys

try:
    import numpy as np
    from PIL import Image, ImageFilter
except ImportError:
    sys.exit('Two packages are missing. Run this once:  python -m pip install numpy pillow')

GAME = pathlib.Path(__file__).resolve().parents[2]  # cryoffear
SIZE, SHARP = (300, 220), 4  # Of a picture, and how many times bigger it is drawn
MASKED, ADDITIVE = 0x40, 0x20

# The weapons of the game, where the name is not the one of the model
MODELS = {
    'weapon_browning_wheelchair': 'browning',
    'weapon_pickaxe': 'sledgehammer/w_e3cc3_pickaxe', 'weapon_oldflashlight': 'flashlight/w_oldflashlight',
    **{'weapon_' + n: n for n in ('switchblade branch nightstick sledgehammer axe glock vp70 p345 revolver tmp mp5 shotgun m16 '
        'famas rifle g43 booklaser sledgeshovel ooi_ak47 flashlight lantern camera mobile flare syringe').split()},
}
# What the rules below get wrong. "lean" and "yaw" are only for the inventory look
KNOWN = {
    'w_p345': {'spin': -27}, 'w_vp70': {'spin': -12}, 'w_tmp': {'mirror': True}, 'w_nightstick': {'spin': -14},
    'w_e3cc3_pickaxe': {'spin': 18, 'lean': 45}, 'w_axe': {'lean': 45}, 'w_sledgehammer': {'lean': 45}, 'w_sledgeshovel': {'lean': 45},
    'w_lantern': {'spin': -90, 'lean': -8}, 'w_camera': {'turn': 90, 'lean': 0, 'yaw': 62}, 'w_mobile': {'mirror': True, 'spin': 90, 'lean': -20},
    'w_medkit': {'mirror': True, 'lean': -8}, 'w_booklaser': {'lean': -10},
}


class Model:
    """The triangles of a GoldSrc model as it lies on the ground."""

    def __init__(self, path):
        path = pathlib.Path(path)
        self.d = d = path.read_bytes()
        if d[:4] != b'IDST' or self.i(4) != 10:
            raise ValueError('is not a model of this game')
        self.t = d
        if not self.i(180):  # Its textures are in a second file
            other = path.with_name(path.stem + 'T.mdl')
            if not other.exists():
                raise ValueError('has no textures, %s is missing' % other.name)
            self.t = other.read_bytes()
        self.textures = [self.texture(k) for k in range(self.i(180, self.t))]
        self.read()

    def i(self, at, data=None):
        return struct.unpack_from('<i', self.d if data is None else data, at)[0]

    def texture(self, k):
        flags, w, h, at = struct.unpack_from('<4i', self.t, self.i(184, self.t) + k * 80 + 64)
        pixels = np.frombuffer(self.t, np.uint8, w * h, at).reshape(h, w)
        colors = np.frombuffer(self.t, np.uint8, 768, at + w * h).reshape(256, 3)
        solid = pixels != 255 if flags & MASKED else np.ones((h, w), bool)
        return colors[pixels] / 255.0, solid, flags

    def bones(self):
        out = []
        for k in range(self.i(140)):
            at = self.i(144) + k * 112
            parent = self.i(at + 32)
            x, y, z, a, b, c = struct.unpack_from('<6f', self.d, at + 64)
            sa, ca, sb, cb, sc, cc = math.sin(a), math.cos(a), math.sin(b), math.cos(b), math.sin(c), math.cos(c)
            m = np.array([[cb * cc, sa * sb * cc - ca * sc, ca * sb * cc + sa * sc, x],
                          [cb * sc, sa * sb * sc + ca * cc, ca * sb * sc - sa * cc, y],
                          [-sb, sa * cb, ca * cb, z], [0, 0, 0, 1]])
            out.append(out[parent] @ m if parent >= 0 else m)
        return np.array(out)

    def read(self):
        d, bones = self.d, self.bones()
        skin = np.frombuffer(self.t, '<i2', self.i(192, self.t), self.i(200, self.t))
        self.pos, self.uv, self.normal, self.tex = [], [], [], []
        for part in range(self.i(204)):
            model = self.i(self.i(208) + part * 76 + 72)  # The first version of each part
            meshes, mesh_at, count, owner_at, at = struct.unpack_from('<5i', d, model + 72)
            owner = np.frombuffer(d, np.uint8, count, owner_at)
            v = np.frombuffer(d, '<f4', count * 3, at).reshape(-1, 3)
            v = np.einsum('nij,nj->ni', bones[owner], np.c_[v, np.ones(count)])[:, :3]
            for m in range(meshes):
                _, tri, ref = struct.unpack_from('<3i', d, mesh_at + m * 20)
                tex = int(skin[ref])
                th, tw = self.textures[tex][1].shape
                while n := struct.unpack_from('<h', d, tri)[0]:
                    strip = np.frombuffer(d, '<i2', abs(n) * 4, tri + 2).reshape(-1, 4)
                    tri += 2 + abs(n) * 8
                    for k in range(abs(n) - 2):
                        f = strip[[0, k + 1, k + 2]] if n < 0 else strip[[k, k + 1, k + 2] if k % 2 == 0 else [k + 1, k, k + 2]]
                        self.pos.append(v[f[:, 0]])
                        self.uv.append(f[:, 2:] / (tw, th))
                        self.tex.append(tex)
        self.pos, self.uv = np.array(self.pos), np.array(self.uv)
        cross = np.cross(self.pos[:, 1] - self.pos[:, 0], self.pos[:, 2] - self.pos[:, 0])
        self.area = np.linalg.norm(cross, axis=1) / 2
        flat = -cross / np.maximum(np.linalg.norm(cross, axis=1), 1e-9)[:, None]
        # Smooth where the surface bends a little, sharp at real edges
        near = {}
        for k, face in enumerate(np.round(self.pos, 2)):
            for p in face:
                near.setdefault(tuple(p), []).append(k)
        for k, face in enumerate(np.round(self.pos, 2)):
            row = []
            for p in face:
                others = np.array(near[tuple(p)])
                others = others[flat[others] @ flat[k] > 0.6]
                n = (flat[others] * self.area[others, None]).sum(0) if len(others) else flat[k]
                row.append(n / max(np.linalg.norm(n), 1e-9))
            self.normal.append(row)
        self.normal = np.array(self.normal)


def about(axis, degrees):
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return np.array({'x': [[1, 0, 0], [0, c, -s], [0, s, c]], 'y': [[c, 0, s], [0, 1, 0], [-s, 0, c]], 'z': [[c, -s, 0], [s, c, 0], [0, 0, 1]]}[axis])


def side_view(model):
    """Turns a weapon so that it lies across the picture, seen from its flat side."""
    middle, weight = model.pos.mean(1), model.area / model.area.sum()
    center = weight @ middle
    sizes, axes = np.linalg.eigh(np.cov((middle - center).T, aweights=model.area + 1e-9))
    long, up, out = axes[:, 2], axes[:, 1], axes[:, 0]
    # Models are mostly made along straight axes, only the grip of a pistol pulls the line away.
    straight = np.eye(3)[np.abs(long).argmax()] * np.sign(long[np.abs(long).argmax()])
    if long @ straight > math.cos(math.radians(38)) and sizes[2] < sizes[1] * 6:
        long = straight
        up -= (up @ long) * long
        up /= np.linalg.norm(up)
    p = model.pos.reshape(-1, 3) - center
    # A grip and a magazine reach further down than the sights reach up.
    if -(p @ up).min() < (p @ up).max():
        up = -up
    # A muzzle is thinner than the other end. It is on the left.
    x, y = p @ long, p @ up
    low, high = np.percentile(x, 0.5), np.percentile(x, 99.5)
    end = (high - low) * 0.22
    spread = lambda part: np.ptp(y[part]) if part.any() else 0.0
    if spread(x < low + end) > spread(x > high - end):
        long = -long
    out = np.cross(long, up)
    return np.array([long, up, out])


def render(model, mirror=False, flip=False, turn=0.0, spin=0.0, light=1.0, size=SIZE, edge=0.05, style='studio', lean=-30.0, yaw=None):
    is_art = style == 'inventory'
    yaw, tilt, edge = (yaw or 24.0, 14.0, edge + 0.03) if is_art else (16.0, 10.0, edge)
    view = about('x', tilt) @ about('y', yaw) @ about('x', turn) @ side_view(model)
    if mirror:
        view = about('x', tilt) @ about('y', yaw) @ about('x', turn) @ about('y', 180) @ side_view(model)
    if flip:
        view = about('z', 180) @ view
    view = about('z', spin + (lean if is_art else 0)) @ view
    w, h = size[0] * SHARP, size[1] * SHARP
    p = model.pos @ view.T
    n = model.normal @ view.T
    if is_art:  # Seen from close by: what is nearer is bigger
        far = np.ptp(p.reshape(-1, 3)[:, :2], axis=0).max() * 2.2
        p = p * np.stack([far / (far - p[..., 2])] * 2 + [np.ones(p.shape[:2])], -1)
    low, high = p.reshape(-1, 3).min(0), p.reshape(-1, 3).max(0)
    scale = min(w * (1 - 2 * edge) / max(high[0] - low[0], 1e-6), h * (1 - 2 * edge) / max(high[1] - low[1], 1e-6))
    p = (p - (low + high) / 2) * scale * (1, -1, 1) + (w / 2, h / 2, 0)

    color, depth, alpha = np.zeros((h, w, 3)), np.full((h, w), -1e9), np.zeros((h, w))
    key, fill = np.array([-0.45, 0.72, 0.53]), np.array([0.7, -0.1, 0.7])
    key, fill = key / np.linalg.norm(key), fill / np.linalg.norm(fill)
    half = key + (0, 0, 1)
    half /= np.linalg.norm(half)
    for k in range(len(p)):
        texture, solid, flags = model.textures[model.tex[k]]
        if flags & ADDITIVE:
            continue
        a, b, c = p[k]
        det = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(det) < 1e-6:
            continue
        x0, y0 = np.maximum(np.floor(p[k][:, :2].min(0)).astype(int), 0)
        x1, y1 = np.minimum(np.ceil(p[k][:, :2].max(0)).astype(int) + 1, (w, h))
        if x0 >= x1 or y0 >= y1:
            continue
        px, py = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        u = ((px - a[0]) * (c[1] - a[1]) - (py - a[1]) * (c[0] - a[0])) / det
        v = ((b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0])) / det
        inside = (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1.0001)
        z = a[2] + u * (b[2] - a[2]) + v * (c[2] - a[2])
        inside &= z > depth[y0:y1, x0:x1]
        if not inside.any():
            continue
        u, v = u[inside], v[inside]
        s = np.stack([1 - u - v, u, v], 1)
        uv = s @ model.uv[k]
        th, tw = solid.shape
        fx, fy = uv[:, 0] * tw - 0.5, uv[:, 1] * th - 0.5
        ix, iy = np.floor(fx).astype(int), np.floor(fy).astype(int)
        kept = solid[np.round(fy).astype(int) % th, np.round(fx).astype(int) % tw]
        gx, gy = (fx - ix)[:, None], (fy - iy)[:, None]
        at = lambda dx, dy: texture[np.clip(iy + dy, 0, th - 1), np.clip(ix + dx, 0, tw - 1)]
        texel = (at(0, 0) * (1 - gx) + at(1, 0) * gx) * (1 - gy) + (at(0, 1) * (1 - gx) + at(1, 1) * gx) * gy
        nn = s @ n[k]
        nn /= np.maximum(np.linalg.norm(nn, axis=1), 1e-9)[:, None]
        nn[nn[:, 2] < 0] *= -1  # Some models have triangles that look the other way
        shade = 0.5 + 0.75 * np.maximum(nn @ key, 0) + 0.22 * np.maximum(nn @ fill, 0)
        shine = 0.22 * np.maximum(nn @ half, 0) ** 22 + 0.16 * (1 - np.clip(nn[:, 2], 0, 1)) ** 3
        rows, cols = np.nonzero(inside)
        rows, cols = rows[kept] + y0, cols[kept] + x0
        color[rows, cols] = (texel * shade[:, None] + shine[:, None])[kept]
        depth[rows, cols], alpha[rows, cols] = z[inside][kept], 1

    seen = alpha > 0
    if not seen.any():
        raise ValueError('has nothing to see')
    # Most weapons are nearly black, which nobody could see on a dark menu.
    bright = color[seen] @ (0.3, 0.59, 0.11)
    gain = (np.clip(0.2 / max(bright.mean(), 0.01), 0.75, 1.5) if is_art else np.clip(0.36 / max(bright.mean(), 0.01), 0.8, 2.3)) * light
    color = np.clip(color * gain, 0, None)
    color = np.clip(np.where(color > 0.8, 0.8 + (1 - np.exp(-(color - 0.8) * 4)) * 0.2, color), 0, 1) ** 0.92
    # Colors are weighted by what can be seen, or the edges would get dark.
    f = lambda c: c.reshape(size[1], SHARP, size[0], SHARP, -1).mean((1, 3))
    small, cover = f(color * alpha[..., None]), f(alpha[..., None])
    small = np.where(cover > 0, small / np.maximum(cover, 1e-6), 0)
    out = Image.fromarray((np.concatenate([small, cover], 2) * 255 + 0.5).astype(np.uint8), 'RGBA')
    sharp = out.convert('RGB').filter(ImageFilter.UnsharpMask(0.8, 60, 1))
    sharp.putalpha(out.getchannel('A'))
    return add_shadow(sharp) if is_art else sharp


def add_shadow(picture):
    """A soft one to the lower right, and a little light all around for dark menus."""
    shape, unit = picture.getchannel('A'), picture.size[1] / 220
    below = Image.new('RGBA', picture.size, (255, 255, 255, 0))
    below.putalpha(shape.filter(ImageFilter.GaussianBlur(9 * unit)).point(lambda a: a * 0.24))
    dark = Image.new('L', picture.size)
    dark.paste(shape, (round(4 * unit), round(5 * unit)))
    shadow = Image.new('RGBA', picture.size, (0, 0, 0, 0))
    shadow.putalpha(dark.filter(ImageFilter.GaussianBlur(3.5 * unit)).point(lambda a: a * 0.72))
    return Image.alpha_composite(Image.alpha_composite(below, shadow), picture)


def save_tga(picture, path):
    """32 bits without compression, the only kind that the game reads here."""
    w, h = picture.size
    rgba = np.array(picture.convert('RGBA'))[::-1]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 8) + rgba[..., [2, 1, 0, 3]].tobytes())


def read_item(path):
    keys = {}
    for line in path.read_text('latin1').splitlines():
        words = re.findall(r'"([^"]*)"|(//.*)|(\S+)', line)
        words = [a or c for a, b, c in words if not b]
        if len(words) > 1:
            keys.setdefault(words[0], words[1])
    return keys


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('what', nargs='*', help='names of items, or models')
    parser.add_argument('--all', action='store_true', help='also the weapons of the game')
    parser.add_argument('--again', action='store_true', help='also those that have a picture')
    parser.add_argument('--inventory', action='store_true', help='also the TGA pictures of the inventory')
    parser.add_argument('--style', choices=('both', 'inventory', 'studio'), default='both')
    parser.add_argument('--mirror', action='store_true')
    parser.add_argument('--flip', action='store_true')
    parser.add_argument('--turn', type=float, default=0)
    parser.add_argument('--spin', type=float, default=0)
    parser.add_argument('--light', type=float, default=1)
    parser.add_argument('--name', help='for a model: the name of its item')
    parser.add_argument('--game', type=pathlib.Path, default=GAME, help='the folder cryoffear')
    parser.add_argument('--out', type=pathlib.Path, help='instead of madsimon/icons')
    args = parser.parse_args()
    styles = ('inventory', 'studio') if args.style == 'both' else (args.style,)
    folder_of = lambda style: out if style == 'inventory' else out / 'studio'
    game, out = args.game, args.out or args.game / 'madsimon' / 'icons'
    if not (game / 'models').is_dir():
        sys.exit('%s is not the folder cryoffear of the game. Give it with --game.' % game)

    own = {}
    for file in sorted((game / 'madsimon' / 'items').glob('*.txt')):
        if model := read_item(file).get('world_model'):
            own[file.stem] = game / model
    stock = {}
    for name, model in MODELS.items():
        model = model if '/' in model else '%s/w_%s' % (model, model)
        stock[name] = game / 'models' / 'weapons' / (model + '.mdl')

    work = {}
    for what in args.what:
        path = pathlib.Path(what)
        if path.suffix.lower() == '.mdl':
            path = path if path.exists() else game / what
            known = next((n for n, m in own.items() if m.exists() and path.exists() and m.samefile(path)), None)
            work[args.name or known or 'weapon_' + re.sub('^w_', '', path.stem)] = path
        elif what in own or what in stock:
            work[what] = own.get(what) or stock[what]
        else:
            sys.exit('There is no item "%s" in madsimon/items.' % what)
    if not args.what:
        work = {**(stock if args.all else {}), **own}
        if not args.again:
            work = {n: m for n, m in work.items() if not all((folder_of(s) / (n + '.png')).exists() for s in styles)}
    if not work:
        print('Every item has its picture already. --again makes them anew.')

    failed = 0
    for style in styles:
        folder_of(style).mkdir(parents=True, exist_ok=True)
    for name, path in work.items():
        look = dict(KNOWN.get(name) or KNOWN.get(pathlib.Path(path).stem) or {})
        for option in ('mirror', 'flip'):
            look[option] = look.get(option, False) != getattr(args, option)
        look['turn'] = look.get('turn', 0) + args.turn
        look['spin'] = look.get('spin', 0) + args.spin
        look['light'] = look.get('light', 1) * args.light
        try:
            model = Model(path)
            for style in styles:
                render(model, style=style, **look).save(folder_of(style) / (name + '.png'), optimize=True)
            print('  %s.png' % name)
            if args.inventory:
                folder = game / 'gfx' / 'vgui' / 'weapons' / re.sub('^weapon_', '', name)
                short = folder.name
                for kind, size, style in (('slot', (99, 99), 'inventory'), ('check', (303, 99), 'studio')):
                    file = folder / ('640_%s_%s.tga' % (short, kind))
                    save_tga(render(model, size=size, style=style, **{**look, 'light': look['light'] * (0.6 if style == 'studio' else 1)}), file)
                    print('  ' + file.relative_to(game).as_posix())
        except (OSError, ValueError, struct.error, IndexError) as error:
            failed += 1
            print('  %s: %s %s' % (name, path, error if isinstance(error, ValueError) else 'cannot be read (%s)' % error))
    if work:
        print('%d of %d done, in %s' % (len(work) - failed, len(work), out))
    return failed


if __name__ == '__main__':
    sys.exit(main())
