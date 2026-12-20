"""Gives the part of a figure in a cutscene model to other models of the same figure.

A cutscene with Simon and an enemy is one model, with a skeleton of its own, so it can not
simply wear the model of the enemy. But the enemy in it is the same mesh as the one in the
game. Comparing the two tells how each bone of the one lies in the other, and with that,
every version of the enemy can be moved over.
"""
import struct
import numpy as np

def text(d, at, size=64):
	return d[at:at + size].split(b"\0")[0].decode("latin1")

class Model:
	def __init__(self, path):
		with open(path, "rb") as f:
			self.d = d = f.read()
		i32 = self.i32 = lambda at: struct.unpack_from("<i", d, at)[0]
		self.bones = [struct.unpack_from("<i", d, i32(144) + i * 112 + 32) + struct.unpack_from("<6f", d, i32(144) + i * 112 + 64) for i in range(i32(140))]

		self.textures = {} # name: flags, width, height, pixels with the palette
		self.names = []
		for i in range(i32(180)):
			at = i32(184) + i * 80
			flags, w, h, pixels = struct.unpack_from("<4i", d, at + 64)
			self.names.append(text(d, at))
			self.textures[text(d, at)] = flags, w, h, d[pixels:pixels + w * h + 768]

		self.refs = struct.unpack_from(f"<{i32(192)}h", d, i32(200))
		self.parts = []
		for i in range(i32(204)):
			count, _, at = struct.unpack_from("<3i", d, i32(208) + i * 76 + 64)
			self.parts.append([self.version(at + k * 112) for k in range(count)])

	def version(self, at):
		d = self.d
		kind, radius, meshes, mesh, nv, v_bones, v, nn, n_bones, n = struct.unpack_from("<if8i", d, at + 64)
		result = {"name": text(d, at), "kind": kind, "radius": radius, "meshes": [],
			"v": np.frombuffer(d, "<f4", nv * 3, v).reshape(-1, 3), "v_bones": d[v_bones:v_bones + nv],
			"n": np.frombuffer(d, "<f4", nn * 3, n).reshape(-1, 3), "n_bones": d[n_bones:n_bones + nn]}

		for i in range(meshes):
			triangles, at, ref = struct.unpack_from("<3i", d, mesh + i * 20)
			strips = []
			while count := struct.unpack_from("<h", d, at)[0]:
				strips.append((count, [struct.unpack_from("<4h", d, at + 2 + 8 * k) for k in range(abs(count))]))
				at += 2 + 8 * abs(count)
			result["meshes"].append({"texture": self.names[self.refs[ref]], "triangles": triangles, "strips": strips})
		return result

	def rest(self):
		"""Where the bones are when nothing moves."""
		result = []
		for parent, x, y, z, a, b, c in self.bones:
			(sa, ca), (sb, cb), (sc, cc) = ((np.sin(k), np.cos(k)) for k in (a, b, c))
			m = np.eye(4)
			m[:3, :3] = np.array([[cc, -sc, 0], [sc, cc, 0], [0, 0, 1]]) @ np.array([[cb, 0, sb], [0, 1, 0], [-sb, 0, cb]]) @ np.array([[1, 0, 0], [0, ca, -sa], [0, sa, ca]])
			m[:3, 3] = x, y, z
			result.append(m if parent < 0 else result[parent] @ m)
		return result

def fit(a, b):
	"""The turn and the move that bring the points a to b."""
	ca, cb = a.mean(0), b.mean(0)
	u, _, vt = np.linalg.svd((a - ca).T @ (b - cb))
	turn = vt.T @ np.diag([1, 1, np.sign(np.linalg.det(vt.T @ u.T))]) @ u.T
	return turn, cb - turn @ ca

def corners(version):
	"""Points by their place on a picture, where the same ones of two models find each other."""
	result = {}
	for mesh in version["meshes"]:
		for _, strip in mesh["strips"]:
			for v, _, s, t in strip:
				result.setdefault((mesh["texture"], s, t), set()).add(v)
	return result

def align(model, known, figure):
	"""For each bone of the model: its bone in the cutscene, and how to get there."""
	rest = model.rest()
	points = np.array([rest[b][:3, :3] @ v + rest[b][:3, 3] for v, b in zip(known["v"], known["v_bones"])])
	bones, there, ours = figure["v_bones"], corners(figure), corners(known)

	# The pictures lie some pixels apart.
	shift = max(range(-4, 5), key=lambda k: sum((name, s + k, t) in there for name, s, t in ours))

	moves = {}
	miss = lambda v, w: np.linalg.norm(moves[bones[w]][0] @ points[v] + moves[bones[w]][1] - figure["v"][w])

	for step in range(3):
		pairs = {}
		for (name, s, t), mine in ours.items():
			others = there.get((name, s + shift, t), ())
			for v in mine:
				if step == 0: # Only the clear ones, the others follow when the bones are known
					if len(mine) == len(others) == 1:
						pairs.setdefault(bones[min(others)], set()).add((v, min(others)))
					continue
				error, w = min(((miss(v, w), w) for w in others if bones[w] in moves), default=(9, 0))
				if error < 0.5:
					pairs.setdefault(bones[w], set()).add((v, w))
		for bone, p in pairs.items():
			if len(p) >= 3:
				a, b = zip(*sorted(p))
				moves[bone] = fit(points[list(a)], figure["v"][list(b)])

	worst = max(miss(v, w) for p in pairs.values() for v, w in p)
	assert worst < 0.5, f"the figures differ by {worst}"

	votes = {}
	for bone, p in pairs.items():
		for v, _ in p:
			votes.setdefault(known["v_bones"][v], []).append(bone)

	result = {}
	for mine, found in votes.items():
		bone = max(set(found), key=found.count)
		turn, move = moves[bone]
		result[mine] = bone, turn @ rest[mine][:3, :3], turn @ rest[mine][:3, 3] + move
	return result

def recast(cutscene, part, known, sources, out):
	"""Writes the cutscene with other figures in its body part.

	known: the model and the version of it that is the same as the one in the cutscene
	sources: for each new figure the model, the version, and where to take what it holds:
	another model and version, the picture that goes, and the picture that comes
	"""
	scene = Model(cutscene)
	ways = align(known[0], known[1], scene.parts[part][0])

	names, textures = [], []
	def use(model, name):
		if name not in names:
			names.append(name)
			textures.append(model.textures[name])
		return names.index(name)

	# All versions of the other parts keep their numbers in the list of pictures.
	refs = [0] * len(scene.refs)
	for i, versions in enumerate(scene.parts):
		for mesh in (m for v in versions for m in v["meshes"] if i != part):
			refs[scene.names.index(mesh["texture"])] = use(scene, mesh["texture"])
	assert scene.refs == tuple(range(len(scene.names))) and scene.i32(196) == 1

	d = bytearray(scene.d[:scene.i32(188)]) # The pictures are at the end
	def add(data):
		d.extend(b"\0" * (-len(d) % 4))
		at = len(d)
		d.extend(data)
		return at

	headers = b""
	for model, version, item in sources:
		meshes = [(version, model, m) for m in version["meshes"]]
		if item:
			other, held, old, new = item
			meshes = [m for m in meshes if m[2]["texture"] != old] + [(held, other, m) for m in held["meshes"] if m["texture"] == new]

		v, v_bones, n, n_bones, table = [], [], [], [], b""
		seen = {}
		for figure, owner, mesh in meshes:
			seen_n, first, strips = {}, len(n), b""
			for count, strip in mesh["strips"]:
				strips += struct.pack("<h", count)
				for a, b, s, t in strip:
					if (id(figure), a) not in seen:
						bone, turn, move = ways[figure["v_bones"][a]]
						seen[id(figure), a] = len(v)
						v.append(turn @ figure["v"][a] + move)
						v_bones.append(bone)
					if b not in seen_n: # The game counts on them being in the order of the meshes
						bone, turn, _ = ways[figure["n_bones"][b]]
						seen_n[b] = len(n)
						n.append(turn @ figure["n"][b])
						n_bones.append(bone)
					strips += struct.pack("<4h", seen[id(figure), a], seen_n[b], s, t)

			refs.append(use(owner, mesh["texture"]))
			table += struct.pack("<5i", mesh["triangles"], add(strips + b"\0\0"), len(refs) - 1, len(n) - first, 0)

		assert len(v) < 2048 and len(n) < 2048
		pack = lambda points: np.array(points, "<f4").tobytes()
		headers += struct.pack("<64sif10i", version["name"].encode(), version["kind"], version["radius"], len(meshes), add(table),
			len(v), add(bytes(v_bones)), add(pack(v)), len(n), add(bytes(n_bones)), add(pack(n)), 0, 0)

	struct.pack_into("<3i", d, scene.i32(208) + part * 76 + 64, len(sources), struct.unpack_from("<i", d, scene.i32(208) + part * 76 + 68)[0], add(headers))

	skins = add(struct.pack(f"<{len(refs)}h", *refs))
	table = add(bytes(80 * len(names)))
	pixels = add(b"")
	for i, (name, (flags, w, h, data)) in enumerate(zip(names, textures)):
		struct.pack_into("<64s4i", d, table + 80 * i, name.encode(), flags, w, h, len(d))
		d.extend(data)
	struct.pack_into("<6i", d, 180, len(names), table, pixels, len(refs), 1, skins)
	struct.pack_into("<i", d, 72, len(d))

	with open(out, "wb") as f:
		f.write(d)
