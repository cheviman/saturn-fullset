# Name:         projection.py
# Description:  A scene of meshes projected in floating point, by libmic3d's own rules as its API states
#               them (#109): the screen vertices, the culls (back face, near, far, off screen), the sort into
#               depth lists and the order of the command list, and each face's command table; with lights
#               (#110), the Gouraud table libmic3d works out for each face. It never reads libmic3d's
#               output; mic3d.py (#109) and the model checks of #85 and #86 compare against it.
# Version:      0.2.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos
#
# libmic3d computes in fix16 and floors to whole pixels and whole sort lists; this computes in floating
# point. Where the two could fall on different sides of a decision (a vertex at a screen edge, a face
# almost edge-on, a depth at a sort list's boundary), the projection does not guess: it raises
# Undecidable naming the face and the decision, and the scene is what has to change.

import itertools
import math

# angle_t (gamemath/angle.h): 65536 a turn.
ANGLE_TURN = 65536
# libmic3d's screen (mic3d.h SCREEN_WIDTH, SCREEN_HEIGHT): 352x224, the origin at its centre.
SCREEN_WIDTH = 352
SCREEN_HEIGHT = 224
# The command tables libmic3d's preamble puts first (render.c ORDER_*): system clip, local coordinates,
# the clear polygon that calls the sorted list, the end. The sorted tables start at FIRST_TABLE.
TABLE_SYSTEM_CLIP = 0
TABLE_LOCAL = 1
TABLE_SUBR = 2
TABLE_END = 3
FIRST_TABLE = 4
# libmic3d's sort types (mic3d/types.h sort_type_t); BFR falls to the default, the centre.
SORT_BFR, SORT_MIN, SORT_MAX, SORT_CENTER = 0, 1, 2, 3
PLANE_DOUBLE = 1
# VDP1 User's Manual (ST-013-R3), CMDCTRL: JP bits 14-12; Dir bits 5-4 (bit 4 horizontal flip, bit 5
# vertical). CMDPMOD: Pclp bit 11 = 1 skips the pre-clipping.
CTRL_JP_MASK = 0x7000
CTRL_JP_CALL = 0x2000
CTRL_JP_RETURN = 0x3000
CTRL_FLIP_H = 0x0010
CTRL_FLIP_V = 0x0020
PMOD_PRECLIP_DISABLE = 0x0800
# VDP1 User's Manual (ST-013-R3): CMDLINK, CMDSRCA and CMDGRDA count in 8 bytes; a table is 0x20 bytes.
ADDRESS_UNIT = 8
TABLE_SIZE = 0x20
# How far libmic3d's fix16 can be from this projection before the floor to whole units: a screen
# coordinate, in pixels (the dot products and the division keep 16 fraction bits, so the error is a few
# 1/65536 of the coordinate's terms), and a depth, as a share of it plus a constant (-1 / (far - near)
# held in 16 fraction bits: about 1/187 of a step at far 352, 0.3 %).
#? The slacks are bounds worked out from the fix16 steps, not measured: a scene that sits within them
#? of a decision is refused, so a slack too small shows as a failed check, never as a wrong pass.
VERTEX_SLACK = 0.1
DEPTH_SLACK_SHARE = 0.003
DEPTH_SLACK = 0.02
# Two faces whose order hangs on undecidable depths: at most this many combinations are tried.
MAX_COMBINATIONS = 4096
# A Gouraud table's channel: 5 bits, 0..31 (VDP1 User's Manual ST-013-R3, Gouraud Shading Processing,
# page 64, Table 5.3: 00H darkens by 10H, 1FH brightens by 0FH).
CHANNEL_MAX = 31
CHANNEL_WRAP = 32


class Undecidable(Exception):
	"""A decision of libmic3d's pipeline that the fix16 and the float projection could take differently."""


def angle_radians(angle):
	return (angle % ANGLE_TURN) * 2.0 * math.pi / ANGLE_TURN


def _sub(a, b):
	return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]


def _cross(a, b):
	return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def _dot(a, b):
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _normalize(a):
	n = math.sqrt(_dot(a, a))
	return [a[0] / n, a[1] / n, a[2] / n]


def mat_mul(a, b):
	return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def mat_vec(m, v):
	return [_dot(m[0], v), _dot(m[1], v), _dot(m[2], v)]


def rot_x(angle):
	"""The rotation fix16_mat33_x_rotate multiplies on the right: y' = c y - s z, z' = s y + c z."""
	c, s = math.cos(angle_radians(angle)), math.sin(angle_radians(angle))
	return [[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]]


def rot_y(angle):
	"""The rotation fix16_mat33_y_rotate multiplies on the right: x' = c x + s z, z' = -s x + c z."""
	c, s = math.cos(angle_radians(angle)), math.sin(angle_radians(angle))
	return [[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]]


def look_at(position, target, up):
	"""The camera matrix camera_lookat then camera_moveto leave: the rows are right, up and forward, with
	forward pointing from the target to the camera (the camera looks down -Z), and the translation takes
	the camera's position to the origin. Returns (rotation, translation)."""
	forward = _normalize(_sub(position, target))
	right = _normalize(_cross(up, forward))
	true_up = _cross(forward, right)
	rotation = [right, true_up, forward]
	translation = [-_dot(row, position) for row in rotation]
	return rotation, translation


def view_distance(fov_angle, screen_width=SCREEN_WIDTH):
	"""The textbook distance from the eye to the screen for a horizontal field of view: half the width
	over the tangent of half the angle."""
	#? libmic3d multiplies by the tangent instead (math3d.c, math3d_view_distance_calc); the two agree at
	#? 90 degrees only, and a scene at any other angle is refused here until #137 settles it.
	if fov_angle != ANGLE_TURN // 4:
		raise Undecidable("field of view 0x%04X: libmic3d's view distance and the textbook one agree "
			"only at 90 degrees (0x4000)" % fov_angle)
	return (screen_width / 2.0) / math.tan(angle_radians(fov_angle) / 2.0)


def near_far(distance, near_level, far_level):
	"""render_near_level_set: near = distance / 2^(level + 1), the level clamped to 0..7; render_far_level_set:
	far = distance * 2^level, the level clamped to 0..3 (render.c, NEAR_LEVEL_*, FAR_LEVEL_*)."""
	near = distance / (1 << min(max(near_level + 1, 1), 8))
	far = distance * (1 << min(max(far_level, 0), 3))
	return near, far


def vertex_colors(normals, rotation, lights):
	"""The colour libmic3d's lighting gives each vertex (light.c __light_transform, #110): the normal n
	turned as the points are, R n; each light's reach max(0, -dir . R n), so a vertex turned away from a
	light gets nothing from it and takes nothing from the others; each channel the lights' colours times
	their reaches, summed and kept in 0..CHANNEL_MAX. lights: the lights on, [{"dir": (x, y, z) the way the
	light travels, a unit vector, "color": (r, g, b) each 0..31}].

	Returns one {"rgb": the channels kept in 0..CHANNEL_MAX, "sum": before that, "away": True when no light
	reaches the vertex, "wrapped": the channels a lighting with neither the reach nor the channel kept,
	floored to 5 bits, would give} a normal; "wrapped" is what a control puts in VDP1 VRAM."""
	out = []
	for n in normals:
		turned = mat_vec(rotation, n)
		facing = [-_dot(light["dir"], turned) for light in lights]
		reach = [max(0.0, f) for f in facing]
		sums = tuple(sum(light["color"][c] * r for light, r in zip(lights, reach)) for c in range(3))
		signed = tuple(sum(light["color"][c] * f for light, f in zip(lights, facing)) for c in range(3))
		out.append({"rgb": tuple(min(max(s, 0.0), CHANNEL_MAX) for s in sums), "sum": sums,
			"away": all(r == 0.0 for r in reach),
			"wrapped": tuple(math.floor(s) % CHANNEL_WRAP for s in signed)})
	return out


def _floor_range(value, slack):
	"""The whole numbers libmic3d's floor can give for a value known within slack."""
	return range(math.floor(value - slack), math.floor(value + slack) + 1)


def _decide(name, what, outcomes):
	"""One outcome, or Undecidable naming the face and the decision."""
	outcomes = set(outcomes)
	if len(outcomes) != 1:
		raise Undecidable("%s: %s could go either way: %s" % (name, what, sorted(outcomes)))
	return outcomes.pop()


def _clip_flags(name, corner, x, y):
	"""libmic3d's clip flags of one screen point (render.c _clip_flags_lrtb_calculate), as (left, right,
	top, bottom): x < -W/2, x > W/2, y < -H/2, y > H/2, on the whole pixel libmic3d floors to."""
	half_w, half_h = SCREEN_WIDTH // 2, SCREEN_HEIGHT // 2
	return _decide(name, "corner %s's clip flags (%.2f, %.2f)" % (corner, x, y),
		((xi < -half_w, xi > half_w, yi < -half_h, yi > half_h)
			for xi in _floor_range(x, VERTEX_SLACK) for yi in _floor_range(y, VERTEX_SLACK)))


def _back_facing(name, pts):
	"""libmic3d's back face test (render.c _pipeline_backface_cull_test): with a = C - A and b = B - A on
	the screen, the face is culled when a.x * b.y - a.y * b.x <= 0. Each coordinate may be a pixel off
	(the floor) plus the slack, so the sign is taken only when the product is past that error."""
	ax, ay = pts[2][0] - pts[0][0], pts[2][1] - pts[0][1]
	bx, by = pts[1][0] - pts[0][0], pts[1][1] - pts[0][1]
	z = ax * by - ay * bx
	e = 2.0 * (1.0 + VERTEX_SLACK)  # a difference of two floored coordinates
	bound = e * (abs(ax) + abs(ay) + abs(bx) + abs(by)) + 2.0 * e * e
	if abs(z) <= bound:
		raise Undecidable("%s: back face test could go either way (%.1f within %.1f)" % (name, z, bound))
	return z < 0


def _depth_buckets(zn):
	return _floor_range(zn, abs(zn) * DEPTH_SLACK_SHARE + DEPTH_SLACK)


def project(scene):
	"""scene: {"fov", "near_level", "far_level", "sort_count", "camera": (position, target, up),
	"gst_vram", "textures": [(vram offset, width, height)], "meshes": [{"name", "points": [(x, y, z)],
	"rotation": 3x3, "translation": (x, y, z), "polygons": [{"name", "indices", "sort", "plane",
	"textured", "ctrl", "pmod", "colr", "texture_slot", "shading_slot"}]}]}; optional (#110) "lighting":
	{"vram": where libmic3d puts its Gouraud tables (light_gst_set), "lights": vertex_colors's lights},
	given when lighting is on, and each mesh's "normals": [(x, y, z)] one a point.

	Returns {"faces": the drawn faces in the order the VDP1 reads them, each {"name", "table", "link"
	(the next table, None for the last), "ctrl", "pmod", "colr", "srca", "size" (None when untextured),
	"grda", "vertices": [(x, y)] * 4, "depth", "gouraud": None, or with lights on the table libmic3d
	works out, vertex_colors's entries for corners A, B, C and D}, "culled": {"back face", "near", "far",
	"off screen": [face names]}, "subr_link": the first face's table, "lit": True when libmic3d writes
	its own Gouraud tables, one a drawn face in table order}. With lighting on and no light on, libmic3d
	lights nothing (light.c: light_count 0), so every face keeps its own shading slot."""
	distance = view_distance(scene["fov"])
	near, far = near_far(distance, scene["near_level"], scene["far_level"])
	scale = scene["sort_count"] - 1
	cam_r, cam_t = look_at(*scene["camera"])
	lighting = scene.get("lighting")
	lit = bool(lighting and lighting["lights"])

	culled = {"back face": [], "near": [], "far": [], "off screen": []}
	allocated = []  # the faces in the order render_mesh_xform allocates their tables and sort entries
	for mesh in scene["meshes"]:
		view_r = mat_mul(cam_r, mesh["rotation"])
		view_t = [a + b for a, b in zip(mat_vec(cam_r, mesh["translation"]), cam_t)]
		colors = vertex_colors(mesh["normals"], mesh["rotation"], lighting["lights"]) if lit else None
		screen, depth = [], []
		for p in mesh["points"]:
			v = [a + b for a, b in zip(mat_vec(view_r, p), view_t)]
			# _perspective_transform: x = (d / z) * x, y = -(d / z) * y; z negative in front.
			screen.append((distance / v[2] * v[0], -distance / v[2] * v[1]))
			# _depth_normalize: (-z - near) / (far - near), scaled to the sort lists 0..scale.
			depth.append(scale * (-v[2] - near) / (far - near))
		for poly in mesh["polygons"]:
			name = "%s %s" % (mesh["name"], poly["name"])
			idx = poly["indices"]
			pts = [screen[i] for i in idx]
			if poly["plane"] != PLANE_DOUBLE and _back_facing(name, pts):
				culled["back face"].append(name)
				continue
			zs = [depth[i] for i in idx]
			# A face with a corner before the near plane goes whole (#112): min depth < 0.
			if _decide(name, "near plane", (b < 0 for b in _depth_buckets(min(zs)))):
				culled["near"].append(name)
				continue
			if _decide(name, "far level", (b > scale for b in _depth_buckets(max(zs)))):
				culled["far"].append(name)
				continue
			sides = [_clip_flags(name, "ABCD"[k], *pts[k]) for k in range(4)]
			# and_flags: a side every corner is past culls the face; or_flags: any corner past any side.
			and_flags = [all(s[j] for s in sides) for j in range(4)]
			or_flags = [any(s[j] for s in sides) for j in range(4)]
			if any(and_flags):
				culled["off screen"].append(name)
				continue
			if poly["sort"] == SORT_MIN:
				keys = set(min(c) for c in itertools.product(*(_depth_buckets(z) for z in zs)))
			elif poly["sort"] == SORT_MAX:
				keys = set(max(c) for c in itertools.product(*(_depth_buckets(z) for z in zs)))
			else:
				# _depth_center_calculate: (z[A] + z[C]) >> 1, the arithmetic shift a floor.
				keys = set((a + c) >> 1 for a in _depth_buckets(zs[0]) for c in _depth_buckets(zs[2]))
			ctrl, pmod = poly["ctrl"], poly["pmod"]
			order = [0, 1, 2, 3]
			if not any(or_flags):
				pmod |= PMOD_PRECLIP_DISABLE
			else:
				# _pipeline_polygon_orient: corner A off screen to a side swaps A-B and D-C and flips
				# horizontally; off the top or bottom swaps A-D and B-C and flips vertically; both tests
				# read corner A's flags from before either swap.
				lr_a, tb_a = sides[0][0] or sides[0][1], sides[0][2] or sides[0][3]
				if lr_a:
					order = [order[1], order[0], order[3], order[2]]
					ctrl ^= CTRL_FLIP_H
				if tb_a:
					order = [order[3], order[2], order[1], order[0]]
					ctrl ^= CTRL_FLIP_V
			face = {"name": name, "ctrl": ctrl, "pmod": pmod, "colr": poly["colr"],
				"srca": None, "size": None,
				"grda": (scene["gst_vram"] // ADDRESS_UNIT + poly["shading_slot"]) & 0xFFFF,
				"vertices": [pts[k] for k in order], "keys": sorted(keys), "gouraud": None}
			if lit:
				# _polygon_process: the next table libmic3d's own (one a face drawn, in the order the faces
				# are allocated), with the colours of the corners as the orientation left them.
				slot = len(allocated)
				face["grda"] = (lighting["vram"] // ADDRESS_UNIT + slot) & 0xFFFF
				face["gouraud"] = [colors[idx[k]] for k in order]
			if poly["textured"]:
				offset, width, height = scene["textures"][poly["texture_slot"]]
				# VDP1 User's Manual (ST-013-R3): CMDSRCA the address / 8; CMDSIZE the width / 8 in bits
				# 13-8 and the height in bits 7-0.
				face["srca"] = offset // ADDRESS_UNIT
				face["size"] = (width // 8) << 8 | height
			allocated.append(face)

	for i, face in enumerate(allocated):
		face["table"] = FIRST_TABLE + i
	order = _sort_order(allocated)
	faces = [allocated[i] for i in order]
	for i, face in enumerate(faces):
		face["link"] = faces[i + 1]["table"] if i + 1 < len(faces) else None
		face["depth"] = face.pop("keys")
	if faces:
		# render_end: the last table returns from the clear polygon's call.
		faces[-1]["ctrl"] = (faces[-1]["ctrl"] & ~CTRL_JP_MASK) | CTRL_JP_RETURN
	return {"faces": faces, "culled": culled, "subr_link": faces[0]["table"] if faces else None,
		"near": near, "far": far, "distance": distance, "lit": lit}


def _sort_order(faces):
	"""libmic3d's sort (sort.c): each face goes to the head of its depth's list, and the lists are read from
	the deepest to depth 0, so the farther face first and, at one depth, the face put in last first. With
	depths that could go either way, every combination must give the same order."""
	choices = [f["keys"] for f in faces]
	count = 1
	for c in choices:
		count *= len(c)
	if count > MAX_COMBINATIONS:
		raise Undecidable("%d faces' depths are undecidable together: too many combinations" % sum(
			1 for c in choices if len(c) > 1))
	orders = set()
	for combo in itertools.product(*choices):
		orders.add(tuple(sorted(range(len(faces)), key=lambda i: (-combo[i], -i))))
	if len(orders) != 1:
		loose = [f["name"] for f in faces if len(f["keys"]) > 1]
		raise Undecidable("the sort order hangs on depths that could go either way: %s" % ", ".join(loose))
	return list(orders.pop())
