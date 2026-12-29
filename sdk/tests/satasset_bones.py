#!/usr/bin/env python3
"""
Name:         satasset_bones.py
Description:  satasset's bones format (#1173) on the PC: a glTF made here (three boxes on a chain of joints, under a node of
              half their size, with two animations) converted, drawn by mic3d/bones.h's bones_model_build in every frame of
              both, kept and blended, and each command compared with this script's own skinning of the glTF.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/satasset_bones.py <satasset> [--cc gcc] [--keep DIR]

What is checked:

- each face that is seen is drawn and none that shows its back, each corner within CORNER dots of where the glTF's arithmetic
  has it at that moment, going round the same way; a point of two weights goes with the joint that weighs most;
- its colour is its material's, its shade the light's by its normal, within SHADES_OFF;
- the textured face's character has at each corner the colour its picture has at that corner's texture coordinates;
- the two-sided flag, the spans, and what the tool says of the point that loses part of its weight;
- --disc writes the C's arrays, high byte first;
- the controls: a glTF with one point on another joint, and the frames one kept frame on, must each differ;
- what is refused: no skin, and a scale its points don't fit in.
"""

import argparse
import base64
import json
import math
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mic3d_bones

CORNER = 1.5
SHADES_OFF = 1
# A face this near edge on, in dots of twice its area, may be drawn or not
AREA = 40.0
SCALE, RATE, STEP = 100.0, 20.0, 2
NARROW = 60.0
SECONDS = 1.0
FOCAL, CENTRE = 256.0, (160.0, 112.0)
PLACE = (0.0, 75.0, 400.0)
TURN = ((0.8, 0.0, 0.6), (0.0, 1.0, 0.0), (-0.6, 0.0, 0.8))
LIGHT = (11 * 256, -500, -700, -600)
DARKEST, CODE, BANK = 8, 0x0100, 0x0200
CHAIN = 0.5
MIXED = (0.6, 0.4)

QUADRANTS = ((255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255))     # upper left, upper right, lower left, lower right


# ---- Matrices, by rows

def multiply(a, b):
	return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def trs(t=(0, 0, 0), q=(0, 0, 0, 1), s=1.0):
	x, y, z, w = q
	turn = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
		[2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
		[2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
	return [[turn[r][c] * s for c in range(3)] + [t[r]] for r in range(3)] + [[0, 0, 0, 1]]


def about(axis, degrees):
	half = math.radians(degrees) / 2
	q = [0.0, 0.0, 0.0, math.cos(half)]
	q[axis] = math.sin(half)
	return q


def inverse(m):
	"""Of a turn, a uniform scale and a place."""
	s2 = sum(m[r][0] ** 2 for r in range(3))
	turn = [[m[c][r] / s2 for c in range(3)] for r in range(3)]
	return [turn[r] + [-sum(turn[r][k] * m[k][3] for k in range(3))] for r in range(3)] + [[0, 0, 0, 1]]


def through(m, p, w=1.0):
	return [sum(m[r][k] * p[k] for k in range(3)) + m[r][3] * w for r in range(3)]


# ---- The glTF

# Nodes: the armature, half the size of its children, and the three joints, one above another
ARMATURE = dict(t=(0.0, 0.2, 0.0), s=CHAIN)
JOINTS_T = ((0.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 1.0, 0.0))
# Keys: the time, and each joint's turn in degrees and the hip's place
ANIMATIONS = {
	"bend": [(0.0, (0, 0, 0), (0, 0, 0)), (0.5, (15, -30, 20), (0, 0, 0)), (1.0, (30, -60, 40), (0, 0, 0))],
	"walk off": [(0.0, (0, 0, 0), (0, 0, 0)), (1.0, (0, 0, 0), (0.6, 0.2, -0.3))],
}
JOINT_AXES = (2, 0, 2)


def joint_matrices(animation, time):
	"""Each joint's matrix in the scene, at that time of an animation, or as it stands with none."""
	turns, place = (0, 0, 0), (0, 0, 0)
	if animation:
		keys = ANIMATIONS[animation]
		for (t0, a0, p0), (t1, a1, p1) in zip(keys, keys[1:]):
			if t0 <= time <= t1:
				part = (time - t0) / (t1 - t0)
				turns = [a + (b - a) * part for a, b in zip(a0, a1)]
				place = [a + (b - a) * part for a, b in zip(p0, p1)]
				break
	m = trs(**ARMATURE)
	out = []
	for j in range(3):
		t = [a + (b if j == 0 else 0) for a, b in zip(JOINTS_T[j], place)]
		m = multiply(m, trs(t, about(JOINT_AXES[j], turns[j])))
		out.append(m)
	return out


class Figure:
	"""Three boxes, one a joint, each face a quad of its own material. moved: a control's (face, corner) on the next joint."""

	def __init__(self, moved=None):
		self.bind = joint_matrices(None, 0)
		self.faces = []
		for j in range(3):
			low = self.bind[j][1][3]
			x, y, z = (-0.15, 0.15), (low, low + CHAIN), (-0.1, 0.1)
			# Counterclockwise from outside; the first one faces the viewer
			for side in (((0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)), ((1, 0, 0), (0, 0, 0), (0, 1, 0), (1, 1, 0)),
					((1, 0, 1), (1, 0, 0), (1, 1, 0), (1, 1, 1)), ((0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0)),
					((0, 1, 1), (1, 1, 1), (1, 1, 0), (0, 1, 0)), ((0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1))):
				points = [[x[a], y[b], z[c]] for a, b, c in side]
				weights = []
				for p in points:
					# The knee's low corner at the front, left: also the hip's
					mixed = j == 1 and p == [x[0], y[0], z[1]]
					weights.append([(1, MIXED[0]), (0, MIXED[1])] if mixed else [(j, 1.0)])
				number = len(self.faces)
				self.faces.append(dict(joint=j, points=points, weights=weights, rgb=(8 * (number + 2), 8 * (31 - number), 8 * (1 + number % 3 * 9)),
					# The second textured one, in front of the knee, shows its picture mirrored
					textured=number in (0, 6), two_sided=number == 17))
		if moved:
			face, corner = moved
			self.faces[face]["weights"][corner] = [((self.faces[face]["joint"] + 1) % 3, 1.0)]

	def skinned(self, f, k, matrices):
		"""A corner as bones have it: by the joint that weighs most."""
		joint = max(f["weights"][k], key=lambda w: w[1])[0]
		return through(multiply(matrices[joint], inverse(self.bind[joint])), f["points"][k])

	def normal(self, f, matrices):
		return through(multiply(matrices[f["joint"]], inverse(self.bind[f["joint"]])), self.normal_bound(f), 0.0)

	def normal_bound(self, f):
		a, b, c = f["points"][:3]
		u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
		n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
		return [i / math.sqrt(sum(k * k for k in n)) for i in n]


# The texture coordinates of a face's corners, counterclockwise from the lower left one, and which each corner of each textured
# face takes: the picture as it is, or mirrored
UVS = ((0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0))
UV_COLOURS = (QUADRANTS[2], QUADRANTS[3], QUADRANTS[1], QUADRANTS[0])


def uvs_of(number):
	return (1, 0, 3, 2) if number == 6 else (0, 1, 2, 3)


def png(width, height, colour):
	rows = b"".join(b"\0" + b"".join(bytes(colour(x, y)) for x in range(width)) for y in range(height))

	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

	return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) + \
		chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


def gltf_write(figure, path, skin=True):
	data = bytearray()
	views, accessors = [], []

	def accessor(values, kind, component, form):
		while len(data) % 4:
			data.append(0)
		at = len(data)
		for v in values:
			data.extend(struct.pack("<" + form * (len(v)), *v))
		views.append(dict(buffer=0, byteOffset=at, byteLength=len(data) - at))
		a = dict(bufferView=len(views) - 1, componentType=component, count=len(values), type=kind)
		accessors.append(a)
		return len(accessors) - 1

	primitives, materials = [], []
	for number, f in enumerate(figure.faces):
		joints = [[w[0] for w in (ws + [(0, 0.0)] * 4)[:4]] for ws in f["weights"]]
		weights = [[w[1] for w in (ws + [(0, 0.0)] * 4)[:4]] for ws in f["weights"]]
		attributes = dict(POSITION=accessor(f["points"], "VEC3", 5126, "f"))
		if skin:
			attributes.update(JOINTS_0=accessor(joints, "VEC4", 5121, "B"), WEIGHTS_0=accessor(weights, "VEC4", 5126, "f"))
		material = dict(name="face%d" % len(materials), doubleSided=f["two_sided"],
			pbrMetallicRoughness=dict(baseColorFactor=[1.0 if f["textured"] else c / 255 for c in f["rgb"]] + [1.0]))
		if f["textured"]:
			attributes["TEXCOORD_0"] = accessor([UVS[k] for k in uvs_of(number)], "VEC2", 5126, "f")
			material["pbrMetallicRoughness"]["baseColorTexture"] = dict(index=0)
		primitives.append(dict(attributes=attributes, material=len(materials),
			indices=accessor([(i,) for i in (0, 1, 2, 0, 2, 3)], "SCALAR", 5123, "H")))
		materials.append(material)

	nodes = [dict(name="armature", translation=list(ARMATURE["t"]), scale=[CHAIN] * 3, children=[1])]
	for j, name in enumerate(("hip", "knee", "ankle")):
		nodes.append(dict(name=name, translation=list(JOINTS_T[j])))
		if j < 2:
			nodes[-1]["children"] = [j + 2]
	nodes.append(dict(name="skin", mesh=0))
	model = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[0, 4])], nodes=nodes, meshes=[dict(primitives=primitives)],
		materials=materials, textures=[dict(source=0)],
		images=[dict(uri="data:image/png;base64," + base64.b64encode(png(8, 8,
			lambda x, y: QUADRANTS[(y >= 4) * 2 + (x >= 4)])).decode())])
	if skin:
		ibms = []
		for m in figure.bind:
			i = inverse(m)
			ibms.append([i[r][c] for c in range(4) for r in range(4)])
		model["skins"] = [dict(joints=[1, 2, 3], inverseBindMatrices=accessor(ibms, "MAT4", 5126, "f"))]
		nodes[4]["skin"] = 0
	animations = []
	for name, keys in ANIMATIONS.items():
		times = accessor([(k[0],) for k in keys], "SCALAR", 5126, "f")
		samplers, channels = [], []
		for j in range(3):
			samplers.append(dict(input=times, output=accessor([about(JOINT_AXES[j], k[1][j]) for k in keys], "VEC4", 5126, "f")))
			channels.append(dict(sampler=len(samplers) - 1, target=dict(node=j + 1, path="rotation")))
		samplers.append(dict(input=times,
			output=accessor([[a + b for a, b in zip(JOINTS_T[0], k[2])] for k in keys], "VEC3", 5126, "f")))
		channels.append(dict(sampler=3, target=dict(node=1, path="translation")))
		animations.append(dict(name=name, samplers=samplers, channels=channels))
	model.update(animations=animations, accessors=accessors, bufferViews=views,
		buffers=[dict(byteLength=len(data), uri="data:application/octet-stream;base64," + base64.b64encode(bytes(data)).decode())])
	path.write_text(json.dumps(model))


# ---- The conversion and the PC's drawing

HOST = """#include <stdio.h>
#include "model.h"

static uint32_t _room[BONES_ROOM_SIZE(MODEL_BONES, MODEL_POINTS, MODEL_FACES) / sizeof(uint32_t)];
static vdp1_cmdt_t _cmdts[MODEL_FACES];

int
main(void)
{
	// A wide mesh's bones are 16 times smaller, and the light's three numbers count as many times less
	const int32_t wider = MODEL_WIDE ? (1 << BONES_WIDE_SHIFT) : 1;
	static int16_t light[4] = { %d, %d, %d, %d };
	static const bones_camera_t camera = {
		.turn = BONES_TURN_IDENTITY, .centre_x = %d, .centre_y = %d, .focal = %d, .near = 64, .half_width = 160, .half_height = 112
	};
	const bones_room_t room = { .memory = _room, .size = sizeof(_room) };

	for (uint32_t i = 1; i < 4; i++) {
		light[i] *= wider;
	}

	bones_pose_t pose = {
		.mesh = &model, .light = light, .x = %d, .y = %d, .z = %d, .turn = { { { %d, %d, %d }, { %d, %d, %d }, { %d, %d, %d } } },
		.scale = { BONES_ONE, BONES_ONE, BONES_ONE }, .shapes = BONES_SHAPES_ALL, .code = %d, .bank = %d, .darkest = MODEL_DARKEST,
		.wide = MODEL_WIDE, .depth_shift = 2
	};

	for (uint32_t a = 0; a < model.anims_count; a++) {
		for (uint32_t frame = 0; frame < model.anims[a].frames; frame++) {
			bones_pose_frame_set(&pose, a, frame * BONES_ONE);

			const uint32_t count = bones_model_build(&room, _cmdts, &camera, &pose, NULL);

			printf("draw %%u %%u %%u\\n", (unsigned)a, (unsigned)frame, (unsigned)model.anims[a].frames);

			for (uint32_t i = 0; i < count; i++) {
				const vdp1_cmdt_t * const c = &_cmdts[i];

				printf("c %%u %%u %%u %%u %%d %%d %%d %%d %%d %%d %%d %%d\\n", c->cmd_ctrl & 0xF, c->cmd_colr, c->cmd_srca, c->cmd_size,
				    (int16_t)c->cmd_xa, (int16_t)c->cmd_ya, (int16_t)c->cmd_xb, (int16_t)c->cmd_yb, (int16_t)c->cmd_xc,
				    (int16_t)c->cmd_yc, (int16_t)c->cmd_xd, (int16_t)c->cmd_yd);
			}
		}
	}

	return 0;
}
"""


def satasset_run(satasset, *args):
	return subprocess.run([satasset, *args], capture_output=True, text=True)


def convert(satasset, figure, folder, disc=False, scale=SCALE):
	folder.mkdir(parents=True, exist_ok=True)
	gltf_write(figure, folder / "figure.gltf")
	r = satasset_run(satasset, *(["--disc"] if disc else []), "bones", str(folder / "figure.gltf"),
		str(folder / ("model.bin" if disc else "model.c")), str(folder / "model.h"), "model", "--scale", str(scale),
		"--rate", str(RATE), "--step", str(STEP))
	if r.returncode != 0:
		raise SystemExit("FAIL: satasset: " + r.stderr + r.stdout)
	return r.stdout


def arrays_read(source):
	out = {}
	for name, body in re.findall(r"const \w+ model_(\w+)\[\d+\] = \{(.*?)\n\};", source.read_text(), re.S):
		out[name] = [int(n) for n in re.findall(r"-?\d+", body)]
	return out


def draw(cc, folder):
	source = HOST % (*LIGHT, *(int(c) for c in CENTRE), int(FOCAL), *(int(p * 256) for p in PLACE),
		*(round(TURN[r][c] * 0x4000) for r in range(3) for c in range(3)), CODE, BANK)
	(folder / "host.c").write_text(source)
	exe, errors = mic3d_bones.build(cc, folder, mic3d_bones.MIC3D, "bones", [folder / "host.c", folder / "model.c"])
	if exe is None:
		raise SystemExit("FAIL: the PC's program doesn't build:\n" + errors)
	draws = []
	for line in subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines():
		word, *rest = line.split()
		numbers = [int(n) for n in rest]
		if word == "draw":
			draws.append((numbers, []))
		else:
			draws[-1][1].append(numbers)
	return draws


# ---- What each drawing should be

def screen(p, scale=SCALE):
	"""A glTF place in the scene, through the half turn to the screen's axes, the scale, the pose and the camera."""
	model = (p[0] * scale, -p[1] * scale, -p[2] * scale)
	eye = [sum(TURN[r][k] * model[k] for k in range(3)) + PLACE[r] for r in range(3)]
	return (CENTRE[0] + FOCAL * eye[0] / eye[2], CENTRE[1] + FOCAL * eye[1] / eye[2])


def apart(corners, expected):
	"""The furthest a corner is from its place, with the best start: the same way round."""
	return min((max(max(abs(corners[(k + s) % 4][0] - expected[k][0]), abs(corners[(k + s) % 4][1] - expected[k][1]))
		for k in range(4)), s) for s in range(4))


def twice_area(s):
	return (s[2][0] - s[0][0]) * (s[3][1] - s[1][1]) - (s[2][1] - s[0][1]) * (s[3][0] - s[1][0])


def check(figure, draws, arrays, scale=SCALE):
	"""(the faults, what was seen)"""
	faults, commands_seen, worst, blended = [], 0, 0.0, 0
	textured_seen = set()
	names = list(ANIMATIONS)
	colours = arrays["colors"]
	shades = 16 - DARKEST
	for (a, frame, frames), commands in draws:
		matrices = joint_matrices(names[a], SECONDS * frame / (frames - 1))
		blended += frame % STEP != 0
		where = "%s frame %d" % (names[a], frame)
		by_face = {}
		for c in commands:
			kind, colr = c[0], c[1]
			if kind == mic3d_bones.CTRL_DISTORTED:
				# A textured face's command is the one of the textured faces that it lies nearest to
				corners = [(c[4 + 2 * k], c[5 + 2 * k]) for k in range(4)]
				nearest = min((i for i, f in enumerate(figure.faces) if f["textured"]),
					key=lambda i: apart(corners, [screen(figure.skinned(figure.faces[i], k, matrices), scale) for k in range(4)])[0])
				by_face.setdefault(nearest, []).append(c)
				continue
			number, shade = divmod(colr - CODE, shades)
			word = colours[number * shades + shades - 1]
			rgb = tuple((word >> (5 * i) & 31) * 8 for i in range(3))
			faces = [i for i, f in enumerate(figure.faces) if not f["textured"] and f["rgb"] == rgb]
			if len(faces) != 1:
				faults.append("%s: a command of a colour no material has: %04X" % (where, word))
				continue
			by_face.setdefault(faces[0], []).append(c)
		for i, f in enumerate(figure.faces):
			expected = [screen(figure.skinned(f, k, matrices), scale) for k in range(4)]
			area = twice_area(expected)
			found = by_face.get(i, [])
			if len(found) > 1 or (not found and (area < -AREA or (f["two_sided"] and abs(area) > AREA))):
				faults.append("%s: face %d is drawn %d times, its area %.0f" % (where, i, len(found), area))
			if found and area > AREA and not f["two_sided"]:
				faults.append("%s: face %d shows its back and is drawn" % (where, i))
			if not found:
				continue
			c = found[0]
			commands_seen += 1
			corners = [(c[4 + 2 * k], c[5 + 2 * k]) for k in range(4)]
			off, start = apart(corners, expected)
			worst = max(worst, off)
			if off > CORNER:
				faults.append("%s: face %d is %.2f dots off" % (where, i, off))
				continue
			n = figure.normal(f, matrices)
			n = (n[0], -n[1], -n[2])
			length = math.sqrt(sum(k * k for k in n))
			eye = [sum(TURN[r][k] * n[k] for k in range(3)) / length * 127 for r in range(3)]
			lit = sum(LIGHT[1 + k] * eye[k] for k in range(3)) / 128
			# A two-sided face is lit on the side that is seen: either when it is edge on
			sides = (1,) if not f["two_sided"] or area < -AREA else (-1,) if area > AREA else (1, -1)
			shades_of = [min(15, max(DARKEST, math.floor((LIGHT[0] + side * lit) / 256))) for side in sides]
			wanted = shades_of[0]
			if f["textured"]:
				first = face_palette(i, arrays)
				palette = (c[1] - BANK) // 16
				if abs((palette - first) - (wanted - DARKEST) // 2) > 1:
					faults.append("%s: textured face %d's palette %d, its shade %d" % (where, i, palette, wanted))
				textured_seen.add(i)
				faults += texture_check(where, c, start, arrays, first, uvs_of(i))
			elif min(abs((c[1] - CODE) % shades + DARKEST - s) for s in shades_of) > SHADES_OFF:
				faults.append("%s: face %d's shade is %d, the light's %d" % (where, i, (c[1] - CODE) % shades + DARKEST, wanted))
	if textured_seen != {i for i, f in enumerate(figure.faces) if f["textured"]}:
		faults.append("a textured face is never drawn")
	return faults, (commands_seen, worst, blended)


def face_palette(number, arrays):
	"""A textured face's color, its first palette: the textured faces are the mesh's ones with a texture, in their order."""
	faces = arrays["faces"]
	textured = [faces[i + 4] for i in range(0, len(faces), 8) if faces[i + 7] != 0]
	return textured[(0, 6).index(number)]


def texture_check(where, c, start, arrays, first, uvs):
	"""The character's dot at each corner of the command, by the brightest palette, against the picture's quadrant there."""
	width, height = (c[3] >> 8) * 8, c[3] & 0xFF
	words = arrays["characters"]
	at = c[2] * 4
	palette = arrays["palettes"][(first + (16 - DARKEST) // 2 - 1) * 16:][:16]
	faults = []
	for k, (x, y) in enumerate(((0, 0), (width - 1, 0), (width - 1, height - 1), (0, height - 1))):
		index = (words[at + (y * width + x) // 4] >> (12 - 4 * ((y * width + x) % 4))) & 0xF
		word = palette[index]
		dot = [(word >> (5 * i) & 31) for i in range(3)]
		bright = max(dot) or 1
		seen = tuple(round(v / bright) * 255 for v in dot)
		# The glTF's corner that this one of the command is
		original = (k - start) % 4
		wanted = UV_COLOURS[uvs[original]]
		if index == 0 or seen != wanted:
			faults.append("%s: the picture's corner %d is %s, and it should be %s" % (where, original, seen, wanted))
	return faults


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("satasset")
	parser.add_argument("--cc", default="gcc")
	parser.add_argument("--keep", help="leave what is made in this folder")
	args = parser.parse_args()
	satasset = str(Path(args.satasset).resolve())
	failed = []

	with tempfile.TemporaryDirectory() as temporary:
		folder = Path(args.keep or temporary).resolve()
		figure = Figure()
		# One whose places need the wide form, and one that doesn't
		for name, scale, wide in (("good", SCALE, 1), ("narrow", NARROW, 0)):
			said = convert(satasset, figure, folder / name, scale=scale)
			draws = draw(args.cc, folder / name)
			arrays = arrays_read(folder / name / "model.c")
			faults, (commands, worst, blended) = check(figure, draws, arrays, scale)
			print("%s: %d frames, %d of them blended, %d commands, the furthest corner %.2f dots, %d faults"
				% (name, len(draws), blended, commands, worst, len(faults)))
			for fault in faults[:10]:
				print("  " + fault)
			if faults or not blended or not commands:
				failed.append("the drawing, " + name)
			if "#define MODEL_WIDE %d" % wide not in (folder / name / "model.h").read_text():
				failed.append("the wide form, " + name)
		said = convert(satasset, figure, folder / "good")
		arrays = arrays_read(folder / "good" / "model.c")

		if "1 points lose more than 0.25 of their weight, the worst 0.400" not in said:
			failed.append("the report of the lost weight: " + said)
		flags = [arrays["faces"][i + 6] for i in range(0, len(arrays["faces"]), 8)]
		if sum(f & 1 for f in flags) != 1 or sum(arrays["spans"]) != len(arrays["points"]) // 3 or len(arrays["spans"]) != 3:
			failed.append("the two-sided flag or the spans")

		# The controls, each against the glTF as it is
		convert(satasset, Figure(moved=(2, 2)), folder / "moved")
		faults, _ = check(figure, draw(args.cc, folder / "moved"), arrays_read(folder / "moved" / "model.c"))
		print("control, a point on another joint: %d faults" % len(faults))
		if not faults:
			failed.append("the control of the joint")

		convert(satasset, figure, folder / "shifted")
		source = folder / "shifted" / "model.c"
		shifted = re.sub(r"(const bones_anim_t model_anims\[\d+\] = \{\s*\{ )0,", r"\g<1>1,", source.read_text())
		if shifted == source.read_text():
			raise SystemExit("FAIL: the control of the frames changed nothing")
		source.write_text(shifted)
		faults, _ = check(figure, draw(args.cc, folder / "shifted"), arrays_read(source))
		print("control, the frames one on: %d faults" % len(faults))
		if not faults:
			failed.append("the control of the frames")

		# --disc: the C's arrays, high byte first
		convert(satasset, figure, folder / "disc", disc=True)
		header = (folder / "disc" / "model.h").read_text()
		data = (folder / "disc" / "model.bin").read_bytes()
		for name, values in arrays.items():
			offset = int(re.search(r"#define MODEL_%s_OFFSET (\d+)" % name.upper(), header).group(1))
			size = int(re.search(r"#define MODEL_%s_SIZE (\d+)" % name.upper(), header).group(1))
			each = size // len(values)
			there = [int.from_bytes(data[offset + i * each:offset + (i + 1) * each], "big") for i in range(len(values))]
			if there != [v % (1 << (8 * each)) for v in values] or offset % 4:
				failed.append("--disc's " + name)
		if "model_mesh_set" not in header:
			failed.append("--disc's mesh_set")

		gltf_write(figure, folder / "plain.gltf", skin=False)
		common = [str(folder / "plain.c"), str(folder / "plain.h"), "plain"]
		for why, run in (("has no skin", satasset_run(satasset, "bones", str(folder / "plain.gltf"), *common)),
				("a lower --scale", satasset_run(satasset, "bones", str(folder / "good" / "figure.gltf"), *common, "--scale", "2000"))):
			if run.returncode == 0 or why not in run.stderr:
				failed.append("the refusal '%s': %s" % (why, run.stderr))

	if failed:
		print("FAIL: " + "; ".join(failed))
		return 1
	print("ok satasset_bones")
	return 0


if __name__ == "__main__":
	sys.exit(main())
