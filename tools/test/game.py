"""Drives the test copy of the game, which tools/test/start.ps1 has started.

Commands are written to t.cfg and run with F9 (bind "F9" "exec t.cfg"), the answer is
read from the console log. Nothing here needs the window in front. An open inventory,
note, pause menu or title screen swallows the key: an empty answer means that, not a broken mod.

    from game import *
    ready(); load('c_apartment1'); give('weapon_glock')
    ok('has a glock', 'weapon_glock' in items().slots); done()
"""
import ctypes as C, glob, os, re, struct, subprocess, sys, time, zlib
from ctypes import wintypes as W

GAME = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'test-game')
GAME = os.path.normpath(GAME)
MOD = os.path.join(GAME, 'cryoffear')
LOG = os.path.join(GAME, 'qconsole.log')
user, kernel = C.windll.user32, C.windll.kernel32
kernel.OpenProcess.restype = W.HANDLE


def pids():
    """Only ever the test copy, never the player's own game."""
    out = subprocess.run(['tasklist', '/fi', 'imagename eq cof.exe', '/fo', 'csv', '/nh'], capture_output=True, text=True).stdout
    found = []
    for line in out.splitlines():
        if not line.startswith('"'):
            continue
        pid = int(line.split('","')[1])
        handle, name, size = W.HANDLE(kernel.OpenProcess(0x1000, 0, pid)), C.create_unicode_buffer(400), W.DWORD(400)
        if kernel.QueryFullProcessImageNameW(handle, 0, name, C.byref(size)) and name.value.lower().startswith(GAME.lower() + '\\'):
            found.append(pid)
        kernel.CloseHandle(handle)
    return found


def windows():
    found, own = [], pids()

    @C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def each(handle, _):
        pid, title, name = W.DWORD(), C.create_unicode_buffer(200), C.create_unicode_buffer(99)
        user.GetWindowThreadProcessId(handle, C.byref(pid))
        if pid.value in own and user.IsWindowVisible(handle):
            user.GetWindowTextW(handle, title, 200)
            user.GetClassNameW(handle, name, 99)
            found.append((handle, title.value, name.value))
        return True

    user.EnumWindows(each, 0)
    return found


_window = None


def ready(seconds=30):
    """Waits until the game answers, and says what is in the way if it does not."""
    global _window
    end = time.time() + seconds
    while time.time() < end:
        _window = next((w[0] for w in windows() if w[2] == 'Valve001'), None)
        if _window and 'is_ready' in run('echo is_ready', t=.5):
            return
        time.sleep(.5)
    sys.exit('The game does not answer. Its windows: %s' % windows())


def key(code):
    """0x1B Esc, 0x0D Enter, 0x09 Tab, 0x26 up, 0x28 down, 0x21 and 0x22 page up and down."""
    scan = user.MapVirtualKeyW(code, 0)
    bits = 1 | scan << 16 | (0x1000000 if code in (0x21, 0x22, 0x25, 0x26, 0x27, 0x28, 0x2D) else 0)
    user.PostMessageW(_window, 0x100, code, bits)
    time.sleep(.12)
    user.PostMessageW(_window, 0x101, code, C.c_long(bits | 0xC0000000).value)
    time.sleep(.12)


def run(*commands, t=.6):
    """Runs console commands and returns what they have printed."""
    start = os.path.getsize(LOG) if os.path.exists(LOG) else 0
    with open(os.path.join(MOD, 't.cfg'), 'w') as f:
        f.write('\n'.join(commands) + '\n')
    key(0x78)
    time.sleep(t)
    if not os.path.exists(LOG):
        return ''
    with open(LOG, 'rb') as f:
        f.seek(start)
        return f.read().decode('latin1')


class Items:
    pass


def items():
    """The inventory: pages, slots[name] = (page, place, state), ammo, hand."""
    result = Items()
    result.raw = run(*['wait'] * 14, 'smn_inventory')
    result.pages, result.slots, result.ammo, result.hand = [], {}, {}, None
    for line in result.raw.splitlines():
        if re.match(r'Page \d+ of \d+', line):
            result.pages.append({})
        elif m := re.match(r'  (\d)\. \S*?(\w+)\.txt ?(.*)', line):
            result.pages[-1][int(m[1])] = m[2]
            result.slots[m[2]] = len(result.pages), int(m[1]), m[3]
        elif m := re.match(r'In the hand: (\S+)', line):
            result.hand = m[1]
        elif m := re.match(r'  ([\w ]+): (\d+)', line):
            result.ammo[m[1]] = int(m[2])
    return result


def load(name, command='map', seconds=25):
    """Loads a map, or with command='load' a saved game, and waits for the player."""
    run('%s %s' % (command, name), t=1.5)
    for _ in range(seconds):
        if items().pages:
            time.sleep(1.2)
            run('god')
            return
        time.sleep(.4)
    sys.exit('No player after loading %s' % name)


def give(*names):
    for name in names:
        run('give ' + name, t=.28)


def _pictures():
    # It is one or the other, depending on the state of the game.
    return set(glob.glob(os.path.join(GAME, 'HalfLife*.tga')) + glob.glob(os.path.join(GAME, '*.bmp')))


def shot(path):
    """Saves a picture as PNG. The game makes it itself, the screen can show private windows."""
    before = _pictures()
    run('snapshot', t=.9)
    new = _pictures() - before
    if not new:
        return print('no picture')
    source = new.pop()
    with open(source, 'rb') as f:
        data = f.read()
    os.remove(source)
    if data[:2] == b'BM':
        start, (width, height), size = struct.unpack_from('<I', data, 10)[0], struct.unpack_from('<ii', data, 18), data[28] // 8
        stride = (width * size + 3) // 4 * 4
    else:
        start, (width, height), size = 18 + data[0], struct.unpack_from('<HH', data, 12), data[16] // 8
        stride = width * size
    rows = []
    for y in reversed(range(height)):
        row, rgb = data[start + y * stride:start + y * stride + width * size], bytearray(width * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = row[2::size], row[1::size], row[0::size]
        rows.append(b'\0' + bytes(rgb))
    chunk = lambda kind, body: struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(b''.join(rows))) + chunk(b'IEND', b''))


_failed = []


def ok(name, passed, info=''):
    print('pass' if passed else 'FAIL', name, '' if passed else info, flush=True)
    if not passed:
        _failed.append(name)


def done():
    sys.exit('%d failed' % len(_failed) if _failed else 0)


if __name__ == '__main__':
    ready()
    load('c_apartment1')
    give('weapon_glock', 'weapon_pickaxe', 'weapon_medkit')
    ok('items arrive', {'weapon_glock', 'weapon_pickaxe', 'weapon_medkit'} <= set(items().slots), items().raw)
    run('smn_clear_weapons')
    ok('clear weapons', not {'weapon_glock', 'weapon_pickaxe'} & set(items().slots), items().raw)
    run('smn_undo_clear')
    ok('undo', {'weapon_glock', 'weapon_pickaxe'} <= set(items().slots), items().raw)
    done()
