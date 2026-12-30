# Name:         projection.py
# Description:  A scene of meshes projected in floating point, by libmic3d's own rules as its API states
#               them (#109): the screen vertices, the culls (back face, near, far, off screen), the sort into
#               depth lists and the order of the command list, and each face's command table; with lights
#               (#110), the Gouraud table libmic3d works out for each face; a face across the near plane cut
#               by it and by the guard planes, the quads left of it and their colours (#112), and a face in
#               front with a corner past the VDP1's coordinates cut by the guard planes the same way (#142);
#               an unlit Gouraud face libmic3d turns, with its table turned the same way (#143); with the
#               orthographic camera (#145), the same cuts by its own guard planes, x and y within +-G / s, and
#               its projection s x, -s y; a command table of the program's own put in the sort by
#               render_cmdt_insert, turned as a face is and, with Gouraud on, its table turned with it (#312);
#               a textured face near the eye drawn as pieces of its character, each a face of its own (#147);
#               a cut textured face's first quad on two of the face's sides (#1227, #1230).
#               In any display mode (#111, display_mode): the VDP1's screen, its dots' shape, the rows its erase
#               doesn't reach and the screen's dots a frame's dot covers, all from the two manuals' tables.
#               It never reads libmic3d's output; mic3d.py (#109) and the model checks of #85 and #86 compare
#               against it.
# Version:      0.12.0
# Created:      21-11-2026
# Modified:     30-12-2026 (0.12.0: the same quads for a textured face cut by one plane alone, #1230),
#               30-12-2026 (0.11.0: the quads of a textured face cut by both planes, #1227),
#               24-12-2026 (0.10.0: the pieces a caller picks face by face, #959),
#               18-12-2026 (0.9.1: the back face test of a whole quad by its area, #889)
# Author:       Sebastian Toyos
#
# libmic3d computes in fix16 and floors to whole pixels and whole sort lists; this computes in floating
# point. Where the two could fall on different sides of a decision (a vertex at a screen edge, a face
# almost edge-on, a depth at a sort list's boundary), the projection does not guess: it raises
# Undecidable naming the face and the decision, and the scene is what has to change.

import itertools
import math
import struct

# angle_t (gamemath/angle.h): 65536 a turn.
ANGLE_TURN = 65536
# gamemath's sine table (fix16_trig.c, fix16_sin.inc FIX16_LUT_SIN_TABLE_COUNT): 1024 entries a turn, so a
# point every 64 angle_t; an angle between two falls to the one below (_convert shifts it right).
# math3d.c's clamp of the field of view, MIN_FOV_ANGLE and MAX_FOV_ANGLE: DEG2ANGLE(20.0f) and
# DEG2ANGLE(120.0f), which the cast to angle_t truncates (gamemath/angle.h).
FOV_MIN = ANGLE_TURN * 20 // 360
FOV_MAX = ANGLE_TURN * 120 // 360
# The screen of a scene that names no mode: 352x224, the origin at its centre.
SCREEN_WIDTH = 352
SCREEN_HEIGHT = 224
# The VDP2's TVMD (ST-058-R2, pp. 16-17): HRESO's dots, 4 and up the exclusive monitor's, 480 lines; VRESO's
# lines, 256 for a PAL TV; LSMD's interlace, where double density has twice the lines.
HRESO_DOTS = (320, 352, 640, 704, 320, 352, 640, 704)
HRESO_EXCLUSIVE = 4
EXCLUSIVE_LINES = 480
VRESO_LINES = (224, 240, 256)
VRESO_256 = 2
LSMD_NONE, LSMD_SINGLE, LSMD_DOUBLE = 0, 2, 3
# The VDP1's frame buffer by the mode (ST-013-R3, Table 4.2, p. 37): 16 bits a dot at 320 and 352, 8 at 640 and 704.
# On the exclusive monitor, its HDTV mode: 320x240 (31KC) or 352x240 (HDTV) in 16 bits, where each colour takes 2x2
# of the screen's dots, giving pixel dimensions matching 320 x 240 (31KC) and 352 x 240 (HDTV) under standard mode
# (Table 1.2's notes, p. 14): 640x480 and 704x480, so at 320x480 and 352x480 a frame buffer's dot is one wide.
EXCLUSIVE_ROWS = 240
EXCLUSIVE_WIDE = (640, 704)
# The V-blank erase (ST-013-R3, pp. 48-49): the dots it has time for are (the raster's - 200) x (the field's rasters
# - the rasters displayed), from Table 4.4; the dots an area takes, (X3 - X1 + 1) x (Y3 - Y1 + 1) x 8, X1 and X3
# being EWLR's and EWRR's values, 8 dots each in 16 bits and 16 in 8 bits (p. 47), so 640 and 704 take what 320
# and 352 do. Table 4.5 lists the first for each mode (checked below).
ERASE_RASTER_DOTS = {320: 1708, 352: 1820}
ERASE_RASTER_OVERHEAD = 200
ERASE_FIELD_RASTERS = {False: 263, True: 313}
ERASE_AREA_UNIT = 8
TABLE_4_5 = {(False, 320, 224): 58812, (False, 320, 240): 34684, (False, 352, 224): 63180, (False, 352, 240): 37260,
	(True, 320, 224): 134212, (True, 320, 240): 110084, (True, 320, 256): 85956, (True, 352, 224): 144180,
	(True, 352, 240): 118260, (True, 352, 256): 92340}
#? Table 4.5 is "in Non-Interlace Display". Two interlaced fields share a raster, so a field has half a raster less
#? than Table 4.4's, which neither manual says: a whole one less is taken, which leaves rows to the polygon that the
#? erase may reach and never the other way around.
ERASE_INTERLACED_RASTERS = -1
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
CTRL_JP_ASSIGN = 0x1000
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
# The near plane's own slack, narrower than DEPTH_SLACK, which a face's pieces (#147) need, their corners being
# closer together than a mesh's: how far before or past it, in fix16 steps of its depth before it is scaled to
# the sort lists, libmic3d can be. The depth's scale is held in 16 bits, but at the plane that error is of both
# terms, (-scale z) and (scale near), and cancels; what is left is a step from each of the two products, and
# one more for the point itself, whose own steps the scale, 1 / (far - near), makes smaller.
NEAR_SLACK_STEPS = 3
# A face's corners, A to D.
CORNERS = 4
# Two faces whose order hangs on undecidable depths: at most this many combinations are tried.
MAX_COMBINATIONS = 4096
# A Gouraud table's channel: 5 bits, 0..31 (VDP1 User's Manual ST-013-R3, Gouraud Shading Processing,
# page 64, Table 5.3: 00H darkens by 10H, 1FH brightens by 0FH).
CHANNEL_MAX = 31
CHANNEL_WRAP = 32
# The near clip (#112, render.c): a face with a corner before the near plane is cut by it and by four guard
# planes that keep every corner within the VDP1's vertex coordinates, 11 bits of two's complement,
# -1024..1023 (VDP1 User's Manual ST-013-R3, §6.7 CMDXA~CMDYD, page 105), one pixel inside for the floor.
VDP1_VERTEX_MAX = 1023
VDP1_VERTEX_MIN = -VDP1_VERTEX_MAX - 1
CLIP_GUARD = VDP1_VERTEX_MAX - 1
# CMDPMOD colour calculation bit 2, Gouraud shading on (ST-013-R3, §6.4 Color Calculation, page 93): a cut
# face's quads with it need tables of their own, libmic3d's.
PMOD_GOURAUD = 0x0004
# A Gouraud table's entry: 5 bits a channel, red 4-0, green 9-5, blue 14-10 (page 64, Table 5.3).
CHANNEL_BITS = 5
CHANNEL_MASK = 0x1F
# How close a corner may come to a clip plane, in world units, before fix16 and float could keep it on
# different sides: libmic3d's view-space points carry a few 1/65536 of error.
#? A bound, like the slacks above: a scene within it is refused, never passed wrong.
CLIP_SLACK = 0.01
# How far, in dots, libmic3d's screen point of a cut face's corner can be from the model's: it floors to a whole dot, and
# fix16 moves it by less than the other half.
CUT_DOT_SLACK = 1.5
# The CPU's divider (SH7604 Hardware Manual, division unit): libmic3d's fix16 quotient d / z must fit 32
# bits, so |z| must be past d / 32768.
DIVIDE_LIMIT = 32768
# fix16: 16 fraction bits.
FIX16_ONE = 65536


class Undecidable(Exception):
	"""A decision of libmic3d's pipeline that the fix16 and the float projection could take differently."""


def _float32(value):
	return struct.unpack("f", struct.pack("f", value))[0]


def ortho_dividend(width, height):
	"""What render_orthographic_set (#145) divides by its scale, as a raw fix16: the width times the width over the
	height, taken in float and rounded by FIX16 to the nearest 1/65536, in the dots of 320 and 352 (#111)."""
	return round(_float32(width * _float32(width / height)) * FIX16_ONE)


def display_mode(pal, hreso, vreso, lsmd):
	"""A display mode the VDP2 allows (ST-058-R2, pp. 16-17) and what the VDP1 draws in it, from the manuals'
	figures alone (the tables above), by TVMD's fields: {"pal", "display": the frame's (width, height), "width",
	"height": the VDP1's screen, double density's two fields together, "unit": that screen's (width, height) in dots
	of the shape they have at 320 and 352 with no interlace, "dots": how many of its dots one of those is across and
	down, (2, 1) at 640, "byte": an 8-bit frame buffer, "hdtv": the VDP1's HDTV mode, "doubled": the frame's dots each
	of the VDP1's covers across and down, "erased": the rows of its screen from the top that its erase reaches for
	certain, its height when it's all of them, "interlace": in words}. None for a combination the manuals don't allow."""
	if hreso >= HRESO_EXCLUSIVE:
		# No interlace, and VRESO is ignored (p. 17), so one value of it stands for all.
		if pal or vreso or lsmd != LSMD_NONE:
			return None
		display = (HRESO_DOTS[hreso], EXCLUSIVE_LINES)
		width = HRESO_DOTS[hreso % 2]
		# In HDTV mode the frame buffer cannot be erased or written while it is being displayed (p. 48), and
		# the V-blank erase is the program's to turn on: nothing is erased for certain.
		return {"pal": False, "display": display, "width": width, "height": EXCLUSIVE_ROWS,
			"unit": (width, EXCLUSIVE_ROWS), "dots": (1, 1), "byte": False, "hdtv": True, "interlace": "",
			"doubled": (display[0] * 2 // EXCLUSIVE_WIDE[hreso % 2], EXCLUSIVE_LINES // EXCLUSIVE_ROWS), "erased": 0}
	if (vreso == VRESO_256 and not pal) or lsmd not in (LSMD_NONE, LSMD_SINGLE, LSMD_DOUBLE):
		return None
	width, lines = HRESO_DOTS[hreso], VRESO_LINES[vreso]
	unit_width = HRESO_DOTS[hreso % 2]
	dots = (width // unit_width, 2 if lsmd == LSMD_DOUBLE else 1)
	rasters = ERASE_FIELD_RASTERS[bool(pal)] + (ERASE_INTERLACED_RASTERS if lsmd != LSMD_NONE else 0)
	budget = (ERASE_RASTER_DOTS[unit_width] - ERASE_RASTER_OVERHEAD) * (rasters - lines)
	if lsmd == LSMD_NONE:
		assert budget == TABLE_4_5[(bool(pal), unit_width, lines)]
	# X1 is 0 and X3 the width's, so a row takes one unit more than the width.
	rows = min(budget // ((unit_width // ERASE_AREA_UNIT + 1) * ERASE_AREA_UNIT), lines)
	return {"pal": bool(pal), "display": (width, lines * dots[1]), "width": width, "height": lines * dots[1],
		"unit": (unit_width, lines), "dots": dots, "byte": width != unit_width, "hdtv": False, "doubled": (1, 1),
		"erased": rows * dots[1], "interlace": {LSMD_NONE: "", LSMD_SINGLE: " single-density interlace",
			LSMD_DOUBLE: " double-density interlace"}[lsmd]}


# 352x224 with no interlace on an NTSC TV: a scene's mode when it names none.
DEFAULT_MODE = display_mode(0, 1, 0, LSMD_NONE)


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
	over the tangent of half the angle, as math3d_view_distance_calc works it out since #137.

	libmic3d takes the half angle's sine and cosine between the points of its table (math3d.c, #1210), within
	0.0096 % of this. libmic3d also clamps the field of view to 20..120 degrees
	(math3d.c, MIN_FOV_ANGLE, MAX_FOV_ANGLE), and an angle outside is refused too."""
	if not FOV_MIN <= fov_angle <= FOV_MAX:
		raise Undecidable("field of view 0x%04X: outside the 0x%04X..0x%04X libmic3d clamps it to"
			% (fov_angle, FOV_MIN, FOV_MAX))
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


def _clip_flags(name, corner, x, y, mode=DEFAULT_MODE):
	"""libmic3d's clip flags of one screen point (render.c _outcode_sides), as (left, right,
	top, bottom): x < -W/2, x > W/2, y < -H/2, y > H/2, on the whole pixel libmic3d floors to, W and H the mode's
	(#111)."""
	half_w, half_h = mode["width"] // 2, mode["height"] // 2
	return _decide(name, "corner %s's clip flags (%.2f, %.2f)" % (corner, x, y),
		((xi < -half_w, xi > half_w, yi < -half_h, yi > half_h)
			for xi in _floor_range(x, VERTEX_SLACK) for yi in _floor_range(y, VERTEX_SLACK)))


def _back_facing(name, pts):
	"""libmic3d's back face test (render.c _face_backface_cull_test, #889): the whole quad's side on the
	screen, culled when twice its signed area, (C - A) x (D - B), is >= 0. That is the sum of
	x_i y_(i+1) - x_(i+1) y_i over its four corners, the test of a cut face, so _back_facing_cut takes it,
	with its error bound. (Up to #889 it was the triangle A B C's alone, which dropped a quad whose corners are
	not in one plane while the quad drawn from all four faced the eye.)"""
	return _back_facing_cut(name, pts)


def _past_vertex_range(name, pts):
	"""render.c _vertex_range_test (#142): True when a corner's coordinate, on the whole pixel
	libmic3d floors it to, is outside the VDP1's VDP1_VERTEX_MIN..VDP1_VERTEX_MAX. A coordinate past
	int16_t's range, which libmic3d holds at its end (_screen_coord_calculate), is outside too. One
	coordinate surely outside decides it; with none, every one must be surely inside."""
	inside = [set(VDP1_VERTEX_MIN <= f <= VDP1_VERTEX_MAX for f in _floor_range(c, VERTEX_SLACK))
		for p in pts for c in p]
	if any(s == {False} for s in inside):
		return True
	if all(s == {True} for s in inside):
		return False
	raise Undecidable("%s: a corner on the edge of the VDP1's coordinates %s could go either way: %s"
		% (name, (VDP1_VERTEX_MIN, VDP1_VERTEX_MAX), pts))


def _depth_buckets(zn):
	return _floor_range(zn, abs(zn) * DEPTH_SLACK_SHARE + DEPTH_SLACK)


def _before_near(name, zn, scale):
	"""Whether a corner is before the near plane, zn its depth in sort lists, 0 to scale: libmic3d's floor of it
	is below 0, with NEAR_SLACK_STEPS and the depth scale's own error either way."""
	slack = abs(zn) * DEPTH_SLACK_SHARE + NEAR_SLACK_STEPS * scale / FIX16_ONE
	return _decide(name, "near plane", (b < 0 for b in _floor_range(zn, slack)))


def _front_buckets(zn):
	"""_depth_buckets of a corner decided not to be before the near plane (_before_near)."""
	return [b for b in _depth_buckets(zn) if b >= 0]


def ortho_size(scale, mode=DEFAULT_MODE):
	"""render_orthographic_set (render.c): the orthographic camera's dots a world unit, ortho_dividend's over the
	scale with the CPU's divider, (dividend << 16) / divisor truncated toward zero, the dots those of the mode's
	finer way (#111): where one way has half the dots, its size is half this. scale: the fix16 the program hands it,
	as its raw 32-bit value. Returns the size as a float, exactly the fix16 libmic3d holds."""
	q = abs(ortho_dividend(*mode["unit"]) * max(mode["dots"]) * FIX16_ONE) // abs(scale)
	return (q if (scale > 0) else -q) / FIX16_ONE


def ortho_planes(near, limit_x, limit_y):
	"""The five clip planes of libmic3d's near clip with the orthographic camera (#145, render.c
	_clip_distance), as view_planes's: the near plane w - near, then limit_x - x, limit_x + x, limit_y - y,
	limit_y + y. The projection does not divide by depth, so a guard plane is a plane parallel to the eye's
	axis, |x| <= G / s, which keeps s x and s y within +-G when limit = G / s, s each way's own (#111)."""
	return [
		lambda p: -p[2] - near,
		lambda p: limit_x - p[0],
		lambda p: limit_x + p[0],
		lambda p: limit_y - p[1],
		lambda p: limit_y + p[1],
	]


def view_planes(near, kx, ky):
	"""The five clip planes of libmic3d's near clip (#112, render.c _clip_distance), in view space, where
	z is negative in front and w = -z is the distance in front of the eye: functions of a point (x, y, z)
	giving its signed distance, >= 0 inside, in the order render.c cuts by them: the near plane w - near,
	then kx w - x, kx w + x, ky w - y, ky w + y, which keep dx x / w and dy y / w within +-G when k = G / d, the
	distance each way's own in its dots (#111)."""
	return [
		lambda p: -p[2] - near,
		lambda p: -kx * p[2] - p[0],
		lambda p: -kx * p[2] + p[0],
		lambda p: -ky * p[2] - p[1],
		lambda p: -ky * p[2] + p[1],
	]


def clip_polygon(corners, planes):
	"""Sutherland-Hodgman, as render.c _clip_corners_cut: the convex polygon is cut by each plane in turn,
	keeping a corner inside it (distance >= 0) and making one at t = dc / (dc - dn) where an edge crosses
	it, its point and its attrs (the colour) taken at t. corners: [(point (x, y, z), attrs (floats))].
	Returns what is left, [(point, attrs)], [] when nothing is."""
	v = [(tuple(point), tuple(attrs)) for point, attrs in corners]
	for plane in planes:
		if not v:
			return []
		out = []
		n = len(v)
		for i in range(n):
			cur, nxt = v[i], v[(i + 1) % n]
			dc = plane(cur[0])
			dn = plane(nxt[0])
			if dc >= 0:
				out.append(cur)
			if (dc >= 0) != (dn >= 0):
				t = dc / (dc - dn)
				point = tuple(c + t * (d - c) for c, d in zip(cur[0], nxt[0]))
				attrs = tuple(c + t * (d - c) for c, d in zip(cur[1], nxt[1]))
				out.append((point, attrs))
		v = out
	return v


def fan_pieces(n):
	"""How render.c _pipeline_near_clip puts a cut face of n corners out as quads: a fan from corner 0,
	each quad two triangles, piece j [0, 2j+1, 2j+2, 2j+3] with an index past n - 1 kept at n - 1 (a
	triangle repeats its last corner); (n - 1) // 2 pieces for n >= 3, none for n < 3."""
	if n < 3:
		return []
	return [[min(i, n - 1) for i in (0, 2 * j + 1, 2 * j + 2, 2 * j + 3)]
		for j in range((n - 1) // 2)]


def cut_pieces(views, planes, to_screen):
	"""How render.c _clip_fan_emit puts a textured face's cut out as quads: fan_pieces when its first quad has two
	opposite sides on the face's already, or none are left; else (#1227, #1230) first the quad with two opposite
	sides on the face's (D-A and B-C, or A-B and D-C, the larger on the screen when both are left), then what is
	left beyond each of its sides as a fan of its own. views are the face's corners in view space. Returns the pieces, indices
	into what clip_polygon(views, planes) leaves."""
	# A corner's sides as attributes, 1.0 on one: a corner made has 1.0 only where both its ends do
	corners = [(tuple(p), tuple(1.0 if s in (k, (k + 3) & 3) else 0.0 for s in range(CORNERS)))
		for k, p in enumerate(views)]
	left = clip_polygon(corners, planes)
	count = len(left)
	if count < CORNERS:
		return fan_pieces(count)
	start = [None] * CORNERS
	for i in range(count):
		for s in range(CORNERS):
			if left[i][1][s] == 1.0 and left[(i + 1) % count][1][s] == 1.0:
				start[s] = i
	ab, bc, cd, da = start
	if (ab == 0 and cd == 2) or (bc == 1 and left[3][1][3] == 1.0 and left[0][1][3] == 1.0):
		return fan_pieces(count)
	quads = []
	if da is not None and bc is not None:
		quads.append([(da + 1) % count, bc, (bc + 1) % count, da])
	if ab is not None and cd is not None:
		quads.append([ab, (ab + 1) % count, cd, (cd + 1) % count])
	if not quads:
		return fan_pieces(count)
	pts = [to_screen(p) for p, _ in left]

	def area(quad):
		return abs(sum(pts[a][0] * pts[b][1] - pts[b][0] * pts[a][1] for a, b in zip(quad, quad[1:] + quad[:1])))

	def told_apart(one, other):
		"""Whether libmic3d's dots, each within CUT_DOT_SLACK of the model's, give the same quad as the larger."""
		slope = {}
		for quad, way in ((one, 1), (other, -1)):
			turn = sum(pts[a][0] * pts[b][1] - pts[b][0] * pts[a][1] for a, b in zip(quad, quad[1:] + quad[:1]))
			way = way if turn >= 0 else -way
			for k, i in enumerate(quad):
				before, after = pts[quad[k - 1]], pts[quad[(k + 1) % CORNERS]]
				x, y = slope.get(i, (0.0, 0.0))
				slope[i] = (x + way * (after[1] - before[1]), y + way * (before[0] - after[0]))
		return area(one) - area(other) > CUT_DOT_SLACK * sum(abs(x) + abs(y) for x, y in slope.values())

	# Of four corners the two are the same polygon, and render.c takes the columns'; of more, the larger
	if count > CORNERS:
		quads.sort(key=area, reverse=True)
		if len(quads) == 2 and not told_apart(quads[0], quads[1]):
			raise Undecidable("a cut face's two quads are as large as each other on the screen")
	pieces = [quads[0]]
	for k in range(CORNERS):
		first, last = quads[0][k], quads[0][(k + 1) % CORNERS]
		chain = [(first + n) % count for n in range((last - first) % count + 1)]
		pieces += [[chain[i] for i in piece] for piece in fan_pieces(len(chain))]
	return pieces


def _clip_decidable(name, points, planes):
	"""Undecidable when a corner lies within CLIP_SLACK of a clip plane: fix16 and float could keep it on
	different sides, and cut the face into different corners."""
	for k, p in enumerate(points):
		for j, plane in enumerate(planes):
			if abs(plane(p)) < CLIP_SLACK:
				raise Undecidable("%s: corner %s is %.4f from clip plane %d" % (name, "ABCD"[k], plane(p), j))


def _back_facing_cut(name, pts):
	"""The back face test of a cut face (render.c _pipeline_near_clip): culled when twice its signed area,
	the sum of x_i y_(i+1) - x_(i+1) y_i over its corners, is >= 0, the sign of -z in _back_facing's test.
	The sum does not move with the origin, so it is taken about the centroid, and its sign only when it is
	past the error a pixel's floor puts in each coordinate."""
	n = len(pts)
	cx, cy = sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n
	q = [(x - cx, y - cy) for x, y in pts]
	s = sum(q[i][0] * q[(i + 1) % n][1] - q[(i + 1) % n][0] * q[i][1] for i in range(n))
	e = 1.0 + VERTEX_SLACK
	bound = sum(e * (abs(q[i][0]) + abs(q[i][1]) + abs(q[(i + 1) % n][0]) + abs(q[(i + 1) % n][1])) + 2.0 * e * e
		for i in range(n))
	if abs(s) <= bound:
		raise Undecidable("%s: back face test could go either way (%.1f within %.1f)" % (name, s, bound))
	return s > 0


def _table_entry(word):
	"""A Gouraud table's word as a corner's entry of a face's "gouraud": its channels, "away" when all three
	are 0 (as a cut corner's, #112), nothing wrapped."""
	rgb = tuple(float((word >> (c * CHANNEL_BITS)) & CHANNEL_MASK) for c in range(3))
	return {"rgb": rgb, "sum": rgb, "away": all(c == 0.0 for c in rgb), "wrapped": (0, 0, 0)}


def _orient(sides, ctrl):
	"""render.c _face_turn, and render_cmdt_insert's copy of it (#312): corner A off the screen to
	a side swaps A-B and D-C and flips horizontally; off the top or bottom swaps A-D and B-C and flips
	vertically; both tests read corner A's flags from before either swap. sides is each corner's
	_clip_flags. Returns (order, ctrl): which of the corners each of A, B, C and D goes out as, and CMDCTRL
	with its flip bits."""
	order = [0, 1, 2, 3]
	lr_a, tb_a = sides[0][0] or sides[0][1], sides[0][2] or sides[0][3]
	if lr_a:
		order = [order[1], order[0], order[3], order[2]]
		ctrl ^= CTRL_FLIP_H
	if tb_a:
		order = [order[3], order[2], order[1], order[0]]
		ctrl ^= CTRL_FLIP_V
	return order, ctrl


def project(scene):
	"""scene: {"fov", "near_level", "far_level", "sort_count", "camera": (position, target, up),
	"gst_vram", "textures": [(vram offset, width, height)], "meshes": [{"name", "points": [(x, y, z)],
	"rotation": 3x3, "translation": (x, y, z), "polygons": [{"name", "indices", "sort", "plane",
	"textured", "ctrl", "pmod", "colr", "texture_slot", "shading_slot"}]}]}; optional (#110) "lighting":
	{"vram": where libmic3d puts its Gouraud tables (light_gst_set), "lights": vertex_colors's lights},
	given when lighting is on, and each mesh's "normals": [(x, y, z)] one a point; optional (#112)
	"gouraud_tables": the program's own Gouraud tables, [(A, B, C, D)] RGB1555 words, as gst_put put them,
	and "light_vram": where libmic3d puts its own tables with lighting off (light_gst_set), both needed when
	a Gouraud face crosses the near plane or (#143) when libmic3d turns an unlit Gouraud face;
	"gouraud_tables" is indexed by the shading slot, so a dict of the slots the scene uses will do; optional
	(#145) "ortho_scale": the fix16 (raw) the program hands render_orthographic_set, given when it draws
	with the orthographic camera, whose screen point is (s x, -s y) with s = ortho_size(scale), no divide;
	optional (#111) "mode": display_mode's, 352x224 without it. The view distance, and so the near and far planes,
	is taken in dots of 320's and 352's shape, the same in every mode with as many of them, and each way's dots are
	then the mode's, so a finer mode shows the same picture with more dots;
	optional (#147) "subdivide": the distance, in world units, the program hands render_subdivide_set, and
	"pieces": {texture slot: {"columns", "rows", "offset": the first piece's VDP1 VRAM offset, "width",
	"height": a piece's, "bytes": from one piece to the next, down each column and then the next column's}}: a
	textured face of those slots with a corner nearer than the distance is drawn as its pieces; optional (#959) "pick":
	a function that gives a textured face of any other slot its own pieces, as "pieces"'s, or None, from its name, its
	polygon, its corners in view space, the projection of one of them and the near plane's distance, called in the
	order libmic3d draws the faces;
	optional (#312) "cmdts": the command tables the program inserts with render_cmdt_insert after its meshes,
	in that order, each {"name", "vertices": [(x, y)] * 4 on the screen, "depth_z": the view-space z it is
	inserted at, "ctrl", "pmod", "colr", "grda", "gouraud": the four words of the table its CMDGRDA points at,
	as the program put them}, a draw command each; it is a face of the result like any other, with
	"cmdt": True (a mesh's face has False).

	Returns {"faces": the drawn faces in the order the VDP1 reads them, each {"name", "table", "link"
	(the next table, None for the last), "ctrl", "pmod", "colr", "srca", "size" (None when untextured),
	"grda", "vertices": [(x, y)] * 4, "depth", "gouraud": None, or with lights on the table libmic3d
	works out, vertex_colors's entries for corners A, B, C and D, "order": which of the face's corners
	(of the quad's, for a cut face's) each of A, B, C and D is, after libmic3d's orientation}, "culled": {"back face", "near", "far",
	"off screen": [face names]}, "subr_link": the first face's table, "lit": True when libmic3d writes
	its own Gouraud tables, one a drawn face in table order}. With lighting on and no light on, libmic3d
	lights nothing (light.c: light_count 0), so every face keeps its own shading slot. Each face also has
	"light_slot": its table among libmic3d's own, None when it has none, and "piece": None for a whole face,
	or the quad's number in a face the near plane cut (#112), which is named "<face> piece <n>"; and "part":
	None for a face drawn with its whole character, or (u0, v0, u1, v1), the part of the face, 0 to 1 from A to B
	and from A to D, whose own piece of the character it takes (#147), named "<face> part <row> <column>"."""
	mode = scene.get("mode", DEFAULT_MODE)
	distance = view_distance(scene["fov"], mode["unit"][0])
	near, far = near_far(distance, scene["near_level"], scene["far_level"])
	dots_x, dots_y = mode["dots"]
	scale = scene["sort_count"] - 1
	cam_r, cam_t = look_at(*scene["camera"])
	lighting = scene.get("lighting")
	lit = bool(lighting and lighting["lights"])

	culled = {"back face": [], "near": [], "far": [], "off screen": []}
	allocated = []  # the faces in the order render_mesh_xform allocates their tables and sort entries
	# The faces with a Gouraud table of libmic3d's own (light_gst_set's), in the order it takes them: with
	# lights on, every face; with lights off, the quads of a cut Gouraud face (#112) and a Gouraud face
	# libmic3d turns (#143).
	light_slots = []
	light_vram = lighting["vram"] if lit else scene.get("light_vram")
	ortho = scene.get("ortho_scale")
	if ortho is None:
		planes = view_planes(near, CLIP_GUARD / (distance * dots_x), CLIP_GUARD / (distance * dots_y))

		def to_screen(v):
			# __points_xform: x = (d / z) * x, y = -(d / z) * y, each in its own dots; z negative in front.
			return (distance * dots_x / v[2] * v[0], -distance * dots_y / v[2] * v[1])
	else:
		size = ortho_size(ortho, mode)
		size_x, size_y = size * dots_x / max(mode["dots"]), size * dots_y / max(mode["dots"])
		# render.c ORTHO_SIZE_UNGUARDED: at a size this small G / s is past what fix16 holds, so no point
		# reaches a guard plane, and libmic3d cuts by the near plane alone.
		planes = (ortho_planes(near, CLIP_GUARD / size_x, CLIP_GUARD / size_y)
			if size * FIX16_ONE > 2 * CLIP_GUARD else view_planes(near, 0.0, 0.0)[:1])

		def to_screen(v):
			# __points_xform's orthographic camera: x = s x, y = -s y, each in its own dots.
			return (size_x * v[0], -size_y * v[1])

	def allocate(name, poly, pts, zb, entries, piece, part=None):
		"""render_mesh_xform from the far cull on, for a whole face or a quad of a cut one (render.c
		_clip_piece_emit): pts its four screen points, zb the sort lists each corner's depth can floor to,
		entries the colours of its corners when libmic3d writes its table, else None; part, for a piece of a
		face drawn as pieces (#147), its character and the part of the face it is."""
		if _decide(name, "far level", (max(c) > scale for c in itertools.product(*zb))):
			culled["far"].append(name)
			return
		sides = [_clip_flags(name, "ABCD"[k], *pts[k], mode) for k in range(4)]
		# and_flags: a side every corner is past culls the face; or_flags: any corner past any side.
		and_flags = [all(s[j] for s in sides) for j in range(4)]
		or_flags = [any(s[j] for s in sides) for j in range(4)]
		if any(and_flags):
			culled["off screen"].append(name)
			return
		if poly["sort"] == SORT_MIN:
			keys = set(min(c) for c in itertools.product(*zb))
		elif poly["sort"] == SORT_MAX:
			keys = set(max(c) for c in itertools.product(*zb))
		else:
			# _face_depth_calculate: (z[A] + z[C]) >> 1, the arithmetic shift a floor.
			keys = set((a + c) >> 1 for a in zb[0] for c in zb[2])
		ctrl, pmod = poly["ctrl"], poly["pmod"]
		order = [0, 1, 2, 3]
		if not any(or_flags):
			pmod |= PMOD_PRECLIP_DISABLE
		else:
			order, ctrl = _orient(sides, ctrl)
		if entries is None and not lit and (poly["pmod"] & PMOD_GOURAUD) and order != [0, 1, 2, 3]:
			# #143: the VDP1 gives table entry N to the vertex it is handed as N (VDP1 User's Manual
			# ST-013-R3, §8.2, page 141, Table 8.2), and a polygon's flip bits turn no table, so a turned face
			# keeps each corner's colour only with its table turned too: one of libmic3d's own, its entries
			# the face's own table's in the order the corners went out, as a cut face's quad takes.
			entries = [_table_entry(w) for w in scene["gouraud_tables"][poly["shading_slot"]]]
		face = {"name": name, "ctrl": ctrl, "pmod": pmod, "colr": poly["colr"],
			"srca": None, "size": None,
			"grda": (scene["gst_vram"] // ADDRESS_UNIT + poly["shading_slot"]) & 0xFFFF,
			"vertices": [pts[k] for k in order], "order": order, "keys": sorted(keys), "gouraud": None,
			"light_slot": None, "piece": piece, "cmdt": False, "part": part and part["uv"]}
		if entries is not None:
			# _face_run, or a cut face's quad: the next table of libmic3d's own, with the colours of
			# the corners as the orientation left them.
			slot = len(light_slots)
			light_slots.append(name)
			face["grda"] = (light_vram // ADDRESS_UNIT + slot) & 0xFFFF
			face["gouraud"] = [entries[k] for k in order]
			face["light_slot"] = slot
		if poly["textured"]:
			offset, width, height = part["character"] if part else scene["textures"][poly["texture_slot"]]
			# VDP1 User's Manual (ST-013-R3): CMDSRCA the address / 8; CMDSIZE the width / 8 in bits
			# 13-8 and the height in bits 7-0.
			# A cut textured face's quads each take the whole character, as render.c sends them (#112,
			# docs/decisions.md).
			face["srca"] = offset // ADDRESS_UNIT
			face["size"] = (width // 8) << 8 | height
		allocated.append(face)

	def corner_attrs(poly, colors):
		"""render.c _clip_corners_load: the colour each corner of a face carries to the corners a cut or a piece
		makes, colors being vertex_colors's when libmic3d lights it."""
		if lit:
			return [c["rgb"] for c in colors]
		if poly["pmod"] & PMOD_GOURAUD:
			# The face's own Gouraud table, as the program put it: an entry a corner, A to D.
			table = scene["gouraud_tables"][poly["shading_slot"]]
			return [tuple(float((w >> (c * CHANNEL_BITS)) & CHANNEL_MASK) for c in range(3)) for w in table]
		return [()] * CORNERS

	def carried_entries(colors):
		"""Corners' colours taken at a cut or at a piece's corner: "away" when every channel is 0 there, which
		libmic3d's fix16 gives exactly only between corners that are 0."""
		return [{"rgb": c, "sum": c, "away": all(v == 0.0 for v in c), "wrapped": (0, 0, 0)} for c in colors]

	def depth_lists(view):
		"""_depth_normalize: (-z - near) / (far - near), scaled to the sort lists 0..scale."""
		return scale * (-view[2] - near) / (far - near)

	def clip(name, views, attrs):
		"""render.c _clip_corners_project: the corners of a face, or of a piece of it (#147), in view space and
		their colours (corner_attrs), cut by the clip planes. Returns what is left, its screen points and the
		sort lists each one's depth can floor to, or None, with the cull noted, when nothing is."""
		_clip_decidable(name, views, planes)
		#? The corners a cut makes are not tried against the planes after it: a scene whose cut lands
		#? within CLIP_SLACK of a guard plane would be decided here and could differ in fix16.
		corners = list(zip(views, attrs))
		if not clip_polygon(corners, planes[:1]):
			culled["near"].append(name)
			return None
		left = clip_polygon(corners, planes)
		if not left:
			culled["off screen"].append(name)
			return None
		pts = [to_screen(p) for p, _ in left]
		# A corner on the near plane is at sort list 0, which fix16 can floor to -1: render.c keeps it at 0.
		zb = [sorted(set(max(b, 0) for b in _depth_buckets(scale * (-p[2] - near) / (far - near))))
			for p, _ in left]
		return left, pts, zb

	def fan(name, poly, views, clipped, part=None):
		"""render.c _clip_fan_emit: what clip left goes out as a fan of quads."""
		left, pts, zb = clipped
		shaded = lit or bool(poly["pmod"] & PMOD_GOURAUD)
		pieces = cut_pieces(views, planes, to_screen) if poly["textured"] else fan_pieces(len(left))
		for j, piece in enumerate(pieces):
			entries = None
			if shaded:
				entries = carried_entries([left[i][1] for i in piece])
			allocate("%s piece %d" % (name, j), poly, [pts[i] for i in piece], [zb[i] for i in piece],
				entries, j, part)

	def cut(name, poly, views, colors):
		"""render.c _pipeline_near_clip: the face cut by the clip planes, its back face test from what is left,
		and that out as a fan, or, when it is drawn as pieces (#147), each piece cut on its own."""
		attrs = corner_attrs(poly, colors)
		clipped = clip(name, views, attrs)
		if clipped is None:
			return
		if poly["plane"] != PLANE_DOUBLE and _back_facing_cut(name, clipped[1]):
			culled["back face"].append(name)
			return
		pieces = subdivided(name, poly, views)
		if pieces:
			subdivide(name, poly, views, attrs, pieces)
		else:
			fan(name, poly, views, clipped)

	def subdivided(name, poly, views):
		"""render.c _pipeline_pieces_get (#147): the pieces the face is drawn as, or None."""
		if not poly["textured"]:
			return None
		if poly["texture_slot"] not in scene.get("pieces", {}):
			return scene["pick"](name, poly, views, to_screen, near) if "pick" in scene else None
		distance_set = scene["subdivide"]
		if distance_set == 0:
			return None
		nearest = min(-v[2] for v in views)
		return scene["pieces"][poly["texture_slot"]] if _decide(name, "nearer than render_subdivide_set's distance",
			(nearest + e < distance_set for e in (-CLIP_SLACK, CLIP_SLACK))) else None

	def subdivide(name, poly, views, attrs, pieces):
		"""render.c _pipeline_subdivide (#147): the face cut evenly in view space in its texture's columns and
		rows, each piece with its own character (from the other end when the face's own control flips it), and
		a face of its own from the near plane on but for the back face test, the whole face's."""
		columns, rows = pieces["columns"], pieces["rows"]

		def at(corners, u, v):
			a, b, c, d = corners
			return tuple((p + (q - p) * u) * (1.0 - v) + (s + (r - s) * u) * v for p, q, r, s in zip(a, b, c, d))

		for row in range(rows):
			for column in range(columns):
				uv = (column / columns, row / rows, (column + 1) / columns, (row + 1) / rows)
				where = [(uv[0], uv[1]), (uv[2], uv[1]), (uv[2], uv[3]), (uv[0], uv[3])]
				part_views = [at(views, u, v) for u, v in where]
				part_attrs = [at(attrs, u, v) for u, v in where]
				number = (columns - 1 - column if poly["ctrl"] & CTRL_FLIP_H else column) * rows + (
					rows - 1 - row if poly["ctrl"] & CTRL_FLIP_V else row)
				part = {"uv": uv, "character": (pieces["offset"] + number * pieces["bytes"], pieces["width"],
					pieces["height"])}
				part_name = "%s part %d %d" % (name, row, column)
				zs = [depth_lists(v) for v in part_views]
				pts = None
				if not _before_near(part_name, min(zs), scale):
					pts = [to_screen(v) for v in part_views]
				if pts is None or _past_vertex_range(part_name, pts):
					clipped = clip(part_name, part_views, part_attrs)
					if clipped is not None:
						fan(part_name, poly, part_views, clipped, part)
					continue
				shaded = lit or bool(poly["pmod"] & PMOD_GOURAUD)
				allocate(part_name, poly, pts, [_front_buckets(z) for z in zs],
					carried_entries(part_attrs) if shaded else None, None, part)

	for mesh in scene["meshes"]:
		view_r = mat_mul(cam_r, mesh["rotation"])
		view_t = [a + b for a, b in zip(mat_vec(cam_r, mesh["translation"]), cam_t)]
		colors = vertex_colors(mesh["normals"], mesh["rotation"], lighting["lights"]) if lit else None
		views, screen, depth = [], [], []
		for p in mesh["points"]:
			v = [a + b for a, b in zip(mat_vec(view_r, p), view_t)]
			# libmic3d divides the view distance by z with the CPU's divider, whose fix16 quotient must
			# fit 32 bits: from |z| <= d / 32768 on it overflows, and libmic3d stops on an assert. The
			# orthographic camera does not divide.
			if ortho is None and abs(v[2]) * DIVIDE_LIMIT <= distance * max(mode["dots"]):
				raise Undecidable("%s: a point %.5f from the eye's plane overflows libmic3d's divide"
					% (mesh["name"], v[2]))
			views.append(v)
			screen.append(to_screen(v))
			depth.append(depth_lists(v))
		for poly in mesh["polygons"]:
			name = "%s %s" % (mesh["name"], poly["name"])
			idx = poly["indices"]
			zs = [depth[i] for i in idx]
			face_views = [views[i] for i in idx]
			face_colors = [colors[i] for i in idx] if lit else None
			# A face with a corner before the near plane is cut there (#112), before the back face test:
			# a corner behind the eye has no screen point.
			if _before_near(name, min(zs), scale):
				cut(name, poly, face_views, face_colors)
				continue
			pts = [screen[i] for i in idx]
			# A face in front with a corner past the VDP1's coordinates is cut by the guard planes as one
			# across the near plane is, before the back face test (#142); the near plane leaves it whole.
			if _past_vertex_range(name, pts):
				cut(name, poly, face_views, face_colors)
				continue
			if poly["plane"] != PLANE_DOUBLE and _back_facing(name, pts):
				culled["back face"].append(name)
				continue
			pieces = subdivided(name, poly, face_views)
			if pieces:
				# The whole face's off screen cull is every piece's too; the far cull is each one's own.
				sides = [_clip_flags(name, "ABCD"[k], *pts[k], mode) for k in range(CORNERS)]
				if any(all(side[j] for side in sides) for j in range(len(sides[0]))):
					culled["off screen"].append(name)
				else:
					subdivide(name, poly, face_views, corner_attrs(poly, face_colors), pieces)
				continue
			allocate(name, poly, pts, [_front_buckets(z) for z in zs], face_colors, None)

	def insert(cmdt):
		"""render.c render_cmdt_insert (#312): the program's command table copied into libmic3d's list and put
		in the sort at its depth, culled when every corner is past one side, turned as a face is when its
		corner A is off the screen; with Gouraud on, a turned command takes a table of libmic3d's own, the
		entries of the table its CMDGRDA points at in the order its corners went out, as a turned face does
		(#143), with lighting on or off: libmic3d lights none of the program's commands."""
		name = cmdt["name"]
		# _depth_normalize, the depth a face's corner takes; the command's is one, not a sort type's choice.
		zb = _depth_buckets(scale * (-cmdt["depth_z"] - near) / (far - near))
		if _decide(name, "depth before sort list 0", (b < 0 for b in zb)):
			culled["near"].append(name)
			return
		if _decide(name, "far level", (b > scale for b in zb)):
			culled["far"].append(name)
			return
		pts = cmdt["vertices"]
		sides = [_clip_flags(name, "ABCD"[k], *pts[k], mode) for k in range(4)]
		if any(all(s[j] for s in sides) for j in range(4)):
			culled["off screen"].append(name)
			return
		# _cmdts_insert: the jump mode is libmic3d's, assign, the link the sort's.
		ctrl = (cmdt["ctrl"] & ~CTRL_JP_MASK) | CTRL_JP_ASSIGN
		pmod = cmdt["pmod"]
		order = [0, 1, 2, 3]
		if not any(any(s) for s in sides):
			pmod |= PMOD_PRECLIP_DISABLE
		else:
			order, ctrl = _orient(sides, ctrl)
		face = {"name": name, "ctrl": ctrl, "pmod": pmod, "colr": cmdt["colr"], "srca": None, "size": None,
			"grda": cmdt["grda"], "vertices": [pts[k] for k in order], "order": order, "keys": sorted(set(zb)),
			"gouraud": None, "light_slot": None, "piece": None, "cmdt": True, "part": None}
		if (pmod & PMOD_GOURAUD) and order != [0, 1, 2, 3]:
			# The VDP1 gives table entry N to the vertex it is handed as N (VDP1 User's Manual ST-013-R3, §8.2,
			# page 141, Table 8.2): the next table of libmic3d's own, the program's entries turned.
			slot = len(light_slots)
			light_slots.append(name)
			face["grda"] = (light_vram // ADDRESS_UNIT + slot) & 0xFFFF
			face["gouraud"] = [_table_entry(cmdt["gouraud"][k]) for k in order]
			face["light_slot"] = slot
		allocated.append(face)

	for cmdt in scene.get("cmdts", []):
		insert(cmdt)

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
		"near": near, "far": far, "distance": distance, "lit": lit, "mode": mode}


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
