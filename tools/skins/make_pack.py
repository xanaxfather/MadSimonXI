"""Turns mods that replace files of the game into the folder madsimon/custom.

    python -B tools/skins/make_pack.py <untouched cryoffear> <output folder> <mod> [<mod> ...]

A mod is a folder that holds models, sound and mp3. Files that equal the ones of the game
are left out. If a later mod has another version of a sound, it becomes "name~2.wav", and
every enemy uses one of the two. A folder "all new monster models" gives the models that
are not in "models" under another name already.
"""
import filecmp, hashlib, os, shutil, struct, sys

def files(root):
	for folder, _, names in os.walk(root):
		for name in names:
			path = os.path.join(folder, name)
			yield os.path.relpath(path, root).replace("\\", "/").lower(), path

def digest(path):
	with open(path, "rb") as f:
		return hashlib.md5(f.read()).digest()

def textures(data):
	count, at = struct.unpack_from("<2i", data, 180)
	for i in range(count):
		name = data[at + 80 * i:at + 80 * i + 64].split(b"\0")[0].decode("latin1").lower()
		_, width, height, index = struct.unpack_from("<4i", data, at + 80 * i + 64)
		yield name, (width, height, index)

def graft(source, target, out, skip=()):
	"""The model "target" with the pictures of "source", where both have the same ones."""
	if not os.path.exists(source) or not os.path.exists(target):
		return
	with open(source, "rb") as f, open(target, "rb") as g:
		a, b = f.read(), bytearray(g.read())
	known = dict(textures(a))
	for name, (width, height, index) in textures(bytes(b)):
		if name in known and known[name][:2] == (width, height) and name not in skip:
			size = width * height + 768
			b[index:index + size] = a[known[name][2]:known[name][2] + size]
	with open(out, "wb") as f:
		f.write(b)

def main():
	game, out, mods = sys.argv[1], sys.argv[2], sys.argv[3:]
	seen = {}

	def is_original(path, name):
		original = os.path.join(game, name)
		return os.path.exists(original) and filecmp.cmp(path, original, False)

	def put(path, name):
		seen[name] = digest(path)
		target = os.path.join(out, name)
		os.makedirs(os.path.dirname(target), exist_ok=True)
		shutil.copyfile(path, target)

	for mod in mods:
		for kind, ending in (("models", ".mdl"), ("sound", ".wav"), ("mp3", ".mp3")):
			for name, path in files(os.path.join(mod, kind)):
				name = f"{kind}/{name}"
				if not name.endswith(ending) or is_original(path, name):
					continue
				if name in seen:
					if seen[name] == digest(path) or kind != "sound":
						continue
					name = name[:-4] + "~2.wav"
				put(path, name)

		for name, path in files(os.path.join(mod, "all new monster models")):
			name = "models/" + os.path.basename(name)
			if name.endswith(".mdl") and name not in seen and digest(path) not in seen.values() and not is_original(path, name) \
				and not is_original(path, "models/cutscene/" + os.path.basename(name)):
				put(path, name)

	# The cutscene in the street. The mod only has the one of another story for it, in which
	# Simon wears a striped hoodie. So this is the right one, with the Slower of the mod.
	models, originals = os.path.join(out, "models"), os.path.join(game, "models")
	graft(f"{models}/cutscene/bothdrew.mdl", f"{originals}/cutscene/both.mdl", f"{models}/cutscene/both.mdl",
		("head_face.bmp", "mouth.bmp", "bag.bmp", "glove_256.bmp", "hoodie_grey.bmp", "shoe_cut.bmp", "jeans.bmp"))

	# The scare, which is missing in the custom model.
	graft(f"{models}/dreamer.mdl", f"{originals}/dreamer.mdl", f"{models}/dreamer_scare.mdl")

	total = list(files(out))
	print(len(total), "files,", sum(os.path.getsize(p) for _, p in total) // 2 ** 20, "MB")

main()
