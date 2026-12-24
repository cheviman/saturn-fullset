"""
Name:         satasset_disc.py
Description:  satasset_test.py's checks of --disc (#913): a source converted into C and into a file for the disc gives the
              same bytes, each array where the header says it is, and the same sizes and counts in both headers; the
              formats --disc refuses. The C's numbers are read here and put high byte first, as the SH-2 has them. The
              mesh, whose C names libmic3d's types, is sdk/tests/asset_disc.py's, which has the compiler.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos
"""

import json
import os
import re
import wave

ARRAY = re.compile(r"^const uint(8|16|32)_t (\w+)\[.*?\] __attribute__\(\(aligned\(4\)\)\) = \{\n(.*?)^\};", re.M | re.S)
DEFINE = re.compile(r"^#define (\w+) (\S+)$", re.M)
SYMBOL = "thing"
UPPER = "THING"


def _arrays(text):
	"""{name: bytes} of a generated C file's arrays, high byte first."""
	return {name: b"".join(int(v, 16).to_bytes(int(bits) // 8, "big") for v in re.findall(r"0x[0-9A-F]+", body))
		for bits, name, body in ARRAY.findall(text)}


def _differences(arrays, linked, header, data):
	"""What a file for the disc and its header have wrong against the C's arrays and its header."""
	wrong = []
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
	return fails
