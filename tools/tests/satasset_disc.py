"""
Name:         satasset_disc.py
Description:  satasset_test.py's checks of --disc (#913): a source converted into C and into a file for the disc gives the
              same bytes, each array where the header says it is, and the same sizes and counts in both headers; the
              formats --disc refuses. The C's numbers are read here and put high byte first, as the SH-2 has them. The
              mesh, whose C names libmic3d's types, is sdk/tests/asset_disc.py's, which has the compiler. And of
              --reload (#28): the C's arrays without their const, the bytes --disc gives beside them, where each part goes,
              and a layout that is a CRC-32 of the header, the same for another picture of the same sizes.
Version:      0.2.0
Created:      24-12-2026
Modified:     27-12-2026 (0.2.0: --reload and the layout, #28)
Author:       Sebastian Toyos
"""

import json
import os
import re
import wave
import zlib

ARRAY = re.compile(r"^(?:const )?uint(8|16|32)_t (\w+)\[.*?\] __attribute__\(\(aligned\(4\)\)\) = \{\n(.*?)^\};", re.M | re.S)
DEFINE = re.compile(r"^#define (\w+) (\S+)$", re.M)
SYMBOL = "thing"
UPPER = "THING"


def _arrays(text):
	"""{name: bytes} of a generated C file's arrays, high byte first."""
	return {name: b"".join(int(v, 16).to_bytes(int(bits) // 8, "big") for v in re.findall(r"0x[0-9A-F]+", body))
		for bits, name, body in ARRAY.findall(text)}


LAYOUT = re.compile(r"^/\* A CRC-32 of the rest of this file: .*\n#define THING_LAYOUT 0x([0-9A-F]{8})u\n\n", re.M)


def _layout(header):
	"""(the header without its layout, the layout, whether it is the CRC-32 of the rest)."""
	found = LAYOUT.search(header)
	if not found:
		return header, None, False
	rest = header[:found.start()] + header[found.end():]
	return rest, int(found[1], 16), zlib.crc32(rest.encode()) == int(found[1], 16)


def _differences(arrays, linked, header, data):
	"""What a file for the disc and its header have wrong against the C's arrays and its header."""
	wrong = []
	header, _, right = _layout(header)
	if not right:
		wrong.append("the layout isn't the header's CRC-32")
	got = dict(DEFINE.findall(header))
	end = 0
	for name, want in arrays.items():
		part = name[len(SYMBOL) + 1:].upper() or "DATA"
		offset, size = int(got.pop(f"{UPPER}_{part}_OFFSET", -1)), int(got.pop(f"{UPPER}_{part}_SIZE", -1))
		if offset % 4 or offset < end or data[offset:offset + size] != want or size != len(want):
			wrong.append(f"{name} at {offset}, {size} bytes")
		if not re.search(rf"^static inline const uint\d+_t \*{name}\(const void \*file\) \{{\n\treturn .* \+ {offset}\);$",
				header, re.M):
			wrong.append(f"no function {name} at {offset}")
		end = offset + size
	if int(got.pop(f"{UPPER}_FILE_SIZE", -1)) != len(data) or end != len(data):
		wrong.append(f"{UPPER}_FILE_SIZE or the last array's end isn't the file's {len(data)} bytes")
	if got != dict(DEFINE.findall(linked)):
		wrong.append(f"the header's other values {got}")
	return wrong


def check(run, tmp, write_png):
	fails = []
	path = lambda name: os.path.join(tmp, name)
	# 32x24 dots: 224 colours at most for the 8-bit formats, 13 for the 4-bit ones, and the transparent one.
	write_png(path("disc.png"), [[(x * 8, y % 7 * 8, 0, 255) if (x + y) % 11 else (0, 0, 0, 0)
		for x in range(32)] for y in range(24)])
	write_png(path("disc4.png"), [[((x * y) % 13 * 16, 0, 255, 255) if (x + y) % 11 else (0, 0, 0, 0)
		for x in range(32)] for y in range(24)])
	with open(path("disc.txt"), "w", encoding="utf-8", newline="\n") as f:
		f.write("ABCDEFGHIJKL")
	for name, width in (("disc8.wav", 1), ("disc16.wav", 2)):
		with wave.open(path(name), "wb") as w:
			w.setnchannels(1)
			w.setsampwidth(width)
			w.setframerate(22050)
			w.writeframes(bytes((i * 37 + 11) % 256 for i in range(101 * width)))
	files = (SYMBOL + ".c", SYMBOL + ".h", SYMBOL)
	cases = [(fmt, (fmt, "disc4.png" if fmt[-1] == "4" else "disc.png", *files)) for fmt in
		("rgb555", "pal4", "pal8", "tile4", "tile8", "sprite4", "sprite8", "sprite16")]
	cases += [("font", ("font", "disc4.png", "disc.txt", *files, "--widths")),
		("pcm 8", ("pcm", "disc8.wav", *files)), ("pcm 16", ("pcm", "disc16.wav", *files))]
	# A map of an editor (#691) is a picture here too.
	with open(path("disc.tmj"), "w", encoding="utf-8", newline="\n") as f:
		json.dump({"type": "map", "version": "1.10", "orientation": "orthogonal", "renderorder": "right-down", "infinite": False,
			"width": 4, "height": 2, "tilewidth": 8, "tileheight": 8, "layers": [{"type": "tilelayer", "id": 1, "name": "ground",
			"visible": True, "opacity": 1, "x": 0, "y": 0, "width": 4, "height": 2, "data": [1, 2, 3, 4, 5, 6, 7, 8]}],
			"tilesets": [{"firstgid": 1, "name": "tiles", "image": "disc4.png", "imagewidth": 32, "imageheight": 24, "tilewidth": 8,
			"tileheight": 8, "tilecount": 12, "columns": 4, "margin": 0, "spacing": 0}]}, f)
	cases.append(("a Tiled map", ("tile4", "disc.tmj", *files, "--layer", "ground")))
	for what, args in cases:
		results = []
		for disc in ((), ("--disc",)):
			r = run(*disc, *args)
			if r.returncode:
				fails.append(f"{what} {' '.join(disc)}: exit {r.returncode}: {r.stderr.strip()}")
				break
			with open(path(files[0]), "rb") as f:
				data = f.read()
			with open(path(files[1]), encoding="utf-8") as f:
				results.append((data, f.read()))
		if len(results) != 2:
			continue
		(source, linked), (data, header) = results
		arrays = _arrays(source.decode())
		wrong = _differences(arrays, linked, header, data)
		if not arrays or wrong:
			fails.append(f"{what} for the disc: {wrong or 'no arrays read from its C'}")
		# The control: a byte of the file changed is seen.
		if not _differences(arrays, linked, header, bytes([data[0] ^ 1]) + data[1:]):
			fails.append(f"{what} for the disc: the control, a changed byte, wasn't seen")
	for args in (("strings", "disc.txt", *files, "en.po"), ("qoa", "disc16.wav", *files), ("objects", "disc.tmj", *files),
			("grid", "disc.tmj", *files), ("animation", "disc.aseprite", *files)):
		r = run("--disc", *args)
		if r.returncode != 2 or "--disc" not in r.stderr:
			fails.append(f"--disc {args[0]}: exit {r.returncode}, {r.stderr.strip()!r}, 2 and a word of --disc expected")
	return fails + _reload(run, path, files, cases, write_png)


def _reload(run, path, files, cases, write_png):
	"""--reload's (#28)."""
	fails = []

	def text(name):
		with open(path(name), encoding="utf-8") as f:
			return f.read()

	def data(name):
		with open(path(name), "rb") as f:
			return f.read()

	for what, args in cases:
		if args[0] == "pcm":
			if run("--reload", *args).returncode != 2:
				fails.append(f"--reload takes {what}")
			continue
		if run("--disc", *args).returncode:
			fails.append(f"{what} --disc for --reload")
			continue
		want = data(files[0])
		r = run("--reload", *args)
		if r.returncode:
			fails.append(f"{what} --reload: exit {r.returncode}: {r.stderr.strip()}")
			continue
		source, header = text(files[0]), text(files[1])
		arrays = _arrays(source)
		size = len(want)
		table = f'const pc_link_asset_t {SYMBOL}_reload = {{ "{SYMBOL}", {UPPER}_LAYOUT, {size}, {SYMBOL}_parts, {len(arrays)} }};'
		parts = "".join(f"\t{{ {name}, sizeof({name}) }},\n" for name in arrays)
		if data(SYMBOL + ".bin") != want:
			fails.append(f"{what} --reload: its bytes aren't --disc's")
		if not arrays or "const uint" in source + header or table not in source or "{\n" + parts + "};" not in source:
			fails.append(f"{what} --reload: the C isn't its arrays, not const, and where each part goes")
		if not _layout(header)[2] or f"extern const pc_link_asset_t {SYMBOL}_reload;" not in header:
			fails.append(f"{what} --reload: its header's layout or its {SYMBOL}_reload")
	# Another picture of the same sizes has the layout, and one of other sizes has not.
	layouts = []
	for width, blue in ((32, 0), (32, 128), (40, 0)):
		write_png(path("again.png"), [[(x * 4, y * 8, blue, 255) for x in range(width)] for y in range(24)])
		run("--reload", "rgb555", "again.png", *files)
		layouts.append((_layout(text(files[1]))[1], data(SYMBOL + ".bin")))
	if layouts[0][0] != layouts[1][0] or layouts[0][1] == layouts[1][1] or layouts[0][0] == layouts[2][0]:
		fails.append(f"the layouts of two pictures of a size and one of another: {[hex(l[0] or 0) for l in layouts]}")
	return fails
