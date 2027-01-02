"""Reads madsimon_session.txt, the log of what happened while playing.

    python tools/log.py                    what went wrong in the last session, and around each mark
    python tools/log.py --all              every line of it
    python tools/log.py --kind WARN,GAME   only these kinds
    python tools/log.py --around 18:03     the minute before and after, --span for more seconds
    python tools/log.py --back 1           the session before the last one
    python tools/log.py --html             a page with filters and the pictures of the marks
    python tools/log.py --test             the log of the test copy, --file for any other
"""
import argparse, base64, collections, datetime, glob, html, io, os, re, sys, webbrowser

STEAM = r'C:\Program Files (x86)\Steam\steamapps\common\Cry of Fear\cryoffear'
TEST = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'test-game', 'cryoffear')

PROBLEMS = ['CRASH', 'MARK', 'DEATH', 'WARN', 'HITCH', 'GAME']
COLORS = dict(CRASH='#ff5d5d', SAVE='#59c2ff', BOT='#7fd962', TRIGGER='#8a919c', MARK='#ff5d5d', DEATH='#ff5d5d', WARN='#ffb454', HITCH='#ffb454', GAME='#d2a6ff', EVENT='#7fd962', MAP='#59c2ff',
              SCENE='#59c2ff', END='#59c2ff', HURT='#f29668', HAND='#8a919c', SCREEN='#8a919c', OPTION='#8a919c', MINUTE='#8a919c', PICTURE='#ff5d5d')
ANSI = dict(CRASH='91', SAVE='96', BOT='92', MARK='91', DEATH='91', WARN='93', HITCH='93', GAME='95', EVENT='92', MAP='96', SCENE='96', END='96', HURT='33')

Line = collections.namedtuple('Line', 'at kind text')  # Seconds since midnight; more after a day has ended


def sessions(path):
    """[(date, head, lines)], the oldest first."""
    result = []
    for name in (path[:-4] + '_old.txt', path):
        if not os.path.exists(name):
            continue
        with open(name, encoding='latin1') as f:
            parts = re.split(r'^=+(?:\nSESSION | )(.*?)(?:\n=+| =+)\n', f.read(), flags=re.M)
        for date, body in zip(parts[1::2], parts[2::2]):
            head, lines, add = [], [], 0
            for row in body.splitlines():
                m = re.match(r'(\d\d):(\d\d):(\d\d)  (\w+) +(.*)', row)
                if m:
                    at = int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) + add
                    if lines and at < lines[-1].at - 43200:
                        add += 86400
                        at += 86400
                    lines.append(Line(at, m[4], m[5]))
                elif lines and row.strip():
                    lines[-1] = lines[-1]._replace(text=lines[-1].text + '\n' + row[19:])
                elif row.strip():
                    head.append(row)
            result.append((date, head, lines))
    return result


def clock(at):
    return '%02d:%02d:%02d' % (at // 3600 % 24, at // 60 % 60, at % 60)


def show(lines):
    color = sys.stdout.isatty()
    for l in lines:
        kind = '%-7s' % l.kind
        if color and l.kind in ANSI:
            kind = '\x1b[%sm%s\x1b[0m' % (ANSI[l.kind], kind)
        print('%s  %s  %s' % (clock(l.at), kind, l.text.replace('\n', '\n' + ' ' * 19)))


def short(line):
    return line._replace(text=line.text.split('\n')[0])


def crashes(folder, date):
    """Reports of crashes from the start of this session on."""
    start = datetime.datetime.strptime(date, '%Y-%m-%d %H:%M').timestamp()
    return sorted(f for f in glob.glob(os.path.join(folder, 'crashes', '*.txt')) if os.path.getmtime(f) >= start)


def summary(folder, date, head, lines):
    print('SESSION', date)
    print('\n'.join(head))
    crashed = [l for l in lines if l.kind == 'CRASH']
    ended = crashed or any(l.kind == 'END' for l in lines)
    print('\n%s, %d minutes. %s' % ('CRASHED' if crashed else 'Closed normally' if ended else 'NO END: it still runs, crashed or was stopped by force',
          (lines[-1].at - lines[0].at) / 60 if lines else 0,
          ', '.join('%d %s' % (n, k) for k, n in collections.Counter(l.kind for l in lines).most_common())))
    for f in crashes(folder, date):
        print('Crash report from then or later:', f)
    rates = [float(m[1]) for l in lines if l.kind == 'MINUTE' and (m := re.match(r'(\d+) fps', l.text))]
    if rates:
        print('Frames per second by minute: lowest %.0f, middle %.0f, highest %.0f' % (min(rates), sorted(rates)[len(rates) // 2], max(rates)))

    problems = [l for l in lines if l.kind in PROBLEMS and l.kind != 'MARK']
    print('\n--- Problems (%d) ---' % len(problems))
    show(problems)
    for mark in (l for l in lines if l.kind == 'MARK'):
        print('\n--- Around the mark %s ---' % mark.text.split('\n')[0])
        show(short(l) if l is not mark else l for l in lines if mark.at - 40 <= l.at <= mark.at + 10)
    if not ended and lines:
        print('\n--- The last lines ---')
        show(map(short, lines[-12:]))


def picture(folder, text):
    m = re.search(r'Picture of #\d+: (\S+)', text)
    path = m and os.path.join(folder, '..', m[1])
    if not path or not os.path.exists(path):
        return ''
    try:
        from PIL import Image
        image = Image.open(path).convert('RGB')
        image.thumbnail((1280, 720))
        data = io.BytesIO()
        image.save(data, 'JPEG', quality=82)
        return '<img alt="Picture of this mark" src="data:image/jpeg;base64,%s">' % base64.b64encode(data.getvalue()).decode()
    except ImportError:
        return '<p>Picture: %s</p>' % html.escape(os.path.abspath(path))


def page(folder, date, head, lines):
    counts = collections.Counter(l.kind for l in lines)
    chips = ''.join('<button aria-pressed="true" data-kind="%s" style="--c:%s">%s <b>%d</b></button>' % (k, COLORS.get(k, '#8a919c'), k.capitalize(), counts[k])
                    for k in COLORS if counts[k])
    rows = ''
    for l in lines:
        first, _, rest = l.text.partition('\n')
        more = ('<pre>%s</pre>' % html.escape(rest) if rest else '') + (picture(folder, first) if l.kind == 'PICTURE' else '')
        rows += '<li data-kind="%s" style="--c:%s"><time>%s</time><span class="k">%s</span><div>%s%s</div></li>\n' % (
            l.kind, COLORS.get(l.kind, '#8a919c'), clock(l.at), l.kind, html.escape(first), more)
    return PAGE % dict(date=html.escape(date), head=html.escape('\n'.join(head)), chips=chips, rows=rows)


PAGE = '''<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Session %(date)s</title><style>
:root{color-scheme:dark}*{box-sizing:border-box}
body{margin:0 auto;max-width:1200px;padding:28px 20px 80px;background:#101317;color:#d5d9df;font:15px/1.5 "Segoe UI",system-ui,sans-serif}
h1{font-size:24px;margin:0 0 12px}pre{margin:6px 0;white-space:pre-wrap;font:13px/1.55 Consolas,monospace;color:#a9b0ba}
summary{cursor:pointer;color:#a9b0ba}
.bar{position:sticky;top:0;background:#101317;padding:14px 0;display:flex;flex-wrap:wrap;gap:6px;border-bottom:1px solid #262b32}
button,input{font:inherit;font-size:13px;padding:5px 11px;border-radius:6px;border:1px solid #323841;background:#1a1e24;color:#d5d9df}
button{cursor:pointer}button[data-kind]{color:var(--c)}button[aria-pressed=false]{opacity:.4;text-decoration:line-through}
input{flex:1;min-width:180px}ul{list-style:none;margin:0;padding:0}
li{display:grid;grid-template-columns:74px 76px 1fr;gap:8px;padding:5px 8px;border-bottom:1px solid #1b1f25}
time{color:#7d8590;font-variant-numeric:tabular-nums}.k{color:var(--c);font-size:12px;font-weight:600;padding-top:2px}
li div{min-width:0;overflow-wrap:anywhere}li[data-kind=MAP]{margin-top:18px;font-weight:600}
li[data-kind=MARK]{background:#2a1719;border-radius:6px;margin:8px 0}img{max-width:100%%;border-radius:6px;margin-top:8px}[hidden]{display:none!important}
@media(max-width:640px){li{grid-template-columns:66px 1fr}li div{grid-column:1/-1}}
</style><h1>Session %(date)s</h1><details open><summary>Build, computer and options</summary><pre>%(head)s</pre></details>
<div class="bar"><button id="problems">Only problems</button>%(chips)s<input id="find" type="search" aria-label="Search" placeholder="Search, for example c_buscity or 18:03"></div>
<ul>%(rows)s</ul><p id="none" hidden>Nothing fits. Turn a kind on again or clear the search.</p><script>
const chips=[...document.querySelectorAll('button[data-kind]')],rows=[...document.querySelectorAll('li')],find=document.getElementById('find'),only=document.getElementById('problems')
const P=['CRASH','MARK','PICTURE','DEATH','WARN','HITCH','GAME'];let few=false
function show(){const on=new Set(chips.filter(c=>c.ariaPressed=='true').map(c=>c.dataset.kind)),q=find.value.toLowerCase();let n=0
for(const r of rows){r.hidden=!on.has(r.dataset.kind)||!r.textContent.toLowerCase().includes(q);n+=!r.hidden}document.getElementById('none').hidden=n>0}
for(const c of chips)c.onclick=()=>{c.ariaPressed=c.ariaPressed=='true'?'false':'true';show()}
only.onclick=()=>{few=!few;only.textContent=few?'Everything':'Only problems';for(const c of chips)c.ariaPressed=String(!few||P.includes(c.dataset.kind));show()}
find.oninput=show</script></html>'''


def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    args.add_argument('--all', action='store_true')
    args.add_argument('--kind')
    args.add_argument('--around')
    args.add_argument('--span', type=int, default=60)
    args.add_argument('--back', type=int, default=0)
    args.add_argument('--html', action='store_true')
    args.add_argument('--no-open', action='store_true', help='only write the page')
    args.add_argument('--details', action='store_true', help='madsimon_details.txt: what each bot did, and what the map fired')
    args.add_argument('--test', action='store_true')
    args.add_argument('--file')
    a = args.parse_args()

    path = a.file or os.path.join(TEST if a.test else STEAM, 'madsimon_details.txt' if a.details else 'madsimon_session.txt')
    folder = os.path.dirname(os.path.abspath(path))
    found = sessions(path)
    if a.back < 0 or a.back >= len(found):
        sys.exit('%d sessions in %s' % (len(found), path))
    date, head, lines = found[-1 - a.back]

    if a.html:
        out = os.path.join(folder, 'madsimon_session.html')
        with open(out, 'w', encoding='utf8') as f:
            f.write(page(folder, date, head, lines))
        print(out)
        if not a.no_open:
            webbrowser.open('file:///' + out.replace('\\', '/'))
    elif a.around:
        h, m, *s = map(int, a.around.split(':'))
        at = h * 3600 + m * 60 + (s[0] if s else 0)
        show(l for l in lines if min(abs(l.at % 86400 - at), 86400 - abs(l.at % 86400 - at)) <= a.span)
    elif a.kind:
        show(l for l in lines if l.kind in a.kind.upper().split(','))
    elif a.all:
        print('\n'.join(head) + '\n')
        show(lines)
    else:
        summary(folder, date, head, lines)


if __name__ == '__main__':
    main()
