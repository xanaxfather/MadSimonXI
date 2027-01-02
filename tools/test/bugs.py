"""Looks whether bugs that were fixed once have come back. About a minute and a half for each part.

Start the game first (see start.ps1), then
    python -B tools/test/bugs.py            for one player
    python -B tools/test/bugs.py coop       after start.ps1 -more '+maxplayers 4 +map c_cof_forestday'
Every check says what was broken. Add one for each bug that is fixed and can be seen in numbers.
"""
import subprocess
from game import *
from game import _pictures

SESSION, DETAILS = (os.path.join(MOD, 'madsimon_%s.txt' % n) for n in ('session', 'details'))


def size(path):
    return os.path.getsize(path) if os.path.exists(path) else 0


def since(at, path=SESSION):
    time.sleep(.3)  # It is written in the background
    if not os.path.exists(path):
        return ''
    with open(path, 'rb') as f:
        f.seek(at)
        return f.read().decode('latin1').replace('\r\n', '\n')


def lines(text, *kinds):
    return [l for l in text.split('\n') if re.match(r'\d\d:\d\d:\d\d  (%s) ' % '|'.join(kinds), l)]


def mark(words='a check'):
    """Marks this moment, and returns what the black box knows about everything nearby."""
    before = set(glob.glob(MOD + '/blackbox/*.txt'))
    pictures = _pictures()
    run('smn_mark ' + words, t=3.6)
    for path in _pictures() - pictures:
        os.remove(path)
    new = set(glob.glob(MOD + '/blackbox/*.txt')) - before
    if not new:
        return ''
    with open(new.pop(), encoding='latin1') as f:
        return f.read()


def things(box):
    """[(class, text)] of everything nearby."""
    return [(m[1], m[0]) for m in re.finditer(r'^  #\d+ (\w+).*\n(?:      .*\n)+', box, re.M)]


def health(box):
    m = re.search(r'^Simon: health (\d+)', box, re.M)
    return int(m[1]) if m else -1


def common(begin):
    text = since(begin)
    with open(LOG, encoding='latin1') as f:
        console = f.read()
    with open(SESSION, encoding='latin1') as f:
        head = f.read().split('\nSESSION ')[-1]
    ok('every fix is installed', 'Fixes off: none' in head, re.findall('Fixes off.*', head))
    ok('all shaders work', not re.search(r'Mad Simon XI.*shader', console), re.findall(r'.*shader.*', console)[:3])
    ok('no death while a map loads', not [l for l in lines(text, 'DEATH') if ' at ' not in l or 'Simon died. ' in l and ' 0 health' in l], lines(text, 'DEATH'))
    ok('nobody who speaks counts as a mistake of the game', not re.search(r"GAME .*(has joined|can't get up|PARSING)", text), lines(text, 'GAME'))
    ok('nothing looks broken', not lines(text, 'WARN', 'CRASH'), lines(text, 'WARN', 'CRASH'))
    out = subprocess.run([sys.executable, '-B', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'patches.py')], capture_output=True, text=True).stdout
    ok('no code jumps into a patch', out.count(' 0 unsafe') == len(out.strip().splitlines()) > 4, out)


def alone():
    begin = size(SESSION)
    load('c_buscity')

    # Things that were given did not arrive, or were lost when one was thrown away
    give('weapon_glock', 'weapon_axe', 'weapon_medkit')
    had = set(items().slots)
    ok('items arrive', {'weapon_glock', 'weapon_axe'} <= had, had)
    run('smn_clear_weapons')
    ok('clear weapons', not {'weapon_glock', 'weapon_axe'} & set(items().slots), items().raw)
    run('smn_undo_clear')
    ok('undo brings them back', had <= set(items().slots), items().raw)

    # Bodies of the dead vanished, and monsters were not in the picture
    run('ent_create monster_slower', t=1)
    monsters = [t for n, t in things(mark()) if n == 'monster_slower']
    ok('a monster is in the picture', monsters and 'NOT SENT' not in monsters[0] and 'NO MODEL' not in monsters[0], monsters)
    run('ent_killall', t=3)
    bodies = [t for n, t in things(mark()) if n == 'monster_slower' and 'dead' in t]
    ok('its body stays', bodies and 'NOT SENT' not in bodies[0] and 'hidden' not in bodies[0], bodies)

    # Every effect off and on again
    at = size(SESSION)
    names = ['smn_ambient_occlusion', 'smn_shiny_materials', 'smn_wet_surfaces', 'smn_black_box']
    values = {n: m[1] for n in names if (m := re.search(r'"%s" is "([^"]*)"' % n, run(n, t=.25)))}
    run(*[n + ' 0' for n in values], t=1)
    run(*['%s %s' % v for v in values.items()], t=1)
    ok('effects go off and on', all('"%s" is "%s"' % v in run(v[0], t=.25) for v in values.items()), values)
    ok('and nothing complains', not lines(since(at), 'WARN', 'GAME'), since(at))

    # Other maps, where models were missing
    for name in ('c_forest1', 'c_asylum1'):
        if os.path.exists(os.path.join(MOD, 'maps', name + '.bsp')):
            load(name)
            box = mark(name)
            ok(name + ': every model is there', box and 'NO MODEL' not in box, [l for l in box.split('\n') if 'NO MODEL' in l][:3])
            ok(name + ': Simon is well', health(box) > 0, health(box))
    common(begin)


def coop():
    begin, details = size(SESSION), size(DETAILS)
    bots = lambda: [l for l in run('smn_bot list', t=.5).splitlines() if re.match(r'\d+ \w+.*: ', l)]
    while len(bots()) < 3:
        run('smn_bot add', t=1.5)
        if time.time() - _start > 40:
            break
    time.sleep(6)
    now = bots()
    ok('three bots', len(now) == 3, now)
    ok('all of them stand', all(', up,' in l for l in now), now)
    ok('they have weapons', all('no weapon' not in l for l in now), now)
    ok('they stay close', all(float(re.search(r'([-\d.]+) away', l)[1]) < 600 for l in now), now)
    box = mark('bots')
    players = [t for n, t in things(box) if n == 'player']
    ok('they are in the picture', len(players) >= 2 and not any('NO MODEL' in t for t in players), players)
    ok('the report names them', box.count(', a player\n') == 3, box[:1500])

    # They stood around a monster, or stood still forever
    run('ent_create monster_slower', 'wait', 'ent_create monster_slower', t=1)
    time.sleep(7)
    text = since(details, DETAILS)
    ok('they fight', re.search(r'BOT .* fights monster_slower', text), lines(text, 'BOT')[-8:])
    ok('and win', not [t for n, t in things(mark('after the fight')) if n == 'monster_slower' and 'dead' not in t], lines(since(details, DETAILS), 'BOT')[-8:])
    ok('no bot is stuck', all(float(m) < 8 for m in re.findall(r'stuck for ([\d.]+)', box)), box[:1500])
    common(begin)


_start = time.time()
if __name__ == '__main__':
    ready()
    coop() if 'coop' in sys.argv else alone()
    print('%.0f seconds' % (time.time() - _start))
    done()
