"""Puts the names of functions into a crash report.

    python tools/crash/names.py <report.txt>

The names of the game come from DeCoF beside this repository (docs/progress.csv), those of
Mad Simon XI from the map file of the last build, if the report is from that build.
"""
import bisect
import csv
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BASES = {'hw': 0x1D00000, 'hl': 0x10000000, 'client': 0x10000000}


def game():
	table = {}
	with open(ROOT.parent / 'refs-decof/DeCoF/docs/progress.csv', encoding='utf8') as file:
		for row in csv.reader(file):
			if len(row) > 3 and row[0] in BASES:
				try:
					table.setdefault(row[0] + '.dll', []).append((int(row[1], 16) - BASES[row[0]], int(row[2]), row[3]))
				except ValueError:
					pass
	return table


def stamp():
	dll = (ROOT / 'msvc/bin/Release/Win32/CrashRpt.dll').read_bytes()
	return '%08X' % struct.unpack_from('<I', dll, struct.unpack_from('<I', dll, 0x3C)[0] + 8)


def ours(report):
	# tools/install.sh keeps the files of every build that was installed. The last build of all may be newer.
	version = re.search(r'Mad ?Simon XI? ([\d.]+)(?: \(build (\w+)\))?', report)
	path = ROOT.parent / 'builds' / ('%s-%s' % version.groups() if version else '-') / 'CrashRpt.map'
	build = re.search(r'#define PRODUCTVER_STR "([\d.]+)', (ROOT / 'MadSimonXI/resources/resource.h').read_text())
	if not path.exists() and version and build and version[1] == build[1] and version[2] in (None, stamp()):
		path = ROOT / 'msvc/bin/Release/Win32/CrashRpt.map'
	if not path.exists():
		print('(The names of CrashRpt.dll are left out: the files of build %s were not kept.)' % (version[1] if version else '?'))
		return []
	text = path.read_text(errors='replace')
	base = int(re.search(r'Preferred load address is (\w+)', text)[1], 16)
	places = sorted((int(at, 16) - base, name) for name, at in re.findall(r'^ 0001:\w+\s+(\S+)\s+(\w{8}) f', text, re.M))
	return [(at, following[0] - at, name) for (at, name), following in zip(places, places[1:] + [(1 << 30, '')])]


def main():
	report = Path(sys.argv[1]).read_text(errors='replace')
	table = game()
	table['CrashRpt.dll'] = ours(report)
	for places in table.values():
		places.sort()

	def name(match):
		places = table.get(match[1], [])
		at = int(match[2], 16)
		i = bisect.bisect(places, (at, 1 << 40, '')) - 1
		if i < 0 or at >= places[i][0] + places[i][1]:
			return match[0]
		return f'{match[0]}  {places[i][2]} + 0x{at - places[i][0]:X}'

	print(re.sub(r'([\w.]+\.dll) \+ 0x([0-9A-F]+)', name, report))


main()
