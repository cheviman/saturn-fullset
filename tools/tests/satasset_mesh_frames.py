"""
Name:         satasset_mesh_frames.py
Description:  The test of satasset's models animated by their points and of its COLLADA input (#1047), which
              satasset_mesh.py runs: a COLLADA model against its OBJ twin and every one the reader refuses; the walker
              sample's eight files as one model against each file converted by itself; a glTF's animation of a node, of
              a morph target and of a sparse one against their points worked out here; the frames, the options and the
              numbers refused.
Version:      0.1.2
Created:      26-12-2026
Modified:     27-12-2026 (0.1.2: a node that turns, widens or mirrors a model with normals, #141)
              26-12-2026 (0.1.1: what a review of the readers found, each with a broken file)
Author:       Sebastian Toyos

The reference of a frame is the still model of the same file, which satasset_mesh.py checks byte for byte. By itself:
    py tools/tests/satasset_mesh_frames.py <satasset>
"""

import base64
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WALKER = os.path.join(REPO, "sdk", "samples", "walker")
WALK_FRAMES = 8
# What a number of a normal is worth in fix16, by its bytes (frames.c of libmic3d).
NORMAL_STEP = {1: 1024, 2: 4}


def _put(tmp, name, data):
	with open(os.path.join(tmp, name), "wb") as f:
		f.write(data if isinstance(data, bytes) else data.encode())


def _text(tmp, name):
	with open(os.path.join(tmp, name), encoding="utf-8", newline="") as f:
		return f.read()


def _array(text, name, width):
	"""The numbers of a generated array, width at a time."""
	body = re.search(rf"\b{name}(?:\[[^\]]*\])+(?: __attribute__\(\(aligned\(4\)\)\))? = \{{\n(.*?)\n\}};", text, re.S)
	if not body:
		return None
	numbers = [int(n, 0) for n in re.findall(r"(?<![\w.])-?(?:0x[0-9A-F]+|\d+)\b", re.sub(r"/\*.*?\*/", "", body[1]))]
	return [tuple(numbers[i:i + width]) for i in range(0, len(numbers), width)]


class Animated:
	"""What a model of frames gives: each frame's points and normals in fix16, taken back as the console does."""

	def __init__(self, c, h, symbol):
		upper = symbol.upper()
		define = {name: int(value) for name, value in re.findall(r"^#define (\w+) (\d+)$", h, re.M)}
		self.count, self.points_count = define[f"{upper}_FRAMES"], define[f"{upper}_POINTS"]
		self.vectors = define[f"{upper}_VECTORS"]
		self.bytes = int(re.search(r"\.bytes = (\d)", c)[1])
		offset, step = (tuple(map(int, re.search(rf"\.{k} = \{{ (.*?) \}}", c)[1].split(", "))) for k in ("offset", "step"))
		normal = (NORMAL_STEP[self.bytes],) * 3

		def back(name, at, by):
			numbers = _array(c, f"{symbol}_frame_{name}", 3)
			if numbers is None:
				return None
			each = len(numbers) // self.count
			return [[tuple(at[k] + v[k] * by[k] for k in range(3)) for v in numbers[f * each:(f + 1) * each]]
				for f in range(self.count)]
		self.points = back("points", offset, step)
		self.normals = back("normals", (0, 0, 0), normal)
		self.faces = back("polygon_normals", (0, 0, 0), normal)
		self.bounds = _array(c, f"{symbol}_frame_bounds", 4)


def _polygons(c, symbol):
	return [tuple(map(int, re.findall(r"\d+", p))) for p in re.findall(r"\.indices = \{\{? ?(.*?) ?\}", c)] or [
		tuple(map(int, p)) for p in re.findall(r"\{ (\d+), (\d+), (\d+), (\d+) \}", c)]


# --- COLLADA

def _source(name, values, stride, count, params):
	given = "".join(f'<param name="{p}" type="float"/>' if p != "-" else '<param type="float"/>' for p in params)
	return (f'<source id="{name}"><float_array id="{name}-a" count="{len(values.split())}">{values}</float_array><technique_common>'
		f'<accessor source="#{name}-a" count="{count}" stride="{stride}">{given}</accessor></technique_common></source>')


BIND = ('<bind_material><technique_common><instance_material symbol="S0" target="#m-red"/>'
	'<instance_material symbol="S1" target="#m-tex"/></technique_common></bind_material>')
PLACED = f'<matrix>1 0 0 10 0 1 0 0 0 0 1 0 0 0 0 1</matrix><instance_geometry url="#g">{BIND}</instance_geometry>'


def dae(geometry, up="Y_UP", node=PLACED, head=""):
	return f"""<?xml version="1.0" encoding="utf-8"?>{head}
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><contributor><author>a &amp; b</author></contributor><unit name="meter" meter="1"/><up_axis>{up}</up_axis></asset>
<library_cameras/><library_lights/>
<library_images><image id="img"><init_from>dae%2Dskin.png</init_from></image></library_images>
<library_effects>
<effect id="e-red"><profile_COMMON><technique sid="common"><lambert><emission><color>0 0 0 1</color></emission><diffuse><color sid="diffuse">1 0.5 0 1</color></diffuse></lambert></technique></profile_COMMON></effect>
<effect id="e-tex"><profile_COMMON>
<newparam sid="surf"><surface type="2D"><init_from>img</init_from></surface></newparam>
<newparam sid="samp"><sampler2D><source>surf</source></sampler2D></newparam>
<technique sid="common"><phong><diffuse><texture texture="samp" texcoord="UV"/></diffuse><shininess><float>50</float></shininess></phong></technique></profile_COMMON></effect>
</library_effects>
<library_materials><material id="m-red" name="red"><instance_effect url="#e-red"/></material><material id="m-tex"><instance_effect url="#e-tex"/></material></library_materials>
<library_geometries><geometry id="g" name="G"><mesh>{geometry}</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="s"><node id="n" type="NODE">{node}</node></visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#s"/></scene>
</COLLADA>
"""


POINTS = _source("p", "0 0 0  8 0 0\n 8 8 0  0 8 0  2 2 5", 3, 5, "XYZ")
NORMALS = _source("n1", "0 0 1 0 1 0", 3, 2, "XYZ")
COORDS = _source("uv", "0 0 1 0 1 1 0 1", 2, 4, "ST")
VERTICES = '<vertices id="v"><input semantic="POSITION" source="#p"/></vertices>'
TRIANGLES = ('<triangles material="S0" count="2"><input semantic="VERTEX" source="#v" offset="0"/>'
	'<input semantic="NORMAL" source="#n1" offset="1"/><p>0 0 1 1 2 0  0 1 2 1 3 1</p></triangles>')
TEXTURED = ('<polylist material="S1" count="1"><input semantic="VERTEX" source="#v" offset="0"/>'
	'<input semantic="TEXCOORD" source="#uv" offset="1" set="1"/><vcount>4</vcount><p>0 0 1 1 2 2 3 3</p></polylist>')
PLAIN = POINTS + NORMALS + VERTICES + TRIANGLES
MTL = "newmtl red\nKd 1 0.5 0\nnewmtl m-tex\nKd 1 1 1\nmap_Kd dae-skin.png\n"

# Each a COLLADA model and the OBJ of what it says, worked out by hand.
DAE_TWINS = {
	# A node's matrix, a normal an index of its own, a colour.
	"matrix": (dae(PLAIN), "mtllib twin.mtl\nv 10 0 0\nv 18 0 0\nv 18 8 0\nv 10 8 0\nvn 0 0 1\nvn 0 1 0\nusemtl red\n"
		"f 1//1 2//2 3//1\nf 1//2 3//2 4//2\n"),
	# Z up, a node's transforms in their order (moved, turned a quarter round z, twice the size) over a child's, a source
	# with a number to pass over, polygons, and the node drawn again by another.
	"nodes": (dae(_source("p", "9 0 0 0 9 1 0 0 9 1 1 0", 4, 3, "-XYZ") + VERTICES
		+ '<polygons material="S0" count="2"><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2</p><p>2 1 0</p></polygons>',
		"Z_UP", f'<translate>0 0 3</translate><rotate sid="r">0 0 2 90</rotate><scale>2 2 2</scale><node id="child">'
		f'<instance_geometry url="#g">{BIND}</instance_geometry></node><node><translate>5 0 0</translate>'
		'<instance_node url="#child"/></node>'),
		"mtllib twin.mtl\nv 0 3 0\nv 0 3 -2\nv -2 3 -2\nv 0 3 -10\nv 0 3 -12\nv -2 3 -12\nusemtl red\n"
		"f 1 2 3\nf 3 2 1\nf 4 5 6\nf 6 5 4\n"),
	# A picture: the t of COLLADA goes up, as an OBJ's vt.
	"textured": (dae(POINTS + COORDS + VERTICES + TEXTURED), "mtllib twin.mtl\nv 10 0 0\nv 18 0 0\nv 18 8 0\nv 10 8 0\nvt 0 0\nvt 1 0\n"
		"vt 1 1\nvt 0 1\nusemtl m-tex\nf 1/1 2/2 3/3 4/4\n"),
}

NETWORK = ("//127.0.0.1/none/a.png", "\\\\127.0.0.1\\none\\a.png", "/\\127.0.0.1/none/a.png", "%2F%2f127.0.0.1/none/a.png",
	"%5C%5C127.0.0.1%5Cnone%5Ca.png", "\\\\.\\none", "\\??\\none", "file:////127.0.0.1/none/a.png", "file:///%2F127.0.0.1/none/a.png")
ENTITY = '\n<!DOCTYPE COLLADA [<!ENTITY secret SYSTEM "file:///etc/passwd">]>'
DAE_REFUSED = {
	"strips": (dae(PLAIN.replace("triangles", "tristrips")), "<tristrips>"),
	"lines": (dae(PLAIN + '<lines count="1"/>'), "<lines>"),
	"pentagon": (dae(POINTS + VERTICES + '<polylist count="1"><input semantic="VERTEX" source="#v" offset="0"/><vcount>5</vcount>'
		"<p>0 1 2 3 4</p></polylist>"), "three or four corners"),
	"index": (dae(PLAIN.replace("3 1</p>", "7 1</p>")), "<p>"),
	"negative": (dae(PLAIN.replace("3 1</p>", "-1 1</p>")), "<p>"),
	"short": (dae(PLAIN.replace(" 3 1</p>", "</p>")), "<p>"),
	"long": (dae(PLAIN.replace("3 1</p>", "3 1 3 1</p>")), "<p>"),
	"count": (dae(PLAIN.replace('material="S0" count="2"', 'material="S0" count="3"')), "<p>"),
	"source": (dae(PLAIN.replace('semantic="NORMAL" source="#n1"', 'semantic="NORMAL" source="#zz"')), "#zz"),
	"controller": (dae(PLAIN, node='<instance_controller url="#c"/>'), "<instance_controller>"),
	"skew": (dae(PLAIN, node='<skew>1 0 0 0 1 0 0</skew><instance_geometry url="#g"/>'), "<skew>"),
	"unbound": (dae(PLAIN, node='<instance_geometry url="#g"/>'), "S0"),
	"spline": (dae(PLAIN).replace("<mesh>", "<spline>").replace("</mesh>", "</spline>"), "<spline>"),
	"number": (dae(PLAIN.replace("0 0 0  8 0 0", "0 0 0  8 x 0")), "<float_array>"),
	"infinite": (dae(PLAIN.replace("0 0 0  8 0 0", "0 0 0  1e999 0 0")), "<float_array>"),
	"accessor": (dae(PLAIN.replace('count="5" stride="3"', 'count="6" stride="3"')), "<accessor>"),
	"mixed": (dae(PLAIN + '<triangles count="1"><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2</p></triangles>'), "NORMAL"),
	"root": ("<svg/>", "<svg>"),
	"empty": (dae(POINTS + VERTICES), "no triangles"),
	"scene": (dae(PLAIN).replace('url="#s"', 'url="#t"'), "#t"),
	"outside": (dae(PLAIN).replace('url="#s"', 'url="other.dae#s"'), "other.dae#s"),
	"loop": (dae(PLAIN, node='<instance_node url="#n"/>'), "<instance_node>"),
	"element": (dae(PLAIN.replace("<vertices", "<widget/><vertices")), "<widget>"),
	"color": (dae(PLAIN).replace("1 0.5 0 1</color>", "2 0.5 0 1</color>"), "<color>"),
	"axis": (dae(PLAIN, "W_UP"), "<up_axis>"),
	"effect": (dae(PLAIN).replace('url="#e-red"', 'url="#e-blue"'), "#e-blue"),
	"unclosed": (dae(PLAIN).replace("</COLLADA>", ""), "line"),
	# A <vcount> is a polylist's: shorter than the faces, it was read past its end (#1047's review).
	"count of a triangles": (dae(PLAIN.replace("<p>0 0 1", "<vcount>3</vcount><p>0 0 1")), "<vcount>"),
	"count of a polygons": (dae(POINTS + VERTICES + '<polygons count="2"><input semantic="VERTEX" source="#v" offset="0"/><vcount>3</vcount>'
		"<p>0 1 2</p><p>2 1 0</p></polygons>"), "<vcount>"),
	"count of a polylist": (dae(POINTS + VERTICES + '<polylist count="2"><input semantic="VERTEX" source="#v" offset="0"/><vcount>3</vcount>'
		"<p>0 1 2 2 1 0</p></polylist>"), "<vcount>"),
	# Forty nodes, each drawing the next twice: no loop, and 2 to the 40 to go through.
	"tree": (dae(PLAIN, node="".join(f'<node id="t{i}">' + f'<instance_node url="#t{i + 1}"/>' * 2 + "</node>" for i in range(40))
		+ f'<node id="t40"><instance_geometry url="#g">{BIND}</instance_geometry></node>'), "more nodes"),
	# A network share's path and a device's, plain, after file:// and with their separators in %XX.
	**{f"path {i}": (dae(PLAIN + COORDS + TEXTURED).replace("dae%2Dskin.png", path), "<init_from>") for i, path in enumerate(NETWORK)},
	# An entity isn't replaced, and what it names isn't read.
	"document type": (dae(PLAIN, head=ENTITY), "line 2"),
	"entity": (dae(PLAIN).replace("a &amp; b", "&secret;"), "line 3"),
}


def _same(tmp, a, b):
	"""Whether two conversions gave the same C and header, the source's name and the symbol's aside."""
	def lines(name, ext):
		text = _text(tmp, name + ext).replace(name.upper(), "NAME").replace(name, "name")
		return [line for line in text.splitlines() if not line.startswith("/* Generated by satasset from ")]
	return all(lines(a, ext) == lines(b, ext) for ext in (".c", ".h"))


def _dae_checks(run, tmp, fails):
	import satasset_test
	satasset_test.write_png(os.path.join(tmp, "dae-skin.png"), [[(x * 30, y * 30, 90, 255) for x in range(8)] for y in range(8)])
	_put(tmp, "twin.mtl", MTL)
	for name, (model, obj) in DAE_TWINS.items():
		_put(tmp, f"dae_{name}.dae", model)
		_put(tmp, f"obj_{name}.obj", obj)
		results = [run("mesh", f"{kind}_{name}.{kind}", f"{kind}_{name}.c", f"{kind}_{name}.h", f"{kind}_{name}", "--optimize", "pair")
			for kind in ("dae", "obj")]
		if any(r.returncode for r in results):
			fails.append(f"the COLLADA model {name}: {[r.stderr.strip() for r in results]}")
		elif not _same(tmp, f"dae_{name}", f"obj_{name}"):
			fails.append(f"the COLLADA model {name} isn't its OBJ's mesh")
	# The control of the twins: another model's is seen.
	if os.path.exists(os.path.join(tmp, "dae_matrix.c")) and _same(tmp, "dae_matrix", "obj_nodes"):
		fails.append("the COLLADA twins: the control, another model's OBJ, wasn't seen")
	for name, (model, says) in DAE_REFUSED.items():
		_put(tmp, f"bad_{name}.dae", model)
		r = run("mesh", f"bad_{name}.dae", "bad.c", "bad.h", "bad")
		if r.returncode != 1 or says not in r.stderr or f"bad_{name}.dae" not in r.stderr:
			fails.append(f"the COLLADA model with a bad {name}: exit {r.returncode}, {r.stderr.strip()!r}, 1 and {says} expected")


# --- Frames

def _walk(run, tmp, symbol, *options):
	frames = [arg for f in range(1, WALK_FRAMES) for arg in ("--frame", f"walk_{f}.dae")]
	return run("mesh", "walk_0.dae", f"{symbol}.c", f"{symbol}.h", symbol, *frames, *options)


def _matched(tmp, animated, polygons, still, tolerance):
	"""Each face's of the still model of the first frame, and by how many corners it is turned: with other points joined
	the two are in another order."""
	c = _text(tmp, still + ".c")
	points = _array(c, f"{still}_points", 3)
	left = list(enumerate(_polygons(c, still)))
	matched = []
	for face in polygons:
		own = [animated.points[0][i] for i in face]

		def turn_of(other):
			for turn in range(4):
				if all(abs(x - y) <= tolerance for k in range(4) for x, y in zip(own[k], points[other[(k + turn) % 4]])):
					return turn
			return None
		found = next(((n, q, turn_of(other)) for n, (q, other) in enumerate(left) if turn_of(other) is not None), None)
		if found is None:
			return None
		left.pop(found[0])
		matched.append(found[1:])
	return matched if not left else None


def _against_stills(tmp, animated, polygons, matched, stills, tolerance, turned):
	"""What of each frame isn't the still model's, corner by corner: its points past tolerance steps of fix16, its normals
	past turned."""
	wrong = []
	for f, still in enumerate(stills):
		c = _text(tmp, still + ".c")
		own = {name: _array(c, f"{still}_{name}", 3) for name in ("points", "normals", "polygon_normals")}
		faces = _polygons(c, still)
		apart = {"points": 0, "normals": 0, "faces": 0}
		for p, (a, (q, turn)) in enumerate(zip(polygons, matched)):
			for k, i in enumerate(a):
				j = faces[q][(k + turn) % 4]
				apart["points"] = max(apart["points"], *(abs(x - y) for x, y in zip(animated.points[f][i], own["points"][j])))
				if animated.normals:
					apart["normals"] = max(apart["normals"], *(abs(x - y) for x, y in zip(animated.normals[f][i], own["normals"][j])))
			if animated.faces:
				apart["faces"] = max(apart["faces"], *(abs(x - y) for x, y in zip(animated.faces[f][p], own["polygon_normals"][q])))
		if apart["points"] > tolerance or apart["normals"] > turned or apart["faces"] > turned:
			wrong.append(f"frame {f} is off its still model by {apart}, {tolerance} and {turned} steps at most expected")
	return wrong


def _frames_checks(run, tmp, fails):
	for name in [f"walk_{f}.dae" for f in range(WALK_FRAMES)] + ["visor.png"]:
		shutil.copy(os.path.join(WALKER, name), tmp)
	stills = [f"still_{f}" for f in range(WALK_FRAMES)]
	for f, still in enumerate(stills):
		r = run("mesh", f"walk_{f}.dae", f"{still}.c", f"{still}.h", still)
		if r.returncode:
			fails.append(f"walk_{f}.dae: exit {r.returncode}: {r.stderr.strip()}")
			return
	for symbol, options, size, normals in (("walk16", (), 2, "all"), ("walk8", ("--frame-bits", "8"), 1, "all"),
			("walkfaces", ("--frame-bits", "8", "--frame-normals", "faces"), 1, "faces"),
			("walkpoints", ("--frame-normals", "points"), 2, "points"), ("walknone", ("--frame-normals", "none"), 2, "none")):
		r = _walk(run, tmp, symbol, *options)
		if r.returncode:
			fails.append(f"{symbol}: exit {r.returncode}: {r.stderr.strip()}")
			continue
		c, h = _text(tmp, symbol + ".c"), _text(tmp, symbol + ".h")
		animated = Animated(c, h, symbol)
		polygons = _polygons(c, symbol)
		said = re.search(r"(\d+) frames of (\d+) points, (\d+) before .*?: (\d+) bytes a frame", r.stdout)
		off = re.search(r"comes back (\S+) at most", r.stdout)
		if not said or not off:
			fails.append(f"{symbol}: the bytes a frame aren't in {r.stdout!r}")
			continue
		tolerance = round(float(off[1]) * 65536)
		if size == 2 and tolerance:
			fails.append(f"{symbol}: 16 bits hold the model's grid and come back {tolerance} steps off")
		matched = _matched(tmp, animated, polygons, stills[0], tolerance)
		if not matched:
			fails.append(f"{symbol}: its first frame's faces aren't the still model's")
			continue
		turned = NORMAL_STEP[size] // 2
		wrong = _against_stills(tmp, animated, polygons, matched, stills, tolerance, turned)
		fails.extend(f"{symbol}: {w}" for w in wrong)
		# The control: the frames against the stills of the ones after.
		if not _against_stills(tmp, animated, polygons, matched, stills[1:] + stills[:1], tolerance, turned):
			fails.append(f"{symbol}: the control, each frame against the next one's file, wasn't seen")
		# With no normals of the points a box's eight corners are eight points; with them, three each.
		points = 96 if normals in ("faces", "none") else 288
		parts = [animated.points_count] + [animated.points_count] * bool(animated.normals) + [len(polygons)] * bool(animated.faces)
		want = {"all": 3, "points": 2, "faces": 2, "none": 1}[normals]
		if animated.points_count != points or len(parts) != want or animated.vectors != sum(parts):
			fails.append(f"{symbol}: {animated.points_count} points, {points} expected, {animated.vectors} vectors, parts {parts}")
		if [int(n) for n in said.groups()] != [WALK_FRAMES, points, 288, sum(parts) * 3 * size + 16]:
			fails.append(f"{symbol}: it says {said[0]!r}")
		for f, (x, y, z, radius) in enumerate(animated.bounds):
			far = max(math.dist((x, y, z), p) for p in animated.points[f])
			if far > radius or radius > far * 1.2 + 4:
				fails.append(f"{symbol}: frame {f}'s sphere is {radius}, and its farthest point {far:.0f} away")
	_disc_check(run, tmp, fails)


def _disc_check(run, tmp, fails):
	"""--disc: the frames' numbers, high byte first, where the header says."""
	for symbol, size, options in (("walk16", 2, ()), ("walk8", 1, ("--frame-bits", "8"))):
		frames = [arg for f in range(1, WALK_FRAMES) for arg in ("--frame", f"walk_{f}.dae")]
		r = run("--disc", "mesh", "walk_0.dae", "walk.bin", "walkd.h", symbol, *frames, *options)
		if r.returncode:
			fails.append(f"--disc {symbol}: exit {r.returncode}: {r.stderr.strip()}")
			continue
		with open(os.path.join(tmp, "walk.bin"), "rb") as f:
			data = f.read()
		h, c = _text(tmp, "walkd.h"), _text(tmp, symbol + ".c")
		for name in ("points", "normals", "polygon_normals"):
			numbers = [n for v in _array(c, f"{symbol}_frame_{name}", 3) for n in v]
			want = struct.pack(f">{len(numbers)}{'bh'[size - 1]}", *numbers)
			offset = int(re.search(rf"_FRAME_{name.upper()}_OFFSET (\d+)", h)[1])
			if data[offset:offset + len(want)] != want or f"_FRAME_{name.upper()}_SIZE {len(want)}\n" not in h:
				fails.append(f"--disc {symbol}: {name} at {offset} aren't the C file's")
		if f"static inline mesh_frames_t {symbol}(const void *file)" not in h:
			fails.append(f"--disc {symbol}: no function gives the model")


def _refused_checks(run, tmp, fails):
	good = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nmtllib f.mtl\nusemtl a\nf 1 2 3\nf 1 3 4\n"
	_put(tmp, "f.mtl", "newmtl a\nKd 1 0 0\nnewmtl b\nKd 0 1 0\n")
	_put(tmp, "f0.obj", good)
	_put(tmp, "f1.obj", good.replace("v 1 1 0", "v 1 2 0"))
	r = run("mesh", "f0.obj", "f.c", "f.h", "f", "--frame", "f1.obj")
	if r.returncode:
		fails.append(f"two OBJ frames: exit {r.returncode}: {r.stderr.strip()}")
	bad = {
		"another triangle": good.replace("f 1 3 4", "f 1 2 4"), "a face more": good + "f 1 2 4\n",
		"another number of corners": good.replace("f 1 3 4", "f 1 2 3 4"), "another material": good.replace("f 1 3 4", "usemtl b\nf 1 3 4"),
		"normals": good.replace("f 1 2 3\nf 1 3 4", "vn 0 0 1\nf 1//1 2//1 3//1\nf 1//1 3//1 4//1"),
	}
	for what, text in bad.items():
		_put(tmp, "f2.obj", text)
		# The first file that differs is the one named, not the one after.
		r = run("mesh", "f0.obj", "f.c", "f.h", "f", "--frame", "f1.obj", "--frame", "f2.obj", "--frame", "f2.obj")
		if r.returncode != 1 or "f2.obj: " not in r.stderr or "f0.obj" not in r.stderr:
			fails.append(f"a frame with {what}: exit {r.returncode}, {r.stderr.strip()!r}, 1 and f2.obj's name expected")
	# Materials of one name, with a picture in one file and none in the other, whose faces have no coordinates.
	import satasset_test
	satasset_test.write_png(os.path.join(tmp, "one.png"), [[(200, 90, 60, 255)] * 8 for _ in range(8)])
	_put(tmp, "with.mtl", "newmtl a\nmap_Kd one.png\n")
	with_uv = good.replace("f.mtl", "with.mtl").replace("f 1 2 3\nf 1 3 4",
		"vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nf 1/1 2/2 3/3\nf 1/1 3/3 4/4")
	_put(tmp, "uv0.obj", with_uv)
	_put(tmp, "uv1.obj", with_uv.replace("v 1 1 0", "v 1 1 1").replace("v 0 1 0", "v 0 1 1"))
	r = run("mesh", "uv0.obj", "f.c", "f.h", "f", "--frame", "uv1.obj")
	if r.returncode:
		fails.append(f"two OBJ frames with a picture: exit {r.returncode}: {r.stderr.strip()}")
	for first, other in (("uv0.obj", "f1.obj"), ("f0.obj", "uv1.obj")):
		r = run("mesh", first, "f.c", "f.h", "f", "--frame", other)
		if r.returncode != 1 or f"{other}: face 1 " not in r.stderr or "picture" not in r.stderr:
			fails.append(f"{first} and a frame {other}, one with a picture: exit {r.returncode}, {r.stderr.strip()!r}, 1, the frame and "
				"its face expected")
	_put(tmp, "lamps.txt", "ambient 0.5 0.5 0.5\n")
	frame = ("--frame", "f1.obj")
	for args, says in ((("--frame-bits", "8"), "--frame-bits"), (("--frame-normals", "none"), "--frame-normals"),
			((*frame, "--frame-bits", "12"), "8 or 16"), ((*frame, "--frame-normals", "some"), "all, points, faces or none"),
			((*frame, "--lamps", "lamps.txt"), "--lamps"), ((*frame, "--level-faces", "1"), "--level-faces"),
			(("--animation", "walk"), "glTF"), ((*frame, "--animation-frames", "4"), "--animation-frames"),
			((*frame, "--frame"), "--frame")):
		r = run("mesh", "f0.obj", "f.c", "f.h", "f", *args)
		if r.returncode != 2 or says not in r.stderr:
			fails.append(f"mesh {' '.join(args)}: exit {r.returncode}, {r.stderr.strip()!r}, 2 and {says} expected")


# --- A glTF's animations

FLOAT = 5126
UNSIGNED_BYTE = 5121
SQUARE = ((0, 0, 0), (4, 0, 0), (4, 4, 0), (0, 4, 0))


class Buffer:
	def __init__(self):
		self.data = b""
		self.views = []
		self.accessors = []

	def view(self, data):
		self.data += b"\0" * (-len(self.data) % 4)
		self.views.append({"buffer": 0, "byteOffset": len(self.data), "byteLength": len(data)})
		self.data += data
		return len(self.views) - 1

	def add(self, vectors, kind, **more):
		numbers = [x for v in vectors for x in (v if isinstance(v, (tuple, list)) else (v,))]
		self.accessors.append({"bufferView": self.view(struct.pack(f"<{len(numbers)}f", *numbers)), "componentType": FLOAT,
			"count": len(vectors), "type": kind, **more})
		return len(self.accessors) - 1


def _gltf(node, mesh, buffer, channels, samplers, name="move"):
	indices = buffer.view(bytes((0, 1, 2, 0, 2, 3)))
	buffer.accessors.append({"bufferView": indices, "componentType": UNSIGNED_BYTE, "count": 6, "type": "SCALAR"})
	mesh["primitives"][0]["indices"] = len(buffer.accessors) - 1
	return json.dumps({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [node], "meshes": [mesh],
		"animations": [{"name": "still", "channels": [], "samplers": []}, {"name": name, "channels": channels, "samplers": samplers}],
		"accessors": buffer.accessors, "bufferViews": buffer.views, "buffers": [{"byteLength": len(buffer.data),
			"uri": "data:application/octet-stream;base64," + base64.b64encode(buffer.data).decode()}]})


def _node_model():
	"""The square moved in a line in one second and turned a half turn round z in the next, and its places at a time."""
	b = Buffer()
	position = b.add(SQUARE, "VEC3")
	half = math.sqrt(0.5)
	channels = [{"sampler": 0, "target": {"node": 0, "path": "translation"}}, {"sampler": 1, "target": {"node": 0, "path": "rotation"}},
		{"sampler": 2, "target": {"node": 0, "path": "scale"}}]
	samplers = [{"input": b.add((0.0, 1.0), "SCALAR", min=[0], max=[1]), "output": b.add(((0, 0, 0), (8, 0, 2)), "VEC3")},
		{"input": b.add((1.0, 2.0), "SCALAR", min=[1], max=[2]), "output": b.add(((0, 0, 0, 1), (0, 0, half, half)), "VEC4"),
			"interpolation": "LINEAR"},
		{"input": b.add((0.0, 1.5), "SCALAR", min=[0], max=[1.5]), "output": b.add(((1, 1, 1), (2, 2, 2)), "VEC3"),
			"interpolation": "STEP"}]

	def at(t):
		move, turn, size = min(t, 1.0), math.radians(90 * min(max(t - 1.0, 0.0), 1.0)), 2 if t >= 1.5 else 1
		c, s = math.cos(turn), math.sin(turn)
		return [((x * c - y * s) * size + 8 * move, (x * s + y * c) * size, z * size + 2 * move) for x, y, z in SQUARE]
	return _gltf({"mesh": 0}, {"primitives": [{"attributes": {"POSITION": position}}]}, b, channels, samplers), at


def _morph_model(sparse):
	"""The square whose third corner goes up by a target and comes back, the target whole or sparse."""
	b = Buffer()
	position = b.add(SQUARE, "VEC3")
	target = b.add(((0, 0, 0), (0, 0, 0), (0, 6, 3), (0, 0, 0)), "VEC3")
	if sparse:
		indices, values = b.view(bytes((2,))), b.view(struct.pack("<3f", 0, 6, 3))
		b.accessors[target] = {"componentType": FLOAT, "count": 4, "type": "VEC3", "sparse": {"count": 1,
			"indices": {"bufferView": indices, "componentType": UNSIGNED_BYTE}, "values": {"bufferView": values}}}
	channels = [{"sampler": 0, "target": {"node": 0, "path": "weights"}}]
	samplers = [{"input": b.add((0.0, 0.5, 1.0), "SCALAR", min=[0], max=[1]), "output": b.add((0.0, 1.0, 0.0), "SCALAR")}]

	def at(t):
		w = 1.0 - abs(t - 0.5) * 2
		return [(x, y + 6 * w * (i == 2), z + 3 * w * (i == 2)) for i, (x, y, z) in enumerate(SQUARE)]
	return _gltf({"mesh": 0}, {"primitives": [{"attributes": {"POSITION": position}, "targets": [{"POSITION": target}]}]}, b, channels,
		samplers), at


def _animation_checks(run, tmp, fails):
	morph, sparse = _morph_model(False), _morph_model(True)
	for name, (model, at), times, options in (("node", _node_model(), (0.0, 1.0, 1.5, 2.0), ()),
			("nodefive", _node_model(), (0.0, 0.5, 1.0, 1.5, 2.0), ("--animation-frames", "5")),
			("morph", morph, (0.0, 0.5, 1.0), ()), ("morphfive", morph, (0.0, 0.25, 0.5, 0.75, 1.0), ("--animation-frames", "5")),
			("sparse", sparse, (0.0, 0.5, 1.0), ()), ("one", morph, (0.0,), ("--animation-frames", "1"))):
		_put(tmp, f"{name}.gltf", model)
		r = run("mesh", f"{name}.gltf", f"{name}.c", f"{name}.h", name, "--animation", "move", "--optimize", "none", *options)
		if r.returncode:
			fails.append(f"the glTF animation {name}: exit {r.returncode}: {r.stderr.strip()}")
			continue
		animated = Animated(_text(tmp, f"{name}.c"), _text(tmp, f"{name}.h"), name)

		def wrong(shift):
			if animated.count != len(times):
				return f"{animated.count} frames, {len(times)} expected"
			for f in range(animated.count):
				for got, want in zip(animated.points[f], at(times[(f + shift) % len(times)])):
					# A step of 16 bits over the 20 units it moves is under 2^-11, and the file's floats are close to the sine.
					if max(abs(g / 65536 - w) for g, w in zip(got, want)) > 0.001:
						return f"frame {f} has a point at {[g / 65536 for g in got]}, {want} expected"
			return None
		if wrong(0):
			fails.append(f"the glTF animation {name}: {wrong(0)}")
		if len(times) > 1 and not wrong(1):
			fails.append(f"the glTF animation {name}: the control, each frame at the next one's time, wasn't seen")
	# An accessor with no bufferView of as many elements as an int counts, and a buffer and a picture on a network share.
	_put(tmp, "zeros.gltf", morph[0])
	many = json.loads(sparse[0])
	for accessor in many["accessors"]:
		if "sparse" in accessor:
			accessor["count"] = 1 << 30
	_put(tmp, "many.gltf", json.dumps(many))
	refused = [("many.gltf", "accessor 1: 1073741824 elements")]
	for i, path in enumerate(NETWORK[:7]):
		share = json.loads(morph[0])
		share["buffers"][0]["uri"] = path
		_put(tmp, f"share{i}.gltf", json.dumps(share))
		refused.append((f"share{i}.gltf", "buffer 0: it names a network share"))
		picture = json.loads(morph[0])
		picture |= {"images": [{"uri": path}], "textures": [{"source": 0}],
			"materials": [{"name": "skin", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}]}
		picture["meshes"][0]["primitives"][0]["material"] = 0
		_put(tmp, f"picture{i}.gltf", json.dumps(picture))
		refused.append((f"picture{i}.gltf", "network share"))
	for name, says in refused:
		r = run("mesh", name, "x.c", "x.h", "x")
		if name not in r.stderr + r.stdout or says not in r.stderr + r.stdout:
			fails.append(f"{name}: exit {r.returncode}, {r.stderr.strip()!r}, {says!r} expected")
	for name, says in (("run", "run"), ("still", "still")):
		r = run("mesh", "node.gltf", "x.c", "x.h", "x", "--animation", name)
		if r.returncode != 1 or "node.gltf" not in r.stderr or says not in r.stderr:
			fails.append(f"--animation {name}: exit {r.returncode}, {r.stderr.strip()!r}, 1 and the name expected")


# --- A glTF's node that turns, widens and mirrors a model with normals

SLOPE = ((0.6, 0.0, 0.8), (0.0, 0.6, 0.8), (-0.6, 0.0, 0.8), (0.0, -0.8, 0.6))


def _placed_model(node, points, normals, mirrored=False):
	b = Buffer()
	model = json.loads(_gltf(node, {"primitives": [{"attributes": {"POSITION": b.add(points, "VEC3"), "NORMAL": b.add(normals, "VEC3")}}]},
		b, [], []))
	if mirrored:
		indices = b.view(bytes((0, 2, 1, 0, 3, 2)))
		model["bufferViews"] = b.views
		model["accessors"][model["meshes"][0]["primitives"][0]["indices"]]["bufferView"] = indices
		model["buffers"] = [{"byteLength": len(b.data), "uri": "data:application/octet-stream;base64," + base64.b64encode(b.data).decode()}]
	return json.dumps(model)


def _far(tmp, one, other, symbol):
	"""The most two converted models have their points, normals and polygon normals apart by, in 65536ths; None when they have
	other faces."""
	a, b = _text(tmp, one), _text(tmp, other)
	if _polygons(a, symbol) != _polygons(b, symbol):
		return None
	most = 0
	for name in ("points", "normals", "polygon_normals"):
		x, y = (_array(t, f"{symbol}_{name}", 3) for t in (a, b))
		if len(x) != len(y):
			return None
		most = max([most] + [abs(p - q) for v, w in zip(x, y) for p, q in zip(v, w)])
	return most


def _placed_checks(run, tmp, fails):
	c, s = math.cos(math.radians(50)), math.sin(math.radians(50))
	half = math.radians(25)
	quaternion = [0.0, math.sin(half), 0.0, math.cos(half)]
	turn = lambda v: (v[0] * c + v[2] * s, v[1], -v[0] * s + v[2] * c)
	for name, node, point, normal, mirrored in (
			("turned", {"rotation": quaternion}, turn, turn, False),
			("wide", {"rotation": quaternion, "scale": [3, 1, 2]}, lambda v: turn((v[0] * 3, v[1], v[2] * 2)),
				lambda v: turn((v[0] / 3, v[1], v[2] / 2)), False),
			("mirrored", {"scale": [-1, 1, 1]}, lambda v: (-v[0], v[1], v[2]), lambda v: (-v[0], v[1], v[2]), True)):
		_put(tmp, "placed.gltf", _placed_model({"mesh": 0, **node}, SQUARE, SLOPE))
		_put(tmp, "baked.gltf", _placed_model({"mesh": 0}, [point(v) for v in SQUARE], [normal(v) for v in SLOPE], mirrored))
		# The control's normals stay as they were before the node
		_put(tmp, "still.gltf", _placed_model({"mesh": 0}, [point(v) for v in SQUARE], SLOPE, mirrored))
		runs = [run("mesh", f"{f}.gltf", f"{f}.c", f"{f}.h", "m", "--optimize", "none") for f in ("placed", "baked", "still")]
		if any(r.returncode for r in runs):
			fails.append(f"a {name} node: {[r.stderr.strip() for r in runs]}")
			continue
		far, control = _far(tmp, "placed.c", "baked.c", "m"), _far(tmp, "still.c", "baked.c", "m")
		if far is None or far > 2:
			fails.append(f"a {name} node: {far} 65536ths from the same model with its points and normals placed, 2 at most expected")
		if control is not None and control <= 2:
			fails.append(f"a {name} node: the control, its normals as they were, wasn't seen")


def check(run, tmp):
	"""satasset_mesh.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	fails = []
	_dae_checks(run, tmp, fails)
	_frames_checks(run, tmp, fails)
	_refused_checks(run, tmp, fails)
	_animation_checks(run, tmp, fails)
	_placed_checks(run, tmp, fails)
	return fails


def main():
	satasset = os.path.abspath(sys.argv[1])
	with tempfile.TemporaryDirectory(prefix="satasset-frames-") as tmp:
		fails = check(lambda *args: subprocess.run([satasset, *args], cwd=tmp, capture_output=True, text=True), tmp)
	print("\n".join(f"FAIL {f}" for f in fails) or "satasset_mesh_frames: all checks pass")
	return bool(fails)


if __name__ == "__main__":
	sys.exit(main())
