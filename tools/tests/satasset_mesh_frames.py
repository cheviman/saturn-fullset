"""
Name:         satasset_mesh_frames.py
Description:  The test of satasset's models animated by their points and of its COLLADA input (#1047), which
              satasset_mesh.py runs: a COLLADA model against its OBJ twin and every one the reader refuses; the walker
              sample's eight files as one model against each file converted by itself; a glTF's animation of a node, of
              a morph target and of a sparse one against their points worked out here; an arm animated by its bones (#1084), and the same arm as COLLADA (#1088), for satasset's mesh
              and bones
              against itself baked to a file a frame here; a COLLADA's mirrored nodes against the glTF's (#1214); the frames, the options and the numbers refused.
Version:      0.3.1
Created:      26-12-2026
Modified:     29-12-2026 (0.3.1: a COLLADA node that mirrors, #1214)
              29-12-2026 (0.3.0: a COLLADA animated by its bones, #1088)
              27-12-2026 (0.2.0: a glTF animated by its bones, #1084)
              27-12-2026 (0.1.2: a node that turns, widens or mirrors a model with normals, #141)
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
		# A model with no normals has none for its points, and both must have none
		if x is None and y is None:
			continue
		if x is None or y is None or len(x) != len(y):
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


# --- A COLLADA node that mirrors (#1214)

# Off the planes through the origin, so that each axis mirrored moves it
MIRROR_SQUARE = ((0, 0, 2), (8, 0, 2), (8, 8, 2), (0, 8, 2))
_SLOPED = (_source("p", " ".join(f"{x} {y} {z}" for x, y, z in MIRROR_SQUARE), 3, 4, "XYZ")
	+ _source("n1", " ".join(f"{x} {y} {z}" for x, y, z in SLOPE), 3, 4, "XYZ") + VERTICES)
_BOTH = '<input semantic="VERTEX" source="#v" offset="0"/><input semantic="NORMAL" source="#n1" offset="1"/>'
# The same square as two triangles, as a face of four corners, and with no normals: the front is then the order's alone
MIRROR_GEOMETRIES = {
	"triangles": _SLOPED + f'<triangles material="S0" count="2">{_BOTH}<p>0 0 1 1 2 2  0 0 2 2 3 3</p></triangles>',
	"quad": _SLOPED + f'<polylist material="S0" count="1">{_BOTH}<vcount>4</vcount><p>0 0 1 1 2 2 3 3</p></polylist>',
	"plain": _SLOPED + '<triangles material="S0" count="2"><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2  0 2 3</p></triangles>',
}
# Each node's scale, the parent's first: the axes mirrored, alone and in a chain
MIRRORS = {
	"none": ((1, 1, 1),),
	"one axis": ((-1, 1, 1),),
	"two axes": ((-1, -1, 1),),
	"three axes": ((-1, -1, -1),),
	"the z axis": ((1, 1, -1),),
	"two in a chain": ((-1, 1, 1), (1, -1, 1)),
	"three in a chain": ((-1, 1, 1), (1, -1, 1), (1, 1, -1)),
}


def _mirrored_gltf(scales, normals, channels=False):
	b = Buffer()
	attributes = {"POSITION": b.add(MIRROR_SQUARE, "VEC3")}
	if normals:
		attributes["NORMAL"] = b.add(SLOPE, "VEC3")
	moved, samplers = [], []
	if channels:
		moved = [{"sampler": 0, "target": {"node": 0, "path": "translation"}}]
		samplers = [{"input": b.add((0.0, 1.0), "SCALAR", min=[0], max=[1]), "output": b.add(((0, 0, 0), (8, 0, 2)), "VEC3")}]
	model = json.loads(_gltf({}, {"primitives": [{"attributes": attributes}]}, b, moved, samplers))
	model["nodes"] = [{"scale": list(s), "children": [i + 1]} for i, s in enumerate(scales)]
	del model["nodes"][-1]["children"]
	model["nodes"][-1]["mesh"] = 0
	return json.dumps(model)


def _mirrored_dae(scales, geometry, matrix=False, channels=False):
	def scale(s):
		if matrix:
			return f"<matrix>{s[0]} 0 0 0 0 {s[1]} 0 0 0 0 {s[2]} 0 0 0 0 1</matrix>"
		return f"<scale>{s[0]} {s[1]} {s[2]}</scale>"
	node = f'<instance_geometry url="#g">{BIND}</instance_geometry>'
	for s in reversed(scales[1:]):
		node = f"<node>{scale(s)}{node}</node>"
	node = scale(scales[0]) + node
	if not channels:
		return dae(geometry, node=node)
	animation = _animation([_channel("t", "n/move", (0.0, 1.0), (0, 0, 0, 8, 0, 2), 3)], "move")
	model = dae(geometry, node='<translate sid="move">0 0 0</translate>' + node)
	return model.replace("<library_images>", f"<library_animations>{animation}</library_animations><library_images>")


def _mirror_checks(run, tmp, fails):
	import satasset_test
	satasset_test.write_png(os.path.join(tmp, "dae-skin.png"), [[(x * 30, y * 30, 90, 255) for x in range(8)] for y in range(8)])

	def made(name, model, *options):
		_put(tmp, name, model)
		symbol = name.split(".")[1]
		r = run("mesh", name, f"m{symbol}.c", f"m{symbol}.h", "m", "--optimize", "pair", *options)
		if r.returncode:
			fails.append(f"a mirrored node, {name}: exit {r.returncode}: {r.stderr.strip()}")
		return not r.returncode

	for case, scales in MIRRORS.items():
		# The file's front is +z: a normal goes by the inverse transpose, so it ends on the side the z axes' mirrors leave it
		front = 65536 * math.prod(s[2] for s in scales)
		for kind, geometry in MIRROR_GEOMETRIES.items():
			for matrix in (False, True):
				what = f"{case} mirrored, {kind}{', a matrix' if matrix else ''}"
				if not (made("mirror.dae.dae", _mirrored_dae(scales, geometry, matrix))
						and made("mirror.gltf.gltf", _mirrored_gltf(scales, kind != "plain"))):
					continue
				faces = _array(_text(tmp, "mdae.c"), "m_polygon_normals", 3)
				if len(faces) != 1 or max(abs(g - w) for g, w in zip(faces[0], (0, 0, front))) > 2:
					fails.append(f"a node with {what}: its face looks to {faces}, (0, 0, {front}) expected")
				far = _far(tmp, "mdae.c", "mgltf.c", "m")
				if far is None or far > 2:
					fails.append(f"a node with {what}: {far} 65536ths from the glTF's, 2 at most expected")
	# The same under an animation of the node: every frame's points, normals and faces
	for case in ("one axis", "two axes", "three axes", "two in a chain"):
		scales, options = MIRRORS[case], ("--animation", "move", "--animation-frames", "3")
		if not (made("mirror.dae.dae", _mirrored_dae(scales, MIRROR_GEOMETRIES["triangles"], channels=True), *options)
				and made("mirror.gltf.gltf", _mirrored_gltf(scales, True, channels=True), *options)):
			continue
		one, other = (Animated(_text(tmp, f"m{k}.c"), _text(tmp, f"m{k}.h"), "m") for k in ("dae", "gltf"))
		far = max(abs(p - q) for name in ("points", "normals", "faces") for x, y in zip(getattr(one, name), getattr(other, name))
			for v, w in zip(x, y) for p, q in zip(v, w))
		if one.count != 3 or other.count != 3 or far > 2 or _polygons(_text(tmp, "mdae.c"), "m") != _polygons(_text(tmp, "mgltf.c"), "m"):
			fails.append(f"an animated node with {case} mirrored: {far} 65536ths from the glTF's, 2 at most expected, or other faces")
	# A skin's node doesn't count: mirrored, it gives the same mesh, its faces not turned a second time
	held = '<node><translate>50 60 70</translate>'
	arm = _arm_dae()
	for name, model in (("skin", arm), ("held", arm.replace(held, held + "<scale>-1 1 1</scale>"))):
		_put(tmp, f"{name}.dae", model)
		r = run("mesh", f"{name}.dae", f"{name}.c", f"{name}.h", name, "--animation", "wave")
		if r.returncode:
			fails.append(f"a mirrored node holding a skin, {name}.dae: exit {r.returncode}: {r.stderr.strip()}")
			return
	if arm.count(held) != 1 or not _same(tmp, "skin", "held"):
		fails.append("a mirrored node holding a skin: not the mesh it gives with the node not mirrored")


# --- A glTF animated by its bones (#1084)

# An arm of a square section along y, its rings at these heights, on three joints: the shoulder, the elbow and the wrist.
RINGS = (0, 5, 10, 15, 20, 25)
JOINTS = (0, 10, 20)
# What each ring weighs on each joint
WEIGHTS = ((1, 0, 0), (0.75, 0.25, 0), (0.5, 0.5, 0), (0, 0.8, 0.2), (0, 0.4, 0.6), (0, 0, 1))
ARM = [(x, y, z) for y in RINGS for x, z in ((3, 3), (3, -2), (-3, -2), (-3, 3))]
ARM_NORMALS = [(x * 0.6, 0.0, z * 0.8) for _ in RINGS for x, z in ((1, 1), (1, -1), (-1, -1), (-1, 1))]
ARM_TRIANGLES = [t for r in range(len(RINGS) - 1) for k in range(4) for a, b in ((r * 4 + k, r * 4 + (k + 1) % 4),)
	for t in ((a, b, b + 4), (a, b + 4, a + 4))]
# The keys: each joint's turn in degrees, about its own axis, at 0, 1 and 2 seconds; the elbow's scale besides
KEYS = (0.0, 1.0, 2.0)
TURNS = (((0, 0, 1), (0, 40, -20)), ((1, 0, 0), (0, 70, 110)), ((0, 1, 0), (0, -60, 90)))
SCALES = ((1, 1, 1), (1, 1.5, 1), (2, 1, 0.5))
# Where the armature is, over the joints: it is in the arm's places, and the mesh's own node's place is not
ARMATURE = {"translation": [7, -4, 2], "rotation": [0, math.sin(0.35), 0, math.cos(0.35)], "scale": [1.5, 1.5, 1.5]}


def _times(a, b):
	return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def _turn(axis, angle):
	"""A turn by Rodrigues' formula, and not by the quaternion the reader makes its own from."""
	c, s = math.cos(angle), math.sin(angle)
	x, y, z = axis
	return [[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s, 0],
		[y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s, 0],
		[z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c), 0], [0, 0, 0, 1]]


def _move(x, y, z):
	return [[1, 0, 0, x], [0, 1, 0, y], [0, 0, 1, z], [0, 0, 0, 1]]


def _size(x, y, z):
	return [[x, 0, 0, 0], [0, y, 0, 0], [0, 0, z, 0], [0, 0, 0, 1]]


def _between(values, t):
	k = min(int(t), len(KEYS) - 2)
	return tuple(a + (b - a) * (t - k) for a, b in zip(values[k], values[k + 1]))


def _arm_at(t, weights=WEIGHTS, turns=None):
	"""The arm's points and normals at a time, worked out here; turns, each joint's angle, in place of the keys' own."""
	at = _times(_times(_move(*ARMATURE["translation"]), _turn((0, 1, 0), 0.7)), _size(1.5, 1.5, 1.5))
	places = []
	for j, (axis, angles) in enumerate(TURNS):
		angle = math.radians(turns[j] if turns else _between([(a,) for a in angles], t)[0])
		at = _times(_times(at, _move(0, JOINTS[j] - (JOINTS[j - 1] if j else 0), 0)), _turn(axis, angle))
		if j == 1:
			at = _times(at, _size(*_between(SCALES, t)))
		places.append(_times(at, _move(0, -JOINTS[j], 0)))
	# A ring's fourth weight is the bind shape's, which no joint moves (COLLADA's joint -1)
	places.append(_size(1, 1, 1))
	points, normals = [], []
	for i, (p, n) in enumerate(zip(ARM, ARM_NORMALS)):
		m = [[sum(w * places[j][r][c] for j, w in enumerate(weights[i // 4])) for c in range(4)] for r in range(3)]
		points.append(tuple(sum(m[r][c] * v for c, v in enumerate((*p, 1))) for r in range(3)))
		# The inverse transpose by its cofactors, the rows' cross products; its length is satasset's to take out
		cross = [[m[(r + 1) % 3][(c + 1) % 3] * m[(r + 2) % 3][(c + 2) % 3] - m[(r + 1) % 3][(c + 2) % 3] * m[(r + 2) % 3][(c + 1) % 3]
			for c in range(3)] for r in range(3)]
		normals.append(tuple(sum(cross[r][c] * n[c] for c in range(3)) for r in range(3)))
	return points, normals


def _document(b, nodes, primitive, **more):
	"""A model of one mesh, the scene's nodes the first two."""
	index = b.view(bytes(i for t in ARM_TRIANGLES for i in t))
	b.accessors.append({"bufferView": index, "componentType": UNSIGNED_BYTE, "count": len(ARM_TRIANGLES) * 3, "type": "SCALAR"})
	primitive["indices"] = len(b.accessors) - 1
	return {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": list(range(min(len(nodes), 2)))}], "nodes": nodes,
		"meshes": [{"primitives": [primitive]}], "accessors": b.accessors, "bufferViews": b.views, "buffers": [{"byteLength": len(b.data),
			"uri": "data:application/octet-stream;base64," + base64.b64encode(b.data).decode()}], **more}


def _arm_baked(t, weights=WEIGHTS):
	b = Buffer()
	points, normals = _arm_at(t, weights)
	return json.dumps(_document(b, [{"mesh": 0}], {"attributes": {"POSITION": b.add(points, "VEC3"), "NORMAL": b.add(normals, "VEC3")}}))


def _arm_skinned(small=False):
	"""The arm on its joints: joints of 8 bits and weights of floats; or, small, of 16 and 8, each vertex's in two sets."""
	b = Buffer()
	attributes = {"POSITION": b.add(ARM, "VEC3"), "NORMAL": b.add(ARM_NORMALS, "VEC3")}
	ring = [WEIGHTS[i // 4] for i in range(len(ARM))]

	def plain(form, vectors, component, **more):
		numbers = [x for v in vectors for x in v]
		b.accessors.append({"bufferView": b.view(struct.pack(f"<{len(numbers)}{form}", *numbers)), "componentType": component,
			"count": len(vectors), "type": "VEC4", **more})
		return len(b.accessors) - 1
	if small:
		attributes |= {"JOINTS_0": plain("H", [(2, 1, 0, 0)] * len(ARM), 5123), "JOINTS_1": plain("H", [(0, 0, 0, 0)] * len(ARM), 5123),
			"WEIGHTS_0": plain("B", [(round(w[2] * 255), round(w[1] * 255), 0, 0) for w in ring], UNSIGNED_BYTE, normalized=True),
			"WEIGHTS_1": plain("B", [(round(w[0] * 255), 0, 0, 0) for w in ring], UNSIGNED_BYTE, normalized=True)}
	else:
		attributes |= {"JOINTS_0": plain("B", [(0, 1, 2, 0)] * len(ARM), UNSIGNED_BYTE), "WEIGHTS_0": b.add([(*w, 0) for w in ring], "VEC4")}
	# A matrix is written a column after another
	matrices = b.add([(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -y, 0, 1) for y in JOINTS], "MAT4")
	times = b.add(KEYS, "SCALAR", min=[0], max=[2])
	channels, samplers = [], []

	def channel(node, path, output):
		channels.append({"sampler": len(samplers), "target": {"node": node, "path": path}})
		samplers.append({"input": times, "output": output})
	for j, (axis, angles) in enumerate(TURNS):
		halves = [math.radians(a) / 2 for a in angles]
		channel(2 + j, "rotation", b.add([(*(x * math.sin(h) for x in axis), math.cos(h)) for h in halves], "VEC4"))
	channel(3, "scale", b.add(SCALES, "VEC3"))
	nodes = [{"mesh": 0, "skin": 0, "translation": [50, 60, 70], "scale": [0, 0, 0]}, {**ARMATURE, "children": [2]},
		{"children": [3]}, {"translation": [0, 10, 0], "children": [4]}, {"translation": [0, 10, 0]}]
	return _document(b, nodes, {"attributes": attributes}, skins=[{"joints": [2, 3, 4], "inverseBindMatrices": matrices}],
		animations=[{"name": "wave", "channels": channels, "samplers": samplers}])


def _units(a, b):
	"""The most the numbers of two animated models are apart by, and those of their normals, in units of the format."""
	step, normal = a["step"], NORMAL_STEP[a["model"].bytes]
	x, y = a["model"], b["model"]
	points = max(abs(p - q) / step[k] for f, g in zip(x.points, y.points) for v, w in zip(f, g) for k, (p, q) in enumerate(zip(v, w)))
	return points, max(abs(p - q) / normal for f, g in zip(x.normals, y.normals) for v, w in zip(f, g) for p, q in zip(v, w))


def _skin_checks(run, tmp, fails):
	def convert(name, *args):
		r = run("mesh", args[0], f"{name}.c", f"{name}.h", "arm", "--optimize", "none", *args[1:])
		if r.returncode:
			fails.append(f"the arm {name}: exit {r.returncode}: {r.stderr.strip()}")
			return None
		c = _text(tmp, f"{name}.c")
		step = tuple(max(int(n), 1) for n in re.search(r"\.step = \{ (.*?) \}", c)[1].split(", "))
		return {"model": Animated(c, _text(tmp, f"{name}.h"), "arm"), "step": step, "faces": _polygons(c, "arm")}

	def baked(name, frames, weights=WEIGHTS):
		for f, t in enumerate(frames):
			_put(tmp, f"{name}{f}.gltf", _arm_baked(t, weights))
		return convert(name, f"{name}0.gltf", *(a for f in range(1, len(frames)) for a in ("--frame", f"{name}{f}.gltf")))
	_put(tmp, "arm.gltf", json.dumps(_arm_skinned()))
	_put(tmp, "small.gltf", json.dumps(_arm_skinned(True)))
	five = (0.0, 0.5, 1.0, 1.5, 2.0)
	other = [w[1:] + w[:1] for w in WEIGHTS]
	for name, frames, more in (("keys", KEYS, ()), ("five", five, ("--animation-frames", "5"))):
		want = baked(f"baked{name}", frames)
		controls = [baked(f"late{name}", frames[1:] + frames[:1]), baked(f"other{name}", frames, other)]
		# With weights of 8 bits a vertex's are rounded to a 255th: the arm, 39 long, moves by a hundredth or two
		for file, most in (("arm", 1.01), ("small", None)):
			got = convert(f"{file}{name}", f"{file}.gltf", "--animation", "wave", *more)
			if not got or not want or None in controls:
				continue
			points, normals = _units(want, got)
			if got["model"].count != len(frames) or got["faces"] != want["faces"]:
				fails.append(f"the {file} {name}: {got['model'].count} frames, or other faces than the baked one's")
			elif most and (points > most or normals > most):
				fails.append(f"the {file} {name}: points {points:.2f} and normals {normals:.2f} units from the baked one's, one at most expected")
			elif not most and points * max(want["step"]) / 65536 > 0.05:
				fails.append(f"the {file} {name}: points {points * max(want['step']) / 65536:.3f} from the baked one's, 0.05 at most expected")
			for control in controls:
				if _units(control, got)[0] * max(control["step"]) / 65536 < 1.0:
					fails.append(f"the {file} {name}: a control, other frames or other weights, wasn't seen")
	# What is broken, by its name. A node is its own grandchild; a colour and a turn are matrices, which are longer.
	vertex = len(ARM) - 1

	def attribute(d, name):
		return d["meshes"][0]["primitives"][0]["attributes"][name]

	def number(d, name, element, size, value):
		"""Writes over an element of an accessor of the model."""
		view = d["bufferViews"][d["accessors"][attribute(d, name)]["bufferView"]]
		data = bytearray(base64.b64decode(d["buffers"][0]["uri"].split(",")[1]))
		data[view["byteOffset"] + element * size:view["byteOffset"] + element * size + len(value)] = value
		d["buffers"][0]["uri"] = "data:application/octet-stream;base64," + base64.b64encode(data).decode()
	matrices = lambda d: d["skins"][0]["inverseBindMatrices"]

	def turned(d):
		"""A joint's turn from the matrices, 48 numbers as 12 keys of four are."""
		data = base64.b64decode(d["buffers"][0]["uri"].split(",")[1])
		data += b"\0" * (-len(data) % 4)
		d["bufferViews"].append({"buffer": 0, "byteOffset": len(data), "byteLength": 48})
		d["accessors"].append({"bufferView": len(d["bufferViews"]) - 1, "componentType": FLOAT, "count": 12, "type": "SCALAR"})
		data += struct.pack("<12f", *range(12))
		d["buffers"][0] = {"byteLength": len(data), "uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode()}
		d["animations"][0]["samplers"][0].update(input=len(d["accessors"]) - 1, output=matrices(d))
	for name, change, says in (
			("low", lambda d: number(d, "WEIGHTS_0", vertex, 16, struct.pack("<4f", 0, 0, 0.9, 0)), f"vertex {vertex}'s weights add up to 0.9"),
			("high", lambda d: number(d, "WEIGHTS_0", vertex, 16, struct.pack("<4f", 1, 0, 1, 0)), f"vertex {vertex}'s weights add up to 2"),
			("none", lambda d: number(d, "WEIGHTS_0", vertex, 16, bytes(16)), f"vertex {vertex}'s weights add up to 0"),
			("minus", lambda d: number(d, "WEIGHTS_0", vertex, 16, struct.pack("<4f", -1, 1, 1, 0)), f"vertex {vertex}: a weight of -1"),
			("joint", lambda d: number(d, "JOINTS_0", vertex, 4, bytes((0, 1, 3, 0))), f"vertex {vertex} names joint 3, and its skin has 3"),
			("unused", lambda d: number(d, "JOINTS_0", vertex, 4, bytes((0, 1, 2, 255))), f"vertex {vertex} names joint 255"),
			("skin", lambda d: d["nodes"][0].update(skin=1), "node 0: its skin"),
			("minusskin", lambda d: d["nodes"][0].update(skin=-1), "node 0: its skin"),
			("nojoints", lambda d: d["skins"][0].update(joints=[]), "skin 0: no joints"),
			("node", lambda d: d["skins"][0].update(joints=[2, 3, 5]), "skin 0: joint 2 isn't"),
			("half", lambda d: d["skins"][0].update(joints=[2, 3, 3.5]), "skin 0: joint 2 isn't"),
			("few", lambda d: d["accessors"][matrices(d)].update(count=2), "skin 0: 2 inverseBindMatrices for its 3 joints"),
			("many", lambda d: d["accessors"][matrices(d)].update(count=4), "its elements go past its bufferView"),
			("vectors", lambda d: d["accessors"][matrices(d)].update(type="VEC4"), "skin 0: inverseBindMatrices is no MAT4"),
			("noweights", lambda d: d["meshes"][0]["primitives"][0]["attributes"].pop("WEIGHTS_0"), "no WEIGHTS_0"),
			("noset", lambda d: [d["meshes"][0]["primitives"][0]["attributes"].pop(n) for n in ("JOINTS_0", "WEIGHTS_0")], "no JOINTS_0"),
			("floats", lambda d: d["meshes"][0]["primitives"][0]["attributes"].update(JOINTS_0=attribute(d, "WEIGHTS_0")), "JOINTS_0 is a VEC4"),
			("short", lambda d: d["accessors"][attribute(d, "JOINTS_0")].update(count=vertex), "JOINTS_0 is a VEC4"),
			("shorter", lambda d: d["accessors"][attribute(d, "WEIGHTS_0")].update(count=vertex), "WEIGHTS_0 is a VEC4"),
			("sets", lambda d: d["meshes"][0]["primitives"][0]["attributes"].update({f"{k}_{n}": attribute(d, f"{k}_0") for n in range(1, 5)
				for k in ("JOINTS", "WEIGHTS")}), "more than 16 joints a vertex"),
			("cycle", lambda d: (d["nodes"][4].update(children=[2]), d["nodes"][1].pop("children"), d["scenes"][0].update(nodes=[0])), "cycle"),
			("twice", lambda d: d["nodes"][0].update(children=[4]), "node 4 is a child twice"),
			("flat", lambda d: d["nodes"][1].update(scale=[1, 0, 1]), "its joints flatten it"),
			("color", lambda d: d["meshes"][0]["primitives"][0]["attributes"].update(COLOR_0=matrices(d)), "COLOR_0 is a VEC3 or VEC4"),
			("turn", turned, "its values are not floats, 4 a key")):
		d = _arm_skinned()
		change(d)
		_put(tmp, f"bad{name}.gltf", json.dumps(d))
		r = run("mesh", f"bad{name}.gltf", "x.c", "x.h", "x", "--animation", "wave")
		if r.returncode != 1 or f"bad{name}.gltf" not in r.stderr or says not in r.stderr:
			fails.append(f"a skin's {name}: exit {r.returncode}, {r.stderr.strip()!r}, 1 and {says!r} expected")


# --- The same arm as COLLADA (#1088)

JOINT_NAMES = ("shoulder", "elbow", "wrist")
# bind_shape_matrix: a quarter turn about z, twice as big, moved; the mesh is written as the matrix takes it back to ARM
SHAPE = [[0, -2, 0, 1], [2, 0, 0, 2], [0, 0, 2, 3], [0, 0, 0, 1]]
# The curves' control points of the second segment and the first, in parts of the segment: their times not at thirds, so the
# curve's parameter has to be solved for
CURVE_TIMES = (0.15, 0.55)
CURVE_VALUES = (0.9, 1.1)


def _numbers(values):
	return " ".join(f"{v:.12g}" for v in values)


def _rows(m):
	return _numbers(x for row in m for x in row)


def _float_source(name, values, stride, params):
	flat = list(values)
	named = "".join(f'<param name="{p}" type="float"/>' for p in params)
	return (f'<source id="{name}"><float_array id="{name}-a" count="{len(flat)}">{_numbers(flat)}</float_array><technique_common>'
		f'<accessor source="#{name}-a" count="{len(flat) // stride}" stride="{stride}">{named}</accessor></technique_common></source>')


def _name_source(name, words, kind="Name_array"):
	return (f'<source id="{name}"><{kind} id="{name}-a" count="{len(words)}">{" ".join(words)}</{kind}><technique_common>'
		f'<accessor source="#{name}-a" count="{len(words)}"><param type="name"/></accessor></technique_common></source>')


def _channel(name, target, times, values, width, how=None, tangents=None):
	"""A channel with its sampler, as the sources an animation takes."""
	out = [_float_source(f"{name}-in", times, 1, ["TIME"]), _float_source(f"{name}-out", values, width, ["V"])]
	inputs = f'<input semantic="INPUT" source="#{name}-in"/><input semantic="OUTPUT" source="#{name}-out"/>'
	if how:
		out.append(_name_source(f"{name}-how", how))
		inputs += f'<input semantic="INTERPOLATION" source="#{name}-how"/>'
	for side, semantic in enumerate(("IN_TANGENT", "OUT_TANGENT")):
		if tangents:
			out.append(_float_source(f"{name}-t{side}", tangents[side], 2, ["X", "Y"]))
			inputs += f'<input semantic="{semantic}" source="#{name}-t{side}"/>'
	return ("".join(out) + f'<sampler id="{name}-s">{inputs}</sampler>', f'<channel source="#{name}-s" target="{target}"/>')


def _animation(channels, name="wave"):
	return f'<animation id="{name}-id" name="{name}">{"".join(s for s, _ in channels)}{"".join(c for _, c in channels)}</animation>'


def _keys_of(j, t_keys=KEYS):
	"""Joint j's matrix at each key, translate, turn and scale."""
	out = []
	for k in range(len(t_keys)):
		axis, angles = TURNS[j]
		m = _times(_move(0, 10 if j else 0, 0), _turn(axis, math.radians(angles[k])))
		out.append(_times(m, _size(*SCALES[k])) if j == 1 else m)
	return out


def _segment(values, k):
	"""The control points of a curve's segment k: times and values."""
	t0, t1, v0, v1 = KEYS[k], KEYS[k + 1], values[k], values[k + 1]
	return ([t0, t0 + CURVE_TIMES[0] * (t1 - t0), t0 + CURVE_TIMES[1] * (t1 - t0), t1],
		[v0, v0 + CURVE_VALUES[0] * (v1 - v0), v0 + CURVE_VALUES[1] * (v1 - v0), v1])


def _cubic(p, s):
	return (1 - s) ** 3 * p[0] + 3 * (1 - s) ** 2 * s * p[1] + 3 * (1 - s) * s ** 2 * p[2] + s ** 3 * p[3]


def _interpolated(values, t, how):
	k = min(int(t), len(KEYS) - 2)
	if t >= KEYS[-1]:
		return values[-1]
	if how == "STEP":
		return values[k]
	if how == "LINEAR":
		return values[k] + (values[k + 1] - values[k]) * (t - k)
	times, points = _segment(values, k)
	low, high = 0.0, 1.0
	for _ in range(60):
		middle = (low + high) / 2
		low, high = (middle, high) if _cubic(times, middle) < t else (low, middle)
	return _cubic(points, low)


def _tangents(values, how):
	"""IN_TANGENT and OUT_TANGENT, a time and a value a key: BEZIER's control points, HERMITE's tangents."""
	ins, outs = [], []
	for k in range(len(KEYS)):
		for side, into in ((0, ins), (1, outs)):
			segment = k - 1 if side == 0 else k
			if not 0 <= segment < len(KEYS) - 1:
				into.extend((KEYS[k], values[k]))
				continue
			times, points = _segment(values, segment)
			at = 2 if side == 0 else 1
			if how == "BEZIER":
				into.extend((times[at], points[at]))
			else:
				end = 3 if side == 0 else 0
				sign = -3 if side == 0 else 3
				into.extend((sign * (times[at] - times[end]), sign * (points[at] - points[end])))
	return ins, outs


def _arm_dae(matrices=False, z_up=False, shape=False, weights=WEIGHTS, split=False, ids=False, skeleton=True, how="LINEAR",
		clips=False):
	"""The arm of _arm_skinned as COLLADA: joints of channels a member, or of whole matrices."""
	points, normals = ARM, ARM_NORMALS
	if shape:
		points = [((y - 2) / 2, -(x - 1) / 2, (z - 3) / 2) for x, y, z in ARM]
		normals = [(n[1], -n[0], n[2]) for n in ARM_NORMALS]
	p = f'<p>{" ".join(str(i) for t in ARM_TRIANGLES for i in t)}</p>'
	geometry = (_float_source("points", (v for pt in points for v in pt), 3, "XYZ")
		+ _float_source("normals", (v for n in normals for v in n), 3, "XYZ")
		+ '<vertices id="corners"><input semantic="POSITION" source="#points"/><input semantic="NORMAL" source="#normals"/></vertices>'
		+ f'<triangles count="{len(ARM_TRIANGLES)}"><input semantic="VERTEX" source="#corners" offset="0"/>{p}</triangles>')
	# Each vertex's influences: joint -1 is the bind shape, the fourth number of a ring's weights
	values, counts, pairs = [], [], []
	for i in range(len(ARM)):
		ring = weights[i // 4]
		own = [(j if j < 3 else -1, w) for j, w in enumerate(ring) if w > 0]
		if split:
			# Six and more influences a vertex, each joint's in two parts, and none of them adding up to one
			own = [(j, w * part) for j, w in own for part in (0.5, 1.5)]
		counts.append(len(own))
		for j, w in own:
			pairs.extend((j, len(values)))
			values.append(w)
	names = [f"joint-{n}" if ids else n for n in JOINT_NAMES]
	binds = [x for y in JOINTS for row in _move(0, -y, 0) for x in row]
	kind = "IDREF_array" if ids else "Name_array"
	skin = ((f"<bind_shape_matrix>{_rows(SHAPE)}</bind_shape_matrix>" if shape else "")
		+ _name_source("joints", names, kind) + _float_source("binds", binds, 16, ["TRANSFORM"])
		+ _float_source("weights", values, 1, ["WEIGHT"])
		+ '<joints><input semantic="JOINT" source="#joints"/><input semantic="INV_BIND_MATRIX" source="#binds"/></joints>'
		+ f'<vertex_weights count="{len(ARM)}"><input semantic="JOINT" source="#joints" offset="0"/>'
		+ '<input semantic="WEIGHT" source="#weights" offset="1"/>'
		+ f'<vcount>{" ".join(map(str, counts))}</vcount><v>{" ".join(map(str, pairs))}</v></vertex_weights>')
	nodes = ""
	for j in reversed(range(3)):
		axis = TURNS[j][0]
		if matrices:
			own = f'<matrix sid="transform">{_rows(_move(0, 10 if j else 0, 0))}</matrix>'
		else:
			own = (f'<translate sid="translate">0 {10 if j else 0} 0</translate>'
				f'<rotate sid="rotate">{_numbers(axis)} 0</rotate>' + ('<scale sid="scale">1 1 1</scale>' if j == 1 else ""))
		nodes = f'<node id="joint-{JOINT_NAMES[j]}" sid="{JOINT_NAMES[j]}" type="JOINT">{own}{nodes}</node>'
	armature = (f'<translate>{_numbers(ARMATURE["translation"])}</translate><rotate>0 1 0 {math.degrees(0.7):.12g}</rotate>'
		'<scale>1.5 1.5 1.5</scale>')
	if z_up:
		# The axes turn Z up to Y up about x: the armature turns the other way first, and the model is the same
		armature = "<rotate>1 0 0 90</rotate>" + armature
	channels = []
	for j, (axis, angles) in enumerate(TURNS):
		if matrices:
			flat = [x for m in _keys_of(j) for row in m for x in row]
			channels.append(_channel(f"c{j}", f"joint-{JOINT_NAMES[j]}/transform", KEYS, flat, 16, [how] * len(KEYS)))
			continue
		tangents = _tangents(angles, how) if how in ("BEZIER", "HERMITE") else None
		channels.append(_channel(f"r{j}", f"joint-{JOINT_NAMES[j]}/rotate.ANGLE", KEYS, angles, 1, [how] * len(KEYS), tangents))
	if not matrices:
		# The elbow's scale: two members by name or place, and the third as the whole element of another animation inside
		for k, member in enumerate((".X", "(1)", ".Z")):
			channels.append(_channel(f"s{k}", f"joint-elbow/scale{member}", KEYS, [s[k] for s in SCALES], 1))
	animation = _animation(channels)
	library = f"<library_animations>{animation}</library_animations>"
	if clips:
		library += ('<library_animation_clips><animation_clip id="whole" name="wave"><instance_animation url="#wave-id"/>'
			'</animation_clip><animation_clip id="late" name="late" start="0.5" end="1.5"><instance_animation url="#wave-id"/>'
			'</animation_clip></library_animation_clips>')
	root = "<skeleton>#joint-shoulder</skeleton>" if skeleton else ""
	return ('<?xml version="1.0"?><COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">'
		f'<asset><up_axis>{"Z_UP" if z_up else "Y_UP"}</up_axis></asset>{library}'
		f'<library_geometries><geometry id="g"><mesh>{geometry}</mesh></geometry></library_geometries>'
		f'<library_controllers><controller id="c"><skin source="#g">{skin}</skin></controller></library_controllers>'
		'<library_visual_scenes><visual_scene id="s">'
		f'<node id="armature">{armature}{nodes}</node>'
		# Where the skinned mesh's node is doesn't count
		f'<node><translate>50 60 70</translate><instance_controller url="#c">{root}</instance_controller></node>'
		'</visual_scene></library_visual_scenes><scene><instance_visual_scene url="#s"/></scene></COLLADA>')


def _baked_of(at):
	b = Buffer()
	points, normals = at
	return json.dumps(_document(b, [{"mesh": 0}], {"attributes": {"POSITION": b.add(points, "VEC3"), "NORMAL": b.add(normals, "VEC3")}}))


def _bones_numbers(tmp, name):
	text = _text(tmp, f"{name}.c")
	return {array: [int(n) for n in re.findall(r"-?\d+", body)]
		for array, body in re.findall(r"const \w+ arm_(\w+)\[\d+\] = \{(.*?)\n\};", text, re.S)}


def _bones_checks(run, tmp, fails):
	"""The mesh of bones of the glTF and of the COLLADA: the same arrays, a unit of rounding apart."""
	global SCALES
	# A bone's turn holds less than twice its bind, and the arm's elbow goes to twice
	kept, SCALES = SCALES, ((1, 1, 1), (1, 1.5, 1), (1.5, 1, 0.5))
	try:
		_bones_compared(run, tmp, fails)
	finally:
		SCALES = kept


def _bones_compared(run, tmp, fails):
	made = {}
	for name, source, text in (("gltfbones", "bones.gltf", json.dumps(_arm_skinned())), ("daebones", "bones.dae", _arm_dae()),
			("matbones", "matrices.dae", _arm_dae(matrices=True)),
			("otherbones", "other.dae", _arm_dae(weights=[w[1:] + w[:1] for w in WEIGHTS]))):
		_put(tmp, source, text)
		# Ten frames a second: a matrix's numbers each on its own are not a turn's between its keys
		rate = ["--rate", "0.5" if name == "matbones" else "10"]
		r = run("bones", source, f"{name}.c", f"{name}.h", "arm", *rate, "--lost", "0.3")
		if r.returncode:
			fails.append(f"bones of {source}: exit {r.returncode}: {r.stderr.strip()}")
			return
		made[name] = _bones_numbers(tmp, name)
	_put(tmp, "keys.gltf", json.dumps(_arm_skinned()))
	r = run("bones", "keys.gltf", "keysbones.c", "keysbones.h", "arm", "--rate", "0.5", "--lost", "0.3")
	if r.returncode:
		fails.append(f"bones of keys.gltf: exit {r.returncode}: {r.stderr.strip()}")
		return
	keys = _bones_numbers(tmp, "keysbones")

	def apart(a, b):
		if a.keys() != b.keys() or any(len(a[k]) != len(b[k]) for k in a):
			return None
		return max(abs(x - y) for k in a for x, y in zip(a[k], b[k]))
	for name, want, got in (("channels of members", made["gltfbones"], made["daebones"]),
			("matrices at their keys", keys, made["matbones"])):
		far = apart(want, got)
		if not want or far is None or far > 1:
			fails.append(f"the bones of a COLLADA's {name}: {far} from the glTF's, 1 at most and the same arrays expected")
	control = apart(made["gltfbones"], made["otherbones"])
	if control is not None and control <= 1:
		fails.append("the bones: the control, other weights, wasn't seen")


def _dae_skin_checks(run, tmp, fails):
	def convert(name, *args):
		r = run("mesh", args[0], f"{name}.c", f"{name}.h", "arm", "--optimize", "none", *args[1:])
		if r.returncode:
			fails.append(f"the COLLADA arm {name}: exit {r.returncode}: {r.stderr.strip()}")
			return None
		c = _text(tmp, f"{name}.c")
		step = tuple(max(int(n), 1) for n in re.search(r"\.step = \{ (.*?) \}", c)[1].split(", "))
		return {"model": Animated(c, _text(tmp, f"{name}.h"), "arm"), "step": step, "faces": _polygons(c, "arm")}

	def baked(name, at):
		for f, one in enumerate(at):
			_put(tmp, f"{name}{f}.gltf", _baked_of(one))
		return convert(name, f"{name}0.gltf", *(a for f in range(1, len(at)) for a in ("--frame", f"{name}{f}.gltf")))

	five = (0.0, 0.5, 1.0, 1.5, 2.0)
	# A ring that is partly the bind shape's, which no joint moves
	held = [(1, 0, 0, 0), (0.5, 0, 0, 0.5), (0.5, 0.5, 0, 0), (0, 0.8, 0.2, 0), (0, 0.4, 0.6, 0), (0, 0, 0.25, 0.75)]

	def curve(how, t):
		return _arm_at(t, turns=[_interpolated(angles, t, how) for _, angles in TURNS])
	cases = [
		# name, the COLLADA, the frames' times, how the points are worked out, and the animation
		("members", _arm_dae(), five, _arm_at, "wave"),
		("matrices", _arm_dae(matrices=True), KEYS, _arm_at, "wave"),
		("zup", _arm_dae(z_up=True), five, _arm_at, "wave"),
		("shaped", _arm_dae(shape=True), five, _arm_at, "wave"),
		("split", _arm_dae(split=True), five, _arm_at, "wave"),
		("ids", _arm_dae(ids=True, skeleton=False), KEYS, _arm_at, "wave"),
		("scene", _arm_dae(skeleton=False), KEYS, _arm_at, "wave"),
		("held", _arm_dae(weights=held), five, lambda t: _arm_at(t, held), "wave"),
		("step", _arm_dae(how="STEP"), five, lambda t: curve("STEP", t), "wave"),
		("bezier", _arm_dae(how="BEZIER"), five, lambda t: curve("BEZIER", t), "wave"),
		("hermite", _arm_dae(how="HERMITE"), five, lambda t: curve("HERMITE", t), "wave"),
		("clip", _arm_dae(clips=True), KEYS, _arm_at, "wave"),
		("late", _arm_dae(clips=True), (0.5, 0.75, 1.0, 1.25, 1.5), _arm_at, "late"),
	]
	other = [w[1:] + w[:1] for w in WEIGHTS]
	for name, model, frames, at, animation in cases:
		_put(tmp, f"{name}.dae", model)
		more = () if len(frames) == 3 else ("--animation-frames", str(len(frames)))
		got = convert(f"dae{name}", f"{name}.dae", "--animation", animation, *more)
		want = baked(f"want{name}", [at(t) for t in frames])
		if not got or not want:
			continue
		points, normals = _units(want, got)
		if got["model"].count != len(frames) or got["faces"] != want["faces"]:
			fails.append(f"the COLLADA arm {name}: {got['model'].count} frames, or other faces than the baked one's")
		elif points > 1.01 or normals > 1.01:
			fails.append(f"the COLLADA arm {name}: points {points:.2f} and normals {normals:.2f} units from the baked one's, one at most expected")
		if name == "members":
			for control in (baked("daelate", [at(t) for t in frames[1:] + frames[:1]]),
					baked("daeother", [_arm_at(t, other) for t in frames])):
				if control and _units(control, got)[0] * max(control["step"]) / 65536 < 1.0:
					fails.append(f"the COLLADA arm {name}: a control, other frames or other weights, wasn't seen")
	_bones_checks(run, tmp, fails)
	_dae_skin_refused(run, tmp, fails)


def _dae_skin_refused(run, tmp, fails):
	"""What is broken, by its file and its name."""
	plain, matrices, curved = _arm_dae(), _arm_dae(matrices=True), _arm_dae(how="BEZIER")
	vertex = len(ARM) - 1
	vcount = re.search(r"<vcount>.*?</vcount>", plain)[0]
	pairs = re.search(r"<v>(.*?)</v>", plain)[1].split()

	def v(at, value):
		changed = list(pairs)
		changed[at] = value
		return plain.replace(f"<v>{' '.join(pairs)}</v>", f"<v>{' '.join(changed)}</v>")

	def swap(old, new, text=plain):
		assert old in text, old
		return text.replace(old, new, 1)
	for name, model, says in (
			("joint", v(-2, "3"), f"vertex {vertex} names joint 3, and its skin has 3"),
			("minusjoint", v(-2, "-2"), f"vertex {vertex} names joint -2"),
			("weight", v(-1, "999"), f"vertex {vertex} names weight 999"),
			("negative", re.sub(r'(<float_array id="weights-a" count="\d+">)1 ', r"\g<1>-1 ", plain), "vertex 0: a weight of -1"),
			("zero", re.sub(r'(<float_array id="weights-a" count="\d+">)1 ', r"\g<1>0 ", plain), "vertex 0's weights add up to 0"),
			("vcounts", swap(vcount, vcount.replace("<vcount>1 ", "<vcount>")), "count of joints a vertex"),
			("long", swap("</v>", " 0 0</v>"), "more indices"),
			("short", v(-1, ""), "fewer indices"),
			("count", swap(f'<vertex_weights count="{len(ARM)}">', f'<vertex_weights count="{vertex}">').replace(vcount,
				vcount[:-len(" 1</vcount>")] + "</vcount>").replace(f"<v>{' '.join(pairs)}</v>", f"<v>{' '.join(pairs[:-2])}</v>"),
				"another count of vertices"),
			("novertex", re.sub(r"<vertex_weights.*</vertex_weights>", "", plain), "no <vertex_weights>"),
			("nojoints", re.sub(r"<joints>.*</joints>", "", plain), "no <joints>"),
			("binds", swap('count="3" stride="16"', 'count="2" stride="16"'), "a matrix a joint"),
			("shape", swap("<skin source=\"#g\">", '<skin source="#g"><bind_shape_matrix>1 0 0</bind_shape_matrix>'), "<bind_shape_matrix>"),
			("name", swap(">shoulder elbow wrist<", ">shoulder elbow hand<"), "a joint that is no node"),
			("idref", swap("joint-wrist</IDREF_array>", "joint-hand</IDREF_array>", _arm_dae(ids=True)), "a joint that is no node"),
			("skeleton", swap("<skeleton>#joint-shoulder<", "<skeleton>#joint-wrist<"), "a joint that is no node"),
			("controller", swap('url="#c"', 'url="#d"'), "<controller>"),
			("morph", re.sub(r"<skin .*</skin>", "<morph/>", plain), "a morph is not read"),
			("overmorph", swap('<skin source="#g">', '<skin source="#c">'), "over another controller"),
			("flat", swap("<scale>1.5 1.5 1.5</scale>", "<scale>1.5 0 1.5</scale>"), "flatten"),
			("target", swap('target="joint-elbow/rotate.ANGLE"', 'target="joint-hand/rotate.ANGLE"'), "names nothing"),
			("sid", swap('target="joint-elbow/rotate.ANGLE"', 'target="joint-elbow/spin.ANGLE"'), "names no sid"),
			("member", swap('target="joint-elbow/rotate.ANGLE"', 'target="joint-elbow/rotate.TWIST"'), "no member named"),
			("place", swap('target="joint-elbow/scale(1)"', 'target="joint-elbow/scale(3)"'), "a member this converter"),
			("twod", swap('target="joint-elbow/transform"', 'target="joint-elbow/transform(3)(2)"', matrices), "a member this converter"),
			("node", swap('target="joint-elbow/rotate.ANGLE"', 'target="joint-elbow"'), "no transform of it"),
			("twice", swap('target="joint-elbow/scale(1)"', 'target="joint-elbow/scale.X"'), "moves the same number"),
			("sampler", swap('<channel source="#r0-s"', '<channel source="#zz"'), "#zz"),
			("times", swap('<float_array id="r0-in-a" count="3">0 1 2<', '<float_array id="r0-in-a" count="3">0 2 1<'), "don't rise"),
			("numbers", swap('target="joint-elbow/rotate.ANGLE"', 'target="joint-elbow/rotate"'), "as many numbers"),
			("how", swap(">LINEAR LINEAR LINEAR<", ">LINEAR CARDINAL LINEAR<"), "LINEAR, STEP, BEZIER and HERMITE alone: CARDINAL"),
			("spline", swap(">LINEAR LINEAR LINEAR<", ">BSPLINE LINEAR LINEAR<"), "alone: BSPLINE"),
			("tangents", swap('<input semantic="IN_TANGENT" source="#r0-t0"/>', "", curved), "no IN_TANGENT"),
			("matcurve", swap(">LINEAR LINEAR LINEAR<", ">BEZIER BEZIER BEZIER<", matrices), "several numbers a key"),
			("back", re.sub(r'(<float_array id="r0-t1-a" count="6">)0\.15 ', r"\g<1>-0.5 ", curved), "go back in time")):
		assert model not in (plain, matrices, curved), name
		_put(tmp, f"skin_{name}.dae", model)
		r = run("mesh", f"skin_{name}.dae", "x.c", "x.h", "x", "--animation", "wave")
		if r.returncode != 1 or f"skin_{name}.dae" not in r.stderr or says not in r.stderr:
			fails.append(f"a COLLADA skin's {name}: exit {r.returncode}, {r.stderr.strip()!r}, 1 and {says!r} expected")
	r = run("mesh", "members.dae", "x.c", "x.h", "x", "--animation", "walk")
	if r.returncode != 1 or "no animation named 'walk'" not in r.stderr:
		fails.append(f"--animation walk of a COLLADA: exit {r.returncode}, {r.stderr.strip()!r}, 1 and the name expected")


def check(run, tmp):
	"""satasset_mesh.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	fails = []
	_dae_checks(run, tmp, fails)
	_frames_checks(run, tmp, fails)
	_refused_checks(run, tmp, fails)
	_animation_checks(run, tmp, fails)
	_placed_checks(run, tmp, fails)
	_mirror_checks(run, tmp, fails)
	_skin_checks(run, tmp, fails)
	_dae_skin_checks(run, tmp, fails)
	return fails


def main():
	satasset = os.path.abspath(sys.argv[1])
	with tempfile.TemporaryDirectory(prefix="satasset-frames-") as tmp:
		fails = check(lambda *args: subprocess.run([satasset, *args], cwd=tmp, capture_output=True, text=True), tmp)
	print("\n".join(f"FAIL {f}" for f in fails) or "satasset_mesh_frames: all checks pass")
	return bool(fails)


if __name__ == "__main__":
	sys.exit(main())
