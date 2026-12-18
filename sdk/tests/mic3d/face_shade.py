# Name:         face_shade.py
# Description:  libmic3d's faces lit flat and depth cued (#574). Reads face_shade.h, works out from mic3d.h's
#               arithmetic, in whole numbers as libmic3d's fix16 is, what each face's command table must hold:
#               CMDCOLR lit flat (the lights turned into the face's axes, each light's reach, the channels kept in
#               0..31, the face's colour moved as the VDP1 moves it, VDP1 User's Manual ST-013-R3, page 64, Table
#               5.3), and CMDGRDA the depth cue's level (the face's sort list, the cue's near and far lists, the
#               step, the level kept in the tables), with CMDPMOD's Gouraud bit. Runs mic3d_face_shade and checks
#               every face's CMDCTRL, CMDPMOD, CMDCOLR and CMDGRDA, and the floor cut by the near plane. The faces
#               lit by one light's level and depth cued by a shift (#580) are worked out by mic3d.h's rules for
#               them, mic3d/shade_rules.h's. With --control it runs the four controls, each a copy of libmic3d's
#               shade.c with one line changed, and each must fail the check and give what its changed rule gives
#               instead.
#
#                   py sdk/tests/mic3d/face_shade.py <build> [--control] [emulator options]
# Version:      0.2.2
# Created:      08-12-2026
# Modified:     18-12-2026 (0.2.2: back_seen's word on the quad's area, #889);
#               16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
#               08-12-2026 (0.2.0: one light's level and the depth cue by a shift, two controls more, #580)
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import projection

HERE = pathlib.Path(__file__).resolve().parent

# SDK discs are still in the BIOS at 600 frames; the program is drawing long before 1380.
FRAMES = 1380
DISC = "mic3d_face_shade"
# Each control's disc and the rule it changes (CMakeLists.txt).
CONTROLS = {"unturned": "mic3d_face_shade_unturned", "unclamped": "mic3d_face_shade_unclamped",
	"unsided": "mic3d_face_shade_unsided", "unkept": "mic3d_face_shade_unkept"}

FIX16_ONE = 1 << 16
CORNERS = 4
LETTERS = "ABCD"
LIGHTS = 3
CHANNELS = 3
# render_flags_t (mic3d/types.h).
FLAG_FLAT = 4
FLAG_CUE = 8
# A Gouraud table's entry and an RGB code: 5 bits a channel, red 4-0, green 9-5, blue 14-10, bit 15 set for an RGB
# code (ST-013-R3, page 64, Table 5.3; §6.4, page 93); the entry 10H leaves a channel as it is.
CHANNEL_BITS = 5
CHANNEL_MASK = 0x1F
CHANNEL_MAX = 31
ENTRY_NEUTRAL = 0x10
RGB_CODE = 0x8000
# One light's level (mic3d/shade_rules.h, #580): (10000H -/+ d) / 1000H, floored, kept in 0..31.
LEVEL_SHIFT = 12
# A face rule's values (face_shade.h): the flat rule's sum, else one light's level; the depth cue's even spread.
FLAT_RULE_SUM = -1
DEPTH_RULE_EVEN = 0
# A face seen so nearly edge-on that the side the screen shows could come out either way in whole dots: twice the
# area of the triangle A, B, C below this, in square dots, is refused.
SIDE_MARGIN = 8
# CMDPMOD bit 2, Gouraud shading (§6.4, page 93); CMDGRDA, a table's address over 8 (§6.8, page 106).
PMOD_GOURAUD = 0x0004
ADDRESS_UNIT = 8
# VDP1 VRAM's start on the CPU's bus: a CMDGRDA libmic3d takes from an address is its low 16 bits over 8 (gst.c).
VDP1_VRAM = 0x25C00000
# render.c's near and far planes: the view distance over 2^(near level + 1), the shift kept in 1..8, and times
# 2^(far level), the shift kept in 0..3 (NEAR_LEVEL_*, FAR_LEVEL_*).
NEAR_SHIFT_MIN, NEAR_SHIFT_MAX = 1, 8
FAR_SHIFT_MIN, FAR_SHIFT_MAX = 0, 3
# A command's middle is within this many dots of its face's projected centre: the faces are at most 9 dots
# across their centre when turned, and 32 dots apart.
MATCH_TOLERANCE = 12


def s32(v):
	"""v as a 32-bit register holds it, signed."""
	v &= 0xFFFFFFFF
	return v - (1 << 32) if v & 0x80000000 else v


def fix16_mul(a, b):
	"""fix16_mul: the 64-bit product's bits 47-16 (dmuls.l, xtrct), its floor by 2^16."""
	return s32((a * b) >> 16)


def fix16_high_mul(a, b):
	"""fix16_high_mul: the 64-bit product's high word (dmuls.l, sts mach), its floor by 2^32."""
	return s32((a * b) >> 32)


def fix16_div(dividend, divisor):
	"""fix16_div: the dividend times 2^16 over the divisor on the CPU's divider (cpu_divu_fix16_set, 64 by 32
	bits), its quotient rounded toward zero, as the SH7604's signed division leaves it."""
	n, d = dividend * FIX16_ONE, divisor
	q = abs(n) // abs(d)
	return s32(q if (n < 0) == (d < 0) else -q)


def dot(a, b):
	"""fix16_vec3_dot: three mac.l into one 64-bit sum, then its bits 47-16, the floor by 2^16."""
	return s32(sum(x * y for x, y in zip(a, b)) >> 16)


def mat33_mul(a, b):
	"""fix16_mat33_mul: entry (i, j) is row i of a dotted with column j of b."""
	return [[dot(a[i], [b[k][j] for k in range(3)]) for j in range(3)] for i in range(3)]


def clamp(v, lo, hi):
	return lo if v <= lo else (hi if v >= hi else v)


def flat_color(colr, rotation, lights, normal, turned=True):
	"""mic3d.h's flat lighting of a face with colour colr, rotation R and normal n: W = L R (L's row l light l's
	direction when it is on, 0 off), reach_l = max(0, -(W_l . n)), e_c the whole part of C_c . reach kept in
	0..31, out_c = color_c + e_c - 16 kept in 0..31. A palette code, or no light on, is left as it is. turned=False
	is the control's rule: W = L, the light not turned into the face's axes."""
	if not colr & RGB_CODE or not any(light["on"] for light in lights):
		return colr
	directions = [light["dir"] if light["on"] else (0, 0, 0) for light in lights]
	w = mat33_mul(directions, rotation) if turned else directions
	reach = [max(0, -dot(w[l], normal)) for l in range(LIGHTS)]
	out = RGB_CODE
	for c in range(CHANNELS):
		colour = [light["color"][c] * FIX16_ONE for light in lights]
		entry = clamp(dot(colour, reach), 0, CHANNEL_MAX * FIX16_ONE) >> 16
		channel = (colr >> (c * CHANNEL_BITS)) & CHANNEL_MASK
		out |= clamp(channel + entry - ENTRY_NEUTRAL, 0, CHANNEL_MAX) << (c * CHANNEL_BITS)
	return out


def level_one(d, back):
	"""mic3d/shade_rules.h's light_level_one: (10000H - d) / 1000H from the front, (10000H + d) / 1000H from the
	back, floored, kept in 0..31."""
	return clamp((FIX16_ONE + (d if back else -d)) >> LEVEL_SHIFT, 0, CHANNEL_MAX)


def level_color(colr, level):
	"""mic3d/shade_rules.h's light_level_color: each channel moved by the level less 16, kept in 0..31, bit 15
	set."""
	out = RGB_CODE
	for c in range(CHANNELS):
		channel = (colr >> (c * CHANNEL_BITS)) & CHANNEL_MASK
		out |= clamp(channel + level - ENTRY_NEUTRAL, 0, CHANNEL_MAX) << (c * CHANNEL_BITS)
	return out


def one_level_color(colr, rotation, lights, light_id, normal, back, sided=True):
	"""mic3d.h's LIGHT_FLAT_RULE_ONE_LEVEL: row light_id of W = L R dotted with n, the level from that and the
	side seen, the colour moved by it. A palette code, or the light off, is left as it is. sided=False is the
	control's rule: every face as if seen from its front."""
	light = lights[light_id]
	if not colr & RGB_CODE or not light["on"]:
		return colr
	w = [dot(light["dir"], [rotation[k][j] for k in range(3)]) for j in range(3)]
	return level_color(colr, level_one(dot(w, normal), back and sided))


def back_seen(name, rotation, centre, half, screen_distance):
	"""Whether the eye sees the face's back: its corners A, B, C on the screen, (C - A) x (B - A) at most 0. render.c's
	_pipeline_backface_cull_test takes the whole quad's area since #889, whose sign on a flat square seen whole is
	that triangle's: one of its two halves can't face the other way. The corners are the square's about its
	centre in its own x-y plane, turned by its rotation, projected (x, y) = (d x / z, -d y / z)."""
	square = [(-half, -half), (half, -half), (half, half)]
	screen = []
	for x, y in square:
		p = [sum(rotation[i][k] * v for k, v in enumerate((x, y, 0))) / FIX16_ONE + centre[i] for i in range(3)]
		screen.append((screen_distance * p[0] / p[2], -screen_distance * p[1] / p[2]))
	a = (screen[2][0] - screen[0][0], screen[2][1] - screen[0][1])
	b = (screen[1][0] - screen[0][0], screen[1][1] - screen[0][1])
	z = a[0] * b[1] - a[1] * b[0]
	if abs(z) < SIDE_MARGIN:
		raise SystemExit("face_shade: %s is too nearly edge-on to tell its side (%.1f)" % (name, z))
	return z <= 0


class Depth:
	"""The sort lists, as render.c's _sort_depth_update and _depth_normalize work them out from face_shade.h's
	planes, and mic3d.h's depth cue over them."""

	def __init__(self, s):
		# math3d_view_distance_calc: half the width times the cosine over the sine, which at 45 degrees are one
		# entry of the sine table, so the screen is exactly SCENE_SCREEN_DISTANCE units away.
		view = s["SCREEN_DISTANCE"] * FIX16_ONE
		self.near = view >> clamp(s["NEAR_LEVEL"] + 1, NEAR_SHIFT_MIN, NEAR_SHIFT_MAX)
		self.far = view << clamp(s["FAR_LEVEL"], FAR_SHIFT_MIN, FAR_SHIFT_MAX)
		self.scale = fix16_div(-FIX16_ONE, self.far - self.near)
		self.offset = fix16_mul(self.scale, self.near)
		self.sort_scale = (s["SORT_LIST_COUNT"] - 1) * FIX16_ONE
		self.count = s["CUE_COUNT"]
		self.slot = s["CUE_VRAM"] // ADDRESS_UNIT
		self.k0 = self.key(-s["CUE_NEAR"] * FIX16_ONE)
		k1 = self.key(-s["CUE_FAR"] * FIX16_ONE)
		span = max(k1 - self.k0, 1)
		self.step = fix16_div(self.count * FIX16_ONE, span * FIX16_ONE)

	def key(self, z):
		"""_depth_normalize: the sort list of a corner at view space depth z, fix16, held in an int16_t."""
		v = fix16_high_mul(self.sort_scale, fix16_mul(self.scale, z) + self.offset)
		return ((v + 0x8000) & 0xFFFF) - 0x8000

	def level(self, key, clamped=True):
		"""mic3d.h's level: (key - k0) * step floored by 2^16, kept in 0..count - 1; clamped=False is the
		control's rule."""
		level = fix16_mul(key - self.k0, self.step)
		return clamp(level, 0, self.count - 1) if clamped else level

	def grda(self, key, clamped=True):
		return (self.slot + self.level(key, clamped)) & 0xFFFF

	def shift_grda(self, s, key, kept=True):
		"""mic3d.h's levels by a shift (render_depth_cue_shift_set, #580): (key - k0) / 2^(range - levels)
		floored, k0 the sort list of SCENE_SHIFT_NEAR, kept from 0 to 2^levels - 1; kept=False is the control's
		rule, range and levels one more each: the same shift, kept from 0 to 2^(levels + 1) - 1."""
		k0 = self.key(-s["SHIFT_NEAR"] * FIX16_ONE)
		levels = s["SHIFT_LEVELS_LOG2"] + (0 if kept else 1)
		top = (1 << levels) - 1
		shift = s["SHIFT_RANGE_LOG2"] - s["SHIFT_LEVELS_LOG2"]
		level = clamp((key - k0) >> shift, 0, top) if key > k0 else 0
		return (self.slot + level) & 0xFFFF


def light_sets(s):
	rows = s["light_sets"]
	sets = []
	for i in range(len(rows) // s["LIGHT_SET_FIELDS"]):
		row = rows[i * s["LIGHT_SET_FIELDS"]:(i + 1) * s["LIGHT_SET_FIELDS"]]
		lights = []
		for l in range(LIGHTS):
			f = row[l * s["LIGHT_FIELDS"]:(l + 1) * s["LIGHT_FIELDS"]]
			lights.append({"on": f[0] != 0, "dir": tuple(f[1:4]), "color": tuple(f[4:7])})
		sets.append(lights)
	return sets


def expected_faces(s, depth, rule):
	"""Each row of scene_faces with its command's words, by rule: None for mic3d.h's, "unturned" or
	"unclamped" for a control's. Every face is inside the screen, so libmic3d turns its pre-clipping off and
	sends its corners as they are."""
	rotations = [[s["rotations"][r * 9 + 3 * i:r * 9 + 3 * i + 3] for i in range(3)]
		for r in range(len(s["rotations"]) // s["ROTATION_FIELDS"])]
	sets = light_sets(s)
	gst_slot = ((VDP1_VRAM + s["GST_VRAM"]) >> 3) & 0xFFFF
	rows = s["faces"]
	n = s["FACE_FIELDS"]
	out = []
	for i in range(len(rows) // n):
		f = rows[i * n:(i + 1) * n]
		flags, rot, lset = f[s["FACE_FLAGS"]], f[s["FACE_ROTATION"]], f[s["FACE_LIGHTS"]]
		x, y, z = f[s["FACE_X"]], f[s["FACE_Y"]], f[s["FACE_Z"]]
		normal = (f[s["FACE_NX"]], f[s["FACE_NY"]], f[s["FACE_NZ"]])
		colr, pmod = f[s["FACE_COLR"]], f[s["FACE_PMOD"]] | projection.PMOD_PRECLIP_DISABLE
		grda = (gst_slot + f[s["FACE_SHADING"]]) & 0xFFFF
		flat_rule, depth_rule = f[s["FACE_FLAT_RULE"]], f[s["FACE_DEPTH_RULE"]]
		if flags & FLAG_FLAT and flat_rule == FLAT_RULE_SUM:
			colr = flat_color(colr, rotations[rot], sets[lset], normal, turned=(rule != "unturned"))
		elif flags & FLAG_FLAT:
			back = back_seen("face %d" % i, rotations[rot], (x, y, z), f[s["FACE_HALF"]], s["SCREEN_DISTANCE"])
			colr = one_level_color(colr, rotations[rot], sets[lset], flat_rule, normal, back,
				sided=(rule != "unsided"))
		key = None
		if flags & FLAG_CUE:
			# Every corner of a face is at its centre's depth unless it is turned, and only the identity turns
			# the cued faces (face_shade.h): its sort type's depth is that corner's.
			if rot != 0:
				raise SystemExit("face_shade: face %d is depth cued and turned, which this does not work out" % i)
			key = depth.key(z * FIX16_ONE)
			pmod |= PMOD_GOURAUD
			if depth_rule == DEPTH_RULE_EVEN:
				grda = depth.grda(key, clamped=(rule != "unclamped"))
			else:
				grda = depth.shift_grda(s, key, kept=(rule != "unkept"))
		# __points_xform: x = (d / z) x, y = -(d / z) y, z negative in front.
		d = s["SCREEN_DISTANCE"]
		centre = (d * x / z, -d * y / z)
		out.append({"name": "face %d" % i, "centre": centre, "key": key, "words": {"CTRL": s["FACE_CTRL"],
			"PMOD": pmod, "COLR": colr, "GRDA": grda}})
	for a in out:
		for b in out:
			if a is not b and max(abs(a["centre"][0] - b["centre"][0]),
					abs(a["centre"][1] - b["centre"][1])) < 2 * MATCH_TOLERANCE:
				raise SystemExit("face_shade: %s and %s are too close on the screen to tell apart" % (a["name"],
					b["name"]))
	return out


def expected_floor(s, depth, rule):
	"""The floor's quads' words but their corners: its colour lit flat by set 4 and level 0's table, every
	corner of it nearer than the cue's near distance (checked here). Each quad is sorted by its own corners, in
	sort lists 0 to the far edge's, so the CMDGRDA it may have is a set: one table by mic3d.h's rule."""
	sets = light_sets(s)
	identity = [[FIX16_ONE, 0, 0], [0, FIX16_ONE, 0], [0, 0, FIX16_ONE]]
	colr = flat_color(s["FLOOR_COLR"], identity, sets[4], (0, -FIX16_ONE, 0), turned=(rule != "unturned"))
	far_key = depth.key(s["FLOOR_FAR_Z"] * FIX16_ONE)
	if far_key >= depth.k0:
		raise SystemExit("face_shade: the floor's far edge (sort list %d) is not before the cue's near list %d"
			% (far_key, depth.k0))
	grdas = set(depth.grda(k, clamped=(rule != "unclamped")) for k in range(far_key + 1))
	return {"COLR": colr, "GRDA": grdas, "PMOD_SET": PMOD_GOURAUD}


def run_disc(args, cue, out):
	"""A disc on the emulator. Returns its dump."""
	run = framecheck.resolve_run(args)
	out.mkdir(parents=True, exist_ok=True)
	code, _, stderr = framecheck.run_emulator(run, str(cue), FRAMES, out / "frame.png", None, out / "dump",
		extra_args=[])
	if code not in (0, 1):
		print("face_shade: %s on %s, exit %d\n%s" % (run.kind, cue, code, stderr))
		sys.exit(2)
	return chipcheck.read_dump("face_shade", out, stderr)


def check(s, vram, faces, floor):
	"""The command list against the faces' and the floor's words. Returns FAIL lines and the ok lines."""
	fails, oks = [], []
	walked, broken = chipcheck.walk_list(vram)
	if broken:
		fails.append("FAIL VDP1 list: %s" % broken)
	found = {f["name"]: [] for f in faces}
	floor_tables = []
	for t, _ in walked:
		if t < projection.FIRST_TABLE:
			continue
		v = [(chipcheck.table_sword(vram, t, "X" + l), chipcheck.table_sword(vram, t, "Y" + l)) for l in LETTERS]
		mx, my = sum(p[0] for p in v) / CORNERS, sum(p[1] for p in v) / CORNERS
		if my > s["FLOOR_SCREEN_Y"]:
			floor_tables.append(t)
			continue
		near = [f for f in faces if abs(f["centre"][0] - mx) <= MATCH_TOLERANCE and
			abs(f["centre"][1] - my) <= MATCH_TOLERANCE]
		if len(near) != 1:
			fails.append("FAIL table %d, middle (%.1f, %.1f), is no face of face_shade.h" % (t, mx, my))
			continue
		found[near[0]["name"]].append(t)
	for f in faces:
		tables = found[f["name"]]
		if len(tables) != 1:
			fails.append("FAIL %s is in the list %d times" % (f["name"], len(tables)))
			continue
		bad = []
		for field, value in f["words"].items():
			mask = 0xFFFF & ~(projection.CTRL_JP_MASK if field == "CTRL" else 0)
			got = chipcheck.table_word(vram, tables[0], field)
			if got & mask != value & mask:
				bad.append("CMD%s 0x%04X, expected 0x%04X" % (field, got & mask, value & mask))
		if bad:
			fails.append("FAIL %s, table %d: %s" % (f["name"], tables[0], "; ".join(bad)))
		else:
			oks.append("ok   %s: table %d, CMDCOLR 0x%04X, CMDGRDA 0x%04X%s" % (f["name"], tables[0],
				f["words"]["COLR"], f["words"]["GRDA"], "" if f["key"] is None else ", sort list %d" % f["key"]))
	if not floor_tables:
		fails.append("FAIL the floor cut by the near plane has no quad in the list")
	for t in floor_tables:
		colr, grda = chipcheck.table_word(vram, t, "COLR"), chipcheck.table_word(vram, t, "GRDA")
		pmod = chipcheck.table_word(vram, t, "PMOD")
		if colr != floor["COLR"] or grda not in floor["GRDA"] or not pmod & floor["PMOD_SET"]:
			fails.append("FAIL the floor's quad, table %d: CMDCOLR 0x%04X, CMDGRDA 0x%04X, CMDPMOD 0x%04X; expected "
				"0x%04X, %s and the Gouraud bit" % (t, colr, grda, pmod, floor["COLR"],
				" or ".join("0x%04X" % g for g in sorted(floor["GRDA"]))))
		else:
			oks.append("ok   the floor's quad, table %d: CMDCOLR 0x%04X, CMDGRDA 0x%04X" % (t, colr, grda))
	return fails, oks


def main(argv):
	parser = argparse.ArgumentParser(description="Check libmic3d's faces lit flat and depth cued (#574).")
	parser.add_argument("build", help="the sdk's build folder")
	parser.add_argument("--control", action="store_true", help="run the two controls, which must fail")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output folder (default: <build>/tests/mic3d/face_shade[_control])")
	args = parser.parse_args(argv)

	s = chipcheck.read_scene(str(HERE / "face_shade.h"))
	depth = Depth(s)
	print("face_shade: near plane %d, far plane %d (fix16), depth scale %d, offset %d; cue sort lists %d.., step %d"
		% (depth.near, depth.far, depth.scale, depth.offset, depth.k0, depth.step))
	discs = pathlib.Path(args.build) / "tests" / "mic3d"
	out = pathlib.Path(args.out) if args.out else discs / ("face_shade_control" if args.control else "face_shade")

	if not args.control:
		faces = expected_faces(s, depth, None)
		dump = run_disc(args, discs / (DISC + ".cue"), out)
		fails, oks = check(s, dump["vdp1-vram"], faces, expected_floor(s, depth, None))
		for line in oks + fails:
			print(line)
		print("face_shade: failed" if fails else "face_shade: passed")
		return 1 if fails else 0

	# Each control must fail mic3d.h's check, and give what its own rule gives: so it changed what it says.
	failed = False
	for rule, disc in CONTROLS.items():
		dump = run_disc(args, discs / (disc + ".cue"), out / rule)
		vram = dump["vdp1-vram"]
		right, _ = check(s, vram, expected_faces(s, depth, None), expected_floor(s, depth, None))
		own, _ = check(s, vram, expected_faces(s, depth, rule), expected_floor(s, depth, rule))
		if right and not own:
			print("ok   control %s: fails mic3d.h's check in %d places and gives its own rule's words" % (rule,
				len(right)))
			for line in right:
				print("       " + line)
		else:
			failed = True
			print("FAIL control %s: %s" % (rule, "passes mic3d.h's check" if not right else
				"does not give its own rule's words:"))
			for line in own:
				print("       " + line)
	print("face_shade: controls failed as they must" if not failed else "face_shade: a control did not fail")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
