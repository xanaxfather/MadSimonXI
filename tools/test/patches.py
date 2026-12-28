"""Checks all code that Mad Simon XI has changed in the running test game.

A change is unsafe if other code of the game jumps into the middle of it: the shots of the
MP5 did, and the game crashed. Compares the DLLs in memory with their files, so nothing has
to be listed here. Start the game first and load a map. Needs: pip install capstone
"""
import ctypes as C, os, struct, sys
from ctypes import wintypes as W
from capstone import Cs, CS_ARCH_X86, CS_MODE_32

GAME = os.path.normcase(os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'test-game')))
k, p = C.WinDLL('kernel32', use_last_error=True), C.WinDLL('psapi')
k.OpenProcess.restype = W.HANDLE
k.ReadProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p]
p.EnumProcessModulesEx.argtypes = [W.HANDLE, C.c_void_p, W.DWORD, C.c_void_p, W.DWORD]
p.GetModuleFileNameExW.argtypes = [W.HANDLE, C.c_void_p, C.c_wchar_p, W.DWORD]


def modules():
	pids = (W.DWORD * 4096)(); used = W.DWORD()
	p.EnumProcesses(pids, C.sizeof(pids), C.byref(used))
	for pid in pids[:used.value // 4]:
		h = k.OpenProcess(0x410, False, pid)
		if not h:
			continue
		mods = (C.c_void_p * 1024)(); need = W.DWORD()
		if p.EnumProcessModulesEx(h, mods, C.sizeof(mods), C.byref(need), 3):
			names = {}
			for m in mods[:need.value // C.sizeof(C.c_void_p)]:
				name = C.create_unicode_buffer(600)
				p.GetModuleFileNameExW(h, m, name, 600)
				names[os.path.normcase(name.value)] = m
			if os.path.join(GAME, 'cof.exe') in names:
				return h, names
	sys.exit('The test game is not running.')


def check(h, path, base):
	d = open(path, 'rb').read()
	pe = struct.unpack_from('<I', d, 60)[0]
	count, opt = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
	want, size = struct.unpack_from('<I', d, pe + 52)[0], struct.unpack_from('<I', d, pe + 80)[0]
	image = bytearray(size); code = []
	for i in range(count):
		_, vs, va, rs, r, *_, flags = struct.unpack_from('<8sIIIIIIHHI', d, pe + 24 + opt + 40 * i)
		image[va:va + min(rs, vs or rs)] = d[r:r + min(rs, vs or rs)]
		if flags & 0x20000000:
			code.append((va, min(vs, rs)))
	at, length = struct.unpack_from('<II', d, pe + 24 + 96 + 40)
	pointers = []; end = at + length
	while at < end:
		page, n = struct.unpack_from('<II', image, at)
		if not n:
			break
		for q in struct.unpack_from('<%dH' % ((n - 8) // 2), image, at + 8):
			if q >> 12 == 3:
				pointers.append(page + (q & 0xFFF))
		at += n
	targets = {}
	for q in pointers:
		value = struct.unpack_from('<I', image, q)[0]
		targets.setdefault(value - want, []).append(('pointer', q))
		struct.pack_into('<I', image, q, (value - want + base) & 0xFFFFFFFF)
	# Tables of addresses between the functions are no instructions
	in_code = lambda x: any(va <= x < va + n for va, n in code)
	known = {q for q in pointers if in_code(q)}
	table = {q + i for q in known if q + 4 in known or q - 4 in known for i in range(4)}
	md = Cs(CS_ARCH_X86, CS_MODE_32); md.skipdata = True
	changed = []
	for va, n in code:
		now = C.create_string_buffer(n)
		if not k.ReadProcessMemory(h, base + va, now, n, None):
			sys.exit('Cannot read ' + path)
		for address, length, name, op in md.disasm_lite(bytes(image[va:va + n]), va):
			if address in table or address + length - 1 in table:
				continue
			if name[0] in 'jcl' and op.startswith('0x') and (name[0] == 'j' or name == 'call' or name.startswith('loop')):
				targets.setdefault(int(op, 16), []).append((name, address))
		now = now.raw; i = 0
		while i < n:
			if now[i] != image[va + i]:
				j = i
				while any(now[x] != image[va + x] for x in range(j + 1, min(j + 5, n))):
					j += 1
				changed.append((va + i, va + j + 1)); i = j + 5
			i += 1
	bad = 0
	for a, b in changed:
		inside = [(t, s) for t in range(a + 1, b) for s in targets.get(t, ()) if not a <= s[1] < b]
		for t, (name, source) in inside:
			bad += 1
			print('  UNSAFE %s+0x%X..0x%X: %s at 0x%X goes to 0x%X' % (os.path.basename(path), a, b, name, source, t))
	print('%-12s %4d places changed, %d unsafe' % (os.path.basename(path), len(changed), bad))
	return bad


if __name__ == '__main__':
	handle, names = modules()
	total = 0
	for path, base in names.items():
		if path.startswith(GAME) and os.path.basename(path) in ('hw.dll', 'hl.dll', 'client.dll', 'gameui.dll', 'vgui2.dll', 'cof.exe'):
			total += check(handle, path, base)
	sys.exit(1 if total else 0)
