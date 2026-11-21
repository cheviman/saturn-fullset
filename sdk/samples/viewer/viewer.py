# Name:         viewer.py
# Description:  #86's check of the model viewer: frame.mjs presses the pad in htmlsaturn (--input) to reach a
#               known view, and this script, reading model.obj, model.mtl and view.h itself, projects the
#               model at that view in floating point (projection.py) and checks the command list libmic3d
#               left in VDP1 VRAM the way #85's model.py does: the link order, each table's words, the
#               vertices within one pixel, the characters in VRAM, and a region of each face's colour in the
#               frame. Where a textured face is drawn without distortion (an upright rectangle the size of
#               its picture, one texel a pixel), every pixel of it in the frame must be the picture's, read
#               from model.png by the asset sample's own reader. --control puts one fault in the dump, the
#               expected view or the expected picture, and the check must fail naming it.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos
#
#               The reference is this script's own: the source files and the pad presses, never satasset's
#               output or the viewer's state in memory. What a press does is view.h's (main.c reads the same
#               values); the presses are short of SCENE_REPEAT_DELAY, so each is one step whatever the
#               program's frame rate.

import argparse
import json
import math
import pathlib
import sys

_HERE = pathlib.Path(__file__).resolve().parent
_SDK = _HERE.parent.parent
sys.path.insert(0, str(_SDK / "tests"))
sys.path.insert(0, str(_SDK / "tests" / "mic3d"))
sys.path.insert(0, str(_SDK / "tests" / "model"))

import chipcheck
import projection
import mic3d
import model
import make_expected

# Janus's input.h button bits (input_buttons_t, 1 = pressed). The SMPC sends a digital pad's buttons as two
# bytes, 0 = pressed (SMPC User's Manual ST-169-R1 p. 49, the standard pad's data: byte 1 Right, Left, Down,
# Up, Start, A, C, B from bit 7; byte 2 R, X, Y, Z, L from bit 7), which htmlsaturn takes as pad1a and pad1b
# (bus.js); input.h's mask is byte 1 << 8 | byte 2, inverted.
INPUT_RIGHT = 0x8000
INPUT_LEFT = 0x4000
INPUT_DOWN = 0x2000
INPUT_UP = 0x1000
INPUT_START = 0x0800
INPUT_B = 0x0100
INPUT_R = 0x0080
INPUT_L = 0x0008
PAD_BYTE = 0xFF
PAD_BYTE_SHIFT = 8

# The presses go in once the program reads the pad, each held PRESS_FRAMES and released GAP_FRAMES; the frame
# and the dump are taken at FRAMES, after the last one of the longest case (behind: 25 presses, frame 1026).
# Not the input sample's 600: measured in htmlsaturn (21-11-2026), Right presses from frame 600 or 606 lost
# the first ones (the first two at 12 frames each, five at 6), with the pad plugged in from frame 1 too,
# and from 660, 700 or 800 every press counted: the viewer's A.BIN (199 KB, the characters and libmic3d) is
# still coming off the disc at 600. 720 leaves a margin past 660.
FRAMES = 1300
INPUT_FRAME = 720
PRESS_FRAMES = 6
GAP_FRAMES = 6

# angle_t is an int16_t (gamemath/angle.h): a turn past half wraps.
ANGLE_WRAP = 0x10000
ANGLE_HALF = 0x8000

# The cases: the presses, each a set of buttons pressed together. start is the view the viewer opens on,
# with its front drawn one texel a pixel; turned, around and behind show three faces each, between them
# every face, and press every button but START; reset presses START after moving everything, so it must be
# start again.
# The views were picked among those the presses reach for every screen corner at least 0.16 of a pixel from
# a whole one (the refusal below takes 0.1): with twelve corners a view, most turns put one closer.
RIGHT = (INPUT_RIGHT,)
LEFT = (INPUT_LEFT,)
UP = (INPUT_UP,)
DOWN = (INPUT_DOWN,)
CASES = {
	"start": [],
	"turned": [RIGHT] * 8 + [UP] * 3,
	"around": [(INPUT_L,)] * 2 + [(INPUT_B, INPUT_RIGHT)] * 2 + [(INPUT_B, INPUT_UP)] + [LEFT] * 4 + [UP] * 6,
	"behind": [(INPUT_L,), (INPUT_B, INPUT_RIGHT), (INPUT_B, INPUT_DOWN)] + [RIGHT] * 19 + [DOWN] * 3,
	"reset": [RIGHT, UP, (INPUT_R,), (INPUT_B, INPUT_LEFT), (INPUT_START,)],
}

# The controls: model.py's on the dumped list, and two of this test's own. press_dropped leaves the case's
# last press out of what frame.mjs presses, and expects the view with it: the program never sees that press,
# so the vertices must fail (the view drawn need not be decidable, only the expected one; expecting the view
# without a press instead found no case where that view could be decided). picture_shifted expects the
# undistorted face's picture one texel to the left: its regions in the frame must fail.
LIST_CONTROLS = ("vertex_moved", "faces_swapped", "srca_moved", "flip_toggled", "texel_changed")
CONTROLS = LIST_CONTROLS + ("press_dropped", "picture_shifted")
PICTURE_SHIFT = 1

# libmic3d's local coordinates are at the screen's centre (mic3d.py's local coordinates table): a projected
# vertex is that far from the frame's top left pixel.
ORIGIN_X = projection.SCREEN_WIDTH // 2
ORIGIN_Y = projection.SCREEN_HEIGHT // 2


def _clamp(value, low, high):
	return max(low, min(high, value))


def _angle(value):
	"""value as an angle_t holds it: wrapped into -0x8000..0x7FFF."""
	return (value + ANGLE_HALF) % ANGLE_WRAP - ANGLE_HALF


def view_after(view, presses):
	"""The view the presses leave, by view.h's rules: (yaw, pitch, (x, y, z) of the camera)."""
	yaw = pitch = 0
	x, y, z = view["CAMERA_X"], view["CAMERA_Y"], view["CAMERA_Z"]
	for buttons in presses:
		held = set(buttons)
		if INPUT_START in held:
			yaw = pitch = 0
			x, y, z = view["CAMERA_X"], view["CAMERA_Y"], view["CAMERA_Z"]
			continue
		if INPUT_B in held:
			step, limit = view["PAN_STEP"], view["PAN_LIMIT"]
			if INPUT_RIGHT in held:
				x = _clamp(x + step, -limit, limit)
			if INPUT_LEFT in held:
				x = _clamp(x - step, -limit, limit)
			if INPUT_UP in held:
				y = _clamp(y + step, -limit, limit)
			if INPUT_DOWN in held:
				y = _clamp(y - step, -limit, limit)
		else:
			if INPUT_RIGHT in held:
				yaw = _angle(yaw + view["TURN_STEP"])
			if INPUT_LEFT in held:
				yaw = _angle(yaw - view["TURN_STEP"])
			if INPUT_UP in held:
				pitch = _angle(pitch + view["TURN_STEP"])
			if INPUT_DOWN in held:
				pitch = _angle(pitch - view["TURN_STEP"])
		if INPUT_L in held:
			z = _clamp(z + view["ZOOM_STEP"], view["CAMERA_Z_MIN"], view["CAMERA_Z_MAX"])
		if INPUT_R in held:
			z = _clamp(z - view["ZOOM_STEP"], view["CAMERA_Z_MIN"], view["CAMERA_Z_MAX"])
	return yaw, pitch, (x, y, z)


def input_steps(presses):
	"""frame.mjs --input's list: the pad on port 1, every button up, then each press and its release."""
	def pad(buttons):
		mask = 0
		for b in buttons:
			mask |= b
		return {"peripheral1": "pad", "pad1a": PAD_BYTE & ~(mask >> PAD_BYTE_SHIFT),
			"pad1b": PAD_BYTE & ~mask}
	steps = [{"frame": INPUT_FRAME, "set": pad(())}]
	frame = INPUT_FRAME + GAP_FRAMES
	for buttons in presses:
		steps.append({"frame": frame, "set": pad(buttons)})
		steps.append({"frame": frame + PRESS_FRAMES, "set": pad(())})
		frame += PRESS_FRAMES + GAP_FRAMES
	if frame >= FRAMES:
		raise SystemExit("viewer: the presses run past the dump at frame %d" % FRAMES)
	return steps


def scene_at(view, points, faces, characters, yaw, pitch, camera):
	"""model.py's scene for the viewer's view: the world matrix the identity turned about X by the pitch,
	then about Y by the yaw (fix16_mat33_*_rotate multiply on the right, so Rx Ry), no translation, and the
	camera looking down -Z at its target TARGET_DISTANCE in front."""
	x, y, z = camera
	fixed = dict(view, TURN=0, TRANSLATION_X=0, TRANSLATION_Y=0, TRANSLATION_Z=0,
		TARGET_X=x, TARGET_Y=y, TARGET_Z=z - view["TARGET_DISTANCE"],
		CAMERA_X=x, CAMERA_Y=y, CAMERA_Z=z)
	scene = model.scene_of(fixed, points, faces, characters)
	mesh = scene["meshes"][0]
	mesh["name"] = "model"
	mesh["rotation"] = projection.mat_mul(projection.rot_x(pitch), projection.rot_y(yaw))
	return fixed, scene


def face_pictures(obj_path):
	"""For each OBJ face in order, its picture and the texel corner of each of its corners in that picture
	(u * width, (1 - v) * height: a vt counts up from the bottom, a picture's rows down from the top), or
	None for a face without a picture."""
	materials = {}
	texcoords = []
	material = None
	out = []
	for parts in model._statements(obj_path):
		kind = parts[0]
		if kind == "mtllib":
			for name in parts[1:]:
				path = pathlib.Path(name)
				model._read_mtl(path if path.is_absolute() else obj_path.parent / name, materials)
		elif kind == "usemtl":
			material = parts[1]
		elif kind == "vt":
			texcoords.append((float(parts[1]), float(parts[2])))
		elif kind == "f":
			picture = materials.get(material, {}).get("picture")
			if picture is None:
				out.append(None)
				continue
			width, height, rows = make_expected.read_png(str(picture))
			corners = [texcoords[model._texture_index(t, len(texcoords))] for t in parts[1:]]
			out.append({"rows": rows, "corners": [(u * width, (1 - v) * height) for u, v in corners]})
	return out


def _face_number(name):
	return int(name.rsplit(" ", 1)[1])


def picture_regions(proj, pictures, shift=0):
	"""The frame regions of each textured face drawn without distortion: its four screen corners an upright
	rectangle (A to B along x, B to C along y) whose drawn size, floor to floor and both ends, is its
	picture's rectangle's, and no face drawn after it near it. The VDP1 draws such a face's character
	one texel a pixel, so pixel (i, j) from the drawn top left corner is texel (i, j) from the picture's
	corner there, counted the way the corners run. One region a run of equal colours in a row, in the
	five bits a channel frame.mjs compares (make_expected.screen_pixel). shift moves the texels read to
	the right (picture_shifted)."""
	regions = []
	drawn = proj["faces"]
	for index, face in enumerate(drawn):
		picture = pictures[_face_number(face["name"])]
		if picture is None:
			continue
		# The corners as the VDP1 gets them: libmic3d floors each to a whole pixel.
		corners = [(math.floor(x), math.floor(y)) for x, y in face["vertices"]]
		xs = sorted(set(c[0] for c in corners))
		ys = sorted(set(c[1] for c in corners))
		if len(xs) != 2 or len(ys) != 2:
			continue
		(ax, ay), (bx, by), (cx, cy), (dx, dy) = corners
		if not (ay == by and bx == cx and cy == dy and dx == ax):
			continue
		tex = picture["corners"]
		width = abs(tex[1][0] - tex[0][0])
		height = abs(tex[2][1] - tex[1][1])
		if tex[1][1] != tex[0][1] or tex[2][0] != tex[1][0]:
			continue
		if abs(bx - ax) + 1 != width or abs(cy - by) + 1 != height:
			continue
		left, top = min(xs), min(ys)
		if any(min(x for x, _ in f["vertices"]) < max(xs) + 1 and max(x for x, _ in f["vertices"]) > left
			and min(y for _, y in f["vertices"]) < max(ys) + 1 and max(y for _, y in f["vertices"]) > top
			for f in drawn[index + 1:]):
			continue
		# The texel at the drawn corner A and the way u and v run from it along screen x and y.
		u_step = 1 if bx > ax and tex[1][0] > tex[0][0] or bx < ax and tex[1][0] < tex[0][0] else -1
		v_step = 1 if cy > by and tex[2][1] > tex[1][1] or cy < by and tex[2][1] < tex[1][1] else -1
		u_left = tex[0][0] if ax == left else tex[1][0]
		v_top = tex[1][1] if by == top else tex[2][1]
		u0 = int(u_left) if u_step > 0 else int(u_left) - 1
		v0 = int(v_top) if v_step > 0 else int(v_top) - 1
		for j in range(int(height)):
			row = picture["rows"][v0 + v_step * j]
			colours = []
			for i in range(int(width)):
				r, g, b, a = row[u0 + u_step * min(i + shift, int(width) - 1)]
				colours.append(make_expected.screen_pixel(r, g, b, a))
			i = 0
			while i < len(colours):
				run = 1
				while i + run < len(colours) and colours[i + run] == colours[i]:
					run += 1
				regions.append({"name": "picture: %s row %d x %d" % (face["name"], j, i), "x": ORIGIN_X + left + i,
					"y": ORIGIN_Y + top + j, "w": run, "h": 1, "rgb555": colours[i]})
				i += run
	return regions


def check_case(args, name, view, points, faces, characters, pictures):
	"""One case: 0 passed, 1 failed, 2 refused (a view the projection can't decide or that doesn't fit)."""
	presses = CASES[name]
	pressed = presses[:-1] if args.control == "press_dropped" else presses
	yaw, pitch, camera = view_after(view, presses)
	print("case %s: yaw 0x%04X pitch 0x%04X camera (%d, %d, %d)" % (name, yaw & 0xFFFF, pitch & 0xFFFF,
		camera[0], camera[1], camera[2]))
	fixed, scene = scene_at(view, points, faces, characters, yaw, pitch, camera)
	try:
		proj = projection.project(scene)
	except projection.Undecidable as e:
		print("viewer: case %s can't be decided: %s" % (name, e))
		return 2
	for cull in ("back face", "near", "far", "off screen"):
		print("cull %-10s %s" % (cull + ":", ", ".join(proj["culled"][cull]) or "none"))
	print("drawn: %s" % ", ".join(f["name"] for f in proj["faces"]))
	# model.py's refusals: a corner within the slack of a whole pixel could be floored either way, and a
	# face taken by a cull other than the back face's means the view doesn't show the whole model.
	edges = ["%s corner %s (%.3f, %.3f)" % (f["name"], "ABCD"[k], x, y) for f in proj["faces"]
		for k, (x, y) in enumerate(f["vertices"])
		if min(abs(x - round(x)), abs(y - round(y))) < projection.VERTEX_SLACK]
	if edges:
		print("viewer: case %s has corners within %.2f of a whole pixel: %s" % (name, projection.VERTEX_SLACK,
			"; ".join(edges)))
		return 2
	seen = [c for c in ("near", "far", "off screen") if proj["culled"][c]]
	if seen:
		print("viewer: case %s does not show the whole model: %s" % (name, "; ".join(
			"the %s cull takes %s" % (c, ", ".join(proj["culled"][c])) for c in seen)))
		return 2

	shift = PICTURE_SHIFT if args.control == "picture_shifted" else 0
	pictured = picture_regions(proj, pictures, shift)
	if name in ("start", "reset") and not pictured:
		print("viewer: case %s draws no textured face without distortion" % name)
		return 2
	regions = mic3d.frame_regions(proj["faces"]) + model.textured_regions(proj["faces"], characters, fixed)
	regions += pictured
	if args.control == "picture_shifted" and not pictured:
		print("viewer: picture_shifted needs a case with a face drawn without distortion (start or reset)")
		return 2

	disc = pathlib.Path(args.cue)
	out = (pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".viewer")) / name
	out.mkdir(parents=True, exist_ok=True)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "regions": regions}, indent=1))
	(out / "input.json").write_text(json.dumps(input_steps(pressed), indent=1))
	code, fail_lines, stderr = chipcheck.run_frame_mjs("viewer", args.htmlsaturn, str(disc), out, args.bios,
		_SDK / "tests" / "frame.mjs", out / "input.json")
	dump = chipcheck.read_dump("viewer", out, stderr)
	must_name = None
	if args.control in mic3d.CONTROLS:
		dump["vdp1-vram"], must_name = mic3d.apply_control(dump["vdp1-vram"], proj, args.control)
	elif args.control in LIST_CONTROLS:
		dump["vdp1-vram"], must_name = model.apply_texture_control(dump["vdp1-vram"], proj, fixed, characters,
			args.control)
	elif args.control == "press_dropped":
		must_name = "vertices"
	elif args.control == "picture_shifted":
		must_name = "picture:"
	if must_name:
		print("control %s: %s" % (args.control, must_name))
	failed, lines = chipcheck.compare_memory(dump, model.memory_checks(proj, fixed, characters))
	fail_lines += lines
	for line in mic3d.check_order(dump["vdp1-vram"], proj) + mic3d.check_vertices(dump["vdp1-vram"], proj):
		print(line)
		fail_lines.append(line)
	failed = failed or code != 0 or bool(fail_lines)
	if must_name:
		if not any(must_name in line for line in fail_lines):
			print("control: no FAIL line names %s" % must_name)
			return 1
		print("control: failed as it must, naming %s" % must_name)
		return 0
	print("case %s: %s" % (name, "passed" if not failed else "failed"))
	return 1 if failed else 0


def main(argv):
	parser = argparse.ArgumentParser(description="Check the model viewer's VDP1 command list and frame "
		"after pad presses against a float projection of model.obj.")
	parser.add_argument("htmlsaturn", help="htmlsaturn checkout directory")
	parser.add_argument("cue", help="the viewer's disc image (.cue)")
	parser.add_argument("--bios", help="us, eur, jp or a BIOS path")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.viewer)")
	parser.add_argument("--case", choices=tuple(CASES), action="append",
		help="the case to run (repeatable; default: all)")
	parser.add_argument("--control", choices=CONTROLS,
		help="put a fault in the dump, the expected view or the expected picture; the check must fail "
		"naming it")
	parser.add_argument("--obj", help="the model (default: model.obj beside this script)")
	parser.add_argument("--view", help="view.h (default: beside this script)")
	args = parser.parse_args(argv)

	view = chipcheck.read_scene(str(pathlib.Path(args.view) if args.view else _HERE / "view.h"))
	obj = pathlib.Path(args.obj) if args.obj else _HERE / "model.obj"
	points, faces, characters = model.read_model(obj)
	pictures = face_pictures(obj)
	cases = args.case or list(CASES)
	if args.control == "press_dropped":
		cases = [c for c in cases if CASES[c]]
	worst = 0
	for name in cases:
		code = check_case(args, name, view, points, faces, characters, pictures)
		worst = max(worst, code)
	if args.control:
		print("viewer: control %s: %s" % (args.control, {0: "failed as it must", 1: "did not fail",
			2: "refused"}[worst]))
	else:
		print("viewer: %s" % {0: "passed", 1: "failed", 2: "refused"}[worst])
	return worst


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
