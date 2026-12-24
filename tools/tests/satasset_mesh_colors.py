"""
    Name:         satasset_mesh_colors.py
    Description:  The test of the colour modes of satasset's textured faces (#704), which satasset_mesh_texture.py runs:
                  --colors 16 and 256, and a model that mixes them with RGB by --colors-material. A small VDP1 reads what
                  satasset writes: from a face's CMDPMOD, CMDCOLR, CMDSRCA and CMDSIZE to the RGB word of each dot, through
                  the lookup table or the colour bank, and each dot is compared with the picture's: the same where the
                  table holds the colours, the nearest entry's where it doesn't.
    Version:      0.1.0
    Created:      24-12-2026
    Modified:     24-12-2026
    Author:       Sebastian Toyos

    The reader is this module's, from ST-013-R3 (the colour mode bits, p. 89; the lookup table, 5.2, p. 62, and CMDCOLR,
    p. 101) and model.c's header, never from satasset's source. Its control changes one word of what satasset wrote and
    must see it.
"""

import os
import re

import satasset_mesh
import satasset_mesh_texture

# CMDPMOD: the colour mode in bits 5-3 (ST-013-R3 p. 89), SPD in bit 6 (p. 79), ECD in bit 7.
PMOD_MODE_SHIFT = 3
PMOD_MODE_MASK = 7
PMOD_SPD = 0x0040
PMOD_ECD = 0x0080
MODE_LOOKUP = 1
MODE_BANK_256 = 4
MODE_RGB = 5
BITS = {MODE_LOOKUP: 4, MODE_BANK_256: 8, MODE_RGB: 16}
MODES = {"rgb": MODE_RGB, "16": MODE_LOOKUP, "256": MODE_BANK_256}
OPAQUE = 0x8000

WORD = re.compile(r"0x([0-9A-F]{4})")


def _block(text, name):
	"""The lines of a generated C file's array."""
	found = re.search(r"%s\[[^\n]*= \{\n(.*?)\n\};" % name, text, re.S)
	return found.group(1) if found else ""


def read_output(c_text, h_text, symbol):
	"""What satasset wrote of the textured faces: the faces' command words, the textures, the characters' words and the
	palette's, and the header's numbers."""
	attributes = [tuple(int(v, 16) for v in row[:3]) + (int(row[3]),) for row in re.findall(
		r"\.control = \{ \.raw = 0x(\w+) \}, \.draw_mode = \{ \.raw = 0x(\w+) \}, \.palette_data = \{ \.raw = 0x(\w+) \}, "
		r"\.texture_slot = (\d+)", _block(c_text, symbol + "_attributes"))]
	textures = [(int(a, 16), int(b, 16)) for a, b in re.findall(r"\.vram_index = 0x(\w+), \.size = 0x(\w+)",
		_block(c_text, symbol + "_textures"))]
	return {
		"attributes": attributes,
		"textures": textures,
		"words": [int(w, 16) for w in WORD.findall(_block(c_text, symbol + "_characters"))],
		"palette": [int(w, 16) for w in WORD.findall(_block(c_text, symbol + "_palette"))],
		"defines": {k: int(v) for k, v in re.findall(r"^#define %s_(\w+) (\d+)$" % symbol.upper(), h_text, re.M)},
		"placed": ("extern attribute_t %s_attributes" % symbol) in h_text,
	}


def read_character(out, face):
	"""The VDP1's reading of a face's character: rows of (code, RGB word or None when the dot isn't drawn)."""
	ctrl, pmod, colr, slot = face
	mode = pmod >> PMOD_MODE_SHIFT & PMOD_MODE_MASK
	bits = BITS[mode]
	index, size = out["textures"][slot]
	width, height = (size >> 8 & 0x3F) * 8, size & 0xFF
	first = index * 8 // 2
	rows = []
	for y in range(height):
		row = []
		for x in range(width):
			dot = y * width + x
			word = out["words"][first + dot * bits // 16]
			code = word >> (16 - bits - dot * bits % 16) & (1 << bits) - 1
			if code == 0 and not pmod & PMOD_SPD:
				row.append((code, None))
			elif mode == MODE_RGB:
				row.append((code, code))
			elif mode == MODE_LOOKUP:
				row.append((code, out["words"][colr * 8 // 2 + code]))
			else:
				# The VDP2 draws no sprite dot of entry 0; the bank is 0 here, so CMDCOLR adds nothing.
				row.append((code, out["palette"][code] if code else None))
		rows.append(row)
	return rows


def _distance(a, b):
	return sum(((a >> s & 31) - (b >> s & 31)) ** 2 for s in (0, 5, 10))


def _table(out, face):
	"""The entries a face's dots may take, the undrawn one left out."""
	_, pmod, colr, _ = face
	if pmod >> PMOD_MODE_SHIFT & PMOD_MODE_MASK == MODE_BANK_256:
		return out["palette"][1:]
	table = out["words"][colr * 8 // 2:colr * 8 // 2 + 16]
	return table if pmod & PMOD_SPD else table[1:]


def differences(out, faces, exact):
	"""What is wrong in satasset's output against the faces expected: (material's mode, the picture's rows, the rectangle),
	None for one with no texture. exact: every colour must come out as it is; otherwise as its table's nearest entry."""
	wrong = []
	error = 0
	for f, face in enumerate(faces):
		if face is None:
			continue
		mode, rows, (x0, y0, w, h) = face
		pmod = out["attributes"][f][1]
		if pmod >> PMOD_MODE_SHIFT & PMOD_MODE_MASK != MODES[mode] or not pmod & PMOD_ECD:
			wrong.append(f"face {f}: CMDPMOD {pmod:04X} for {mode}")
			continue
		got = read_character(out, out["attributes"][f])
		if (len(got[0]), len(got)) != (w, h):
			wrong.append(f"face {f}: a character of {len(got[0])}x{len(got)}")
			continue
		want = [[satasset_mesh_texture.rgb1555(*rows[y][x]) for x in range(x0, x0 + w)] for y in range(y0, y0 + h)]
		if MODES[mode] != MODE_RGB and out["attributes"][f][2] % 4 != 0:
			wrong.append(f"face {f}: a lookup table off its 20H bytes, CMDCOLR {out['attributes'][f][2]:04X}")
		nearest = {}
		for y in range(h):
			for x in range(w):
				drawn, word = got[y][x][1], want[y][x]
				if (drawn is None) != (not word & OPAQUE):
					wrong.append(f"face {f}: the dot {x},{y} is {drawn}, the picture's {word:04X}")
				elif drawn is None or drawn == word:
					continue
				elif exact or MODES[mode] == MODE_RGB:
					wrong.append(f"face {f}: the dot {x},{y} is {drawn:04X}, the picture's {word:04X}")
				else:
					if word not in nearest:
						nearest[word] = min(_distance(word, e) for e in _table(out, out["attributes"][f]) if e & OPAQUE)
					error += _distance(drawn, word)
					if _distance(drawn, word) != nearest[word]:
						wrong.append(f"face {f}: the dot {x},{y} is {drawn:04X}, not the nearest to {word:04X}")
	return wrong[:6], error


def _size(faces, tables):
	"""The bytes of the characters: each distinct one at its mode's bits a dot, on 20H bytes, and 20H a lookup table."""
	seen = {(mode, id(rows), rect) for mode, rows, rect in filter(None, faces)}
	return sum(-(-(rect[2] * rect[3] * BITS[MODES[mode]] // 8) // 32) * 32 for mode, _, rect in seen) + 32 * tables


# The rectangles of the pictures below, as vt lines: two 16x16 halves of a picture 32 wide and 16 high.
LEFT = (0, 0, 16, 16)
RIGHT = (16, 0, 16, 16)


def _model(name, materials, faces):
	"""An OBJ of one quad a face, each a material and a rectangle of its picture 32x16, or None for no texture; its MTL."""
	obj = ["mtllib %s.mtl" % name, "v 0 0 0", "v 1 0 0", "v 1 1 0", "v 0 1 0"]
	vt = 0
	for material, rect in faces:
		obj.append("usemtl " + material)
		if rect is None:
			obj.append("f 1 2 3 4")
			continue
		x0, y0, w, h = rect
		for x, y in ((x0, y0), (x0 + w, y0), (x0 + w, y0 + h), (x0, y0 + h)):
			obj.append("vt %.8f %.8f" % (x / 32, 1 - y / 16))
		obj.append("f " + " ".join("%d/%d" % (k + 1, vt + k + 1) for k in range(4)))
		vt += 4
	mtl = "".join("newmtl %s\nKd 0.5 0.5 0.5\n%s" % (m, "map_Kd %s.png\n" % p if p else "") for m, p in materials.items())
	return "\n".join(obj) + "\n", mtl


def _picture(colors, holes=()):
	"""32x16 dots of `colors` distinct colours, the holes transparent."""
	word = lambda i: ((i % 32) * 8, (i // 32 % 32) * 8, (i * 7 % 32) * 8, 255)
	return [[(0, 0, 0, 0) if (x, y) in holes else word((y * 32 + x) % colors) for x in range(32)] for y in range(16)]


def _run(run, tmp, name, options, fails):
	r = run("mesh", name + ".obj", name + ".c", name + ".h", name, *options)
	if r.returncode:
		fails.append(f"{name} (mesh colors) {options}: exit {r.returncode}: {r.stderr.strip()}")
		return None
	return satasset_mesh._get(os.path.join(tmp, name + ".c")), satasset_mesh._get(os.path.join(tmp, name + ".h"))


def check(run, tmp):
	"""satasset_mesh_texture.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	fails = []

	def case(name, pictures, materials, faces, modes, options, exact, tables, palette):
		"""One model in the modes its options give its materials, read back; the lookup tables and palette entries that
		must be there. Returns the squared error left."""
		obj, mtl = _model(name, materials, faces)
		extra = {name + ".mtl": mtl, **{p + ".png": rows for p, rows in pictures.items()}}
		satasset_mesh._put(os.path.join(tmp, name + ".obj"), obj)
		satasset_mesh._put_extra(tmp, extra)
		texts = _run(run, tmp, name, options, fails)
		if texts is None:
			return None
		out = read_output(*texts, name)
		want = [None if rect is None else (modes[m], pictures[materials[m]], rect) for m, rect in faces]
		wrong, error = differences(out, want, exact)
		d = out["defines"]
		if len(out["attributes"]) != len(faces):
			wrong.append(f"{len(out['attributes'])} faces")
		if (d.get("LOOKUP_TABLES", 0), d.get("PALETTE_COLORS", 0)) != (tables, palette):
			wrong.append(f"{d.get('LOOKUP_TABLES', 0)} lookup tables and {d.get('PALETTE_COLORS', 0)} palette entries, "
				f"want {tables} and {palette}")
		if len(out["palette"]) != palette:
			wrong.append(f"{len(out['palette'])} palette words")
		if d["CHARACTERS_SIZE"] != _size(want, tables) or d["CHARACTERS_SIZE"] != 2 * len(out["words"]):
			wrong.append(f"{d['CHARACTERS_SIZE']} bytes of characters, want {_size(want, tables)}")
		if tables and d["LOOKUP_TABLES_OFFSET"] != d["CHARACTERS_SIZE"] - 32 * tables:
			wrong.append(f"the lookup tables at {d['LOOKUP_TABLES_OFFSET']}")
		if out["placed"] != (tables + palette > 0):
			wrong.append("the attributes are const, or not, the other way round")
		if wrong:
			fails.append(f"{name} (mesh colors) {options}: {wrong}")
		# The control: a dot of the first textured face changed is seen.
		first = next(a for a, rect in zip(out["attributes"], faces) if rect[1] is not None)
		out["words"][out["textures"][first[3]][0] * 8 // 2 + 1] ^= 0x1111
		if not differences(out, want, exact)[0]:
			fails.append(f"{name} (mesh colors) {options}: the control, a changed word, wasn't seen")
		return error

	one = {"stone": "cstone"}
	both = [("stone", LEFT), ("stone", RIGHT)]
	hole = {(3, 2), (20, 9)}
	# 16 colours with no transparent dot: every entry a colour (SPD 1), one table for the picture's two characters; with
	# holes, 15 and the transparent code; then one colour too many, so each character has the table that suits it.
	case("c16", {"cstone": _picture(16)}, one, both, {"stone": "16"}, ["--colors", "16"], True, 1, 0)
	case("c16h", {"cstone": _picture(15, hole)}, one, both, {"stone": "16"}, ["--colors", "16"], True, 1, 0)
	case("c16x", {"cstone": _picture(17)}, one, both, {"stone": "16"}, ["--colors", "16"], False, 2, 0)
	# Two characters whose colours don't fit together have a table each: 12 colours on the left, 12 others on the right.
	apart = [[((x % 12) * 16, (x // 16) * 200, y % 1, 255) if x < 16 else ((x % 12) * 16, 200, 0, 255) for x in range(32)]
		for y in range(16)]
	case("c16t", {"cstone": apart}, one, both, {"stone": "16"}, ["--colors", "16"], True, 2, 0)
	# 256: 255 colours and entry 0, with and without holes; then 512, more than a bank has.
	case("c256", {"cstone": _picture(255)}, one, both, {"stone": "256"}, ["--colors", "256"], True, 0, 256)
	case("c256h", {"cstone": _picture(40, hole)}, one, both, {"stone": "256"}, ["--colors", "256"], True, 0, 41)
	many = case("c256x", {"cstone": _picture(512)}, one, both, {"stone": "256"}, ["--colors", "256"], False, 0, 256)
	# Fewer entries leave more error: the same picture in 16 colours.
	few = case("c512", {"cstone": _picture(512)}, one, both, {"stone": "16"}, ["--colors", "16"], False, 2, 0)
	# What rounding each channel to 2, 4 and 2 steps leaves, a table of 16 anyone has: ours must leave less.
	step = lambda v, n: (v * n // 32 * 2 + 1) * 16 // n
	plain = 0
	for row in _picture(512):
		for r, g, b, _ in row:
			r, g, b = r >> 3, g >> 3, b >> 3
			plain += (r - step(r, 4)) ** 2 + (g - step(g, 2)) ** 2 + (b - step(b, 2)) ** 2
	if many is not None and few is not None and not 0 < many < few < plain:
		fails.append(f"mesh colors: the error is {many} with 255 colours, {few} with 16 and {plain} with a fixed 16")

	# A mixed model: three materials, one a mode each by --colors-material over --colors, a face with no texture between
	# them, and one picture drawn both in 16 colours and in RGB, a character in each.
	pictures = {"cstone": _picture(16), "cwood": _picture(100)}
	materials = {"stone": "cstone", "wood": "cwood", "sign": "cstone", "plain": None}
	faces = [("stone", LEFT), ("wood", LEFT), ("plain", None), ("sign", LEFT), ("wood", RIGHT), ("stone", LEFT)]
	case("cmix", pictures, materials, faces, {"stone": "16", "wood": "256", "sign": "rgb"},
		["--colors", "16", "--colors-material", "wood", "256", "--colors-material", "sign", "rgb"], True, 1, 101)

	# --colors rgb is the format's default, byte for byte; the default's own bytes are satasset_mesh_texture.py's.
	want, got = _run(run, tmp, "cmix", [], fails), _run(run, tmp, "cmix", ["--colors", "rgb"], fails)
	if want is None or want != got or "LOOKUP" in want[1] or "PALETTE" in want[1]:
		fails.append("mesh colors: --colors rgb isn't the default's bytes")

	for what, options, code in (("a mode that isn't one", ["--colors", "8"], 2), ("--colors twice", ["--colors", "16"] * 2, 2),
			("--colors alone", ["--colors"], 2), ("--colors-material without its mode", ["--colors-material", "wood"], 2),
			("--colors-material twice", ["--colors-material", "wood", "16"] * 2, 2),
			("--colors-material of a material the model hasn't", ["--colors-material", "iron", "16"], 1)):
		r = run("mesh", "cmix.obj", "cmix.c", "cmix.h", "cmix", *options)
		if r.returncode != code:
			fails.append(f"mesh colors {what}: exit {r.returncode}, expected {code}")
	return fails
