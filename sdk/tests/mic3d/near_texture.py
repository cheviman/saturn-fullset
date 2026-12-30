# Name:         near_texture.py
# Description:  What a textured face cut by libmic3d's near plane (#112) can draw. Reads scene.h, and
#               for every near case compares, pixel by pixel over the 352x224 screen, three options
#               against the perspective-correct picture of the near floor's textured quad: drawing
#               nothing (what libmic3d did before #112), drawing the whole character on each drawn
#               face (what render.c does now), and drawing the uncut face when every corner is in
#               front of the eye. The VDP1 maps a whole character onto a quad and takes no texture
#               coordinates, so a cut quad cannot show the part of the character it should; this
#               measures how far each option is from the exact picture. The VDP1 is modelled as the bilinear
#               map of the character onto the quad; the control runs the same model on the scene's own
#               textured quad, far and facing the camera, where it must be right. Then (#147) the same floor
#               drawn as pieces, each with its own part of the character, in several columns and rows: the right
#               pixels against the whole face's, how far in texels the character is from where perspective puts
#               it, and the cost, the quads drawn and the VDP1 VRAM the pieces add. It fails when the pieces it
#               recommends are not closer than the whole face in every case. --mode (#111) does it all in another
#               display mode, a row of scene.h's scene_mode_cases.
# Version:      0.4.0
# Created:      21-11-2026
# Modified:     30-12-2026 (0.4.0: a cut piece's quads as render.c chooses them, #1227, #1230),
#               01-12-2026
# Author:       Sebastian Toyos

import argparse
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import projection

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mic3d

# scene.h: the near floor's textured polygon, the one the VDP1 draws with a whole character.
NEAR_POLYGON = 2
# The control: scene.h's textured quad (mesh 1, its polygon 0), 200 away and facing the camera, where the
# perspective-correct picture and the bilinear model differ only at the texels' edges.
CONTROL_MESH = 1
CONTROL_POLYGON = 0
#? A share, not a measurement: the model gave 88 to 93 % at the three frames of scene_frames, and 12 %
#? with the horizontal flip lost (21-11-2026). The checkerboard is the same with u and v swapped, so a
#? swap would not show here.
CONTROL_RIGHT_SHARE = 0.8
# libmic3d's screen: projection.SCREEN_WIDTH x projection.SCREEN_HEIGHT, the origin at the centre.
SW = projection.SCREEN_WIDTH
SH = projection.SCREEN_HEIGHT
HALF_W = SW // 2
HALF_H = SH // 2
# The mode, and its dots across and down in a unit (#111): the view distance is in units, and each way's is that
# many times it in dots. set_mode sets these and the screen.
MODE = projection.DEFAULT_MODE
DOTS_X, DOTS_Y = MODE["dots"]
# The inverse bilinear map's degeneracy guard: below this the quad is taken as a triangle or a line.
EPS = 1e-9
# The options the table compares, in the order it prints them.
OPTIONS = ("culled", "whole character on each quad", "whole face until a corner is behind the eye")
# The pieces it measures (#147), columns by rows, and the ones it asks to be closer than the whole face.
GRIDS = ((1, 4), (2, 2), (4, 1), (4, 2), (2, 4), (4, 4), (4, 8))
GRID_WANTED = (4, 4)
# The character the pieces are cut from: the scene's 8x8 one with each texel 4x4 dots, the same picture, since a
# piece is 8 dots wide at least (VDP1 User's Manual ST-013-R3, 6.6, page 104). In RGB a dot is 2 bytes.
#? The scene's checkerboard has 4 squares a side, so a side cut in 4 cuts it between squares and each piece is of
#? one colour: its right pixels are counted better than a finer picture's would be. The distance in texels
#? doesn't depend on the picture.
CHARACTER_SCALE = 4
DOT_BYTES = 2
# A character's width is a multiple of 8 dots (6.6, page 104) and it starts on 20H bytes (6.5, page 103).
CHARACTER_WIDTH_UNIT = 8
CHARACTER_BOUNDARY = 0x20
# scene.h beside this script.
DEFAULT_SCENE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "scene.h")


def set_mode(mode):
	"""Measures in another display mode (#111)."""
	global MODE, SW, SH, HALF_W, HALF_H, DOTS_X, DOTS_Y
	MODE = mode
	SW, SH = mode["width"], mode["height"]
	HALF_W, HALF_H = SW // 2, SH // 2
	DOTS_X, DOTS_Y = mode["dots"]


def mode_scene(s, frame, case=None):
	"""mic3d.py's scene at a frame, with a near case or without it, in the mode measured."""
	return dict(mic3d.scene_at(s, frame, None, case), mode=MODE)


def vec_sub(a, b):
	"""a - b, componentwise."""
	return [a[i] - b[i] for i in range(3)]


def vec_add(a, b):
	"""a + b, componentwise."""
	return [a[i] + b[i] for i in range(3)]


def vec_dot(a, b):
	"""The dot product of two 3-vectors."""
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def vec_cross(a, b):
	"""The cross product of two 3-vectors."""
	return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def transpose(m):
	"""The transpose of a 3x3 matrix given as rows; a rotation's inverse."""
	return [[m[0][0], m[1][0], m[2][0]], [m[0][1], m[1][1], m[2][1]], [m[0][2], m[1][2], m[2][2]]]


def cross2(a, b):
	"""The 2D cross product a.x * b.y - a.y * b.x."""
	return a[0] * b[1] - a[1] * b[0]


def view_transform(scene, mesh):
	"""The mesh's view rotation and translation, as projection.project builds them: cam_r, cam_t from
	projection.look_at, then the mesh's own rotation and translation."""
	cam_r, cam_t = projection.look_at(*scene["camera"])
	view_r = projection.mat_mul(cam_r, mesh["rotation"])
	view_t = vec_add(projection.mat_vec(cam_r, mesh["translation"]), cam_t)
	return view_r, view_t


def ray_plane(x, y, distance, normal, origin):
	"""Where the eye ray through the screen point (x, y) meets the plane through origin with normal:
	the point in view space, or None when the ray runs along the plane or behind the eye. The ray is
	the line w * (-x / d, y / d, -1), w > 0, inverting projection.project's screen."""
	direction = (-x / (distance * DOTS_X), y / (distance * DOTS_Y), -1.0)
	denom = vec_dot(normal, direction)
	if abs(denom) < EPS:
		return None
	t = vec_dot(normal, origin) / denom
	if t <= 0.0:
		return None
	return [t * direction[i] for i in range(3)]


def reference_picture(scene, mesh, poly, near, distance):
	"""The perspective-correct face: a screen grid, each pixel centre's place on the character, (u, v) 0 to 1,
	where the eye ray meets the face in front of the near plane and inside the quad, else None. The hit is
	carried back to mesh space: the character's x runs A to B, its y A to D."""
	view_r, view_t = view_transform(scene, mesh)
	corners = [mesh["points"][i] for i in poly["indices"]]
	vc = [vec_add(projection.mat_vec(view_r, p), view_t) for p in corners]
	normal = vec_cross(vec_sub(vc[1], vc[0]), vec_sub(vc[3], vc[0]))
	inv = transpose(view_r)
	ab = vec_sub(corners[1], corners[0])
	ad = vec_sub(corners[3], corners[0])
	ab2 = vec_dot(ab, ab)
	ad2 = vec_dot(ad, ad)
	picture = [None] * (SW * SH)
	for py in range(SH):
		for px in range(SW):
			hit = ray_plane(px + 0.5 - HALF_W, py + 0.5 - HALF_H, distance, normal, vc[0])
			if hit is None or -hit[2] < near:
				continue
			hm = projection.mat_vec(inv, vec_sub(hit, view_t))
			su = vec_dot(vec_sub(hm, corners[0]), ab) / ab2
			tv = vec_dot(vec_sub(hm, corners[0]), ad) / ad2
			if not (0.0 <= su <= 1.0 and 0.0 <= tv <= 1.0):
				continue
			picture[py * SW + px] = (su, tv)
	return picture


def texel(s, place):
	"""The colour of the scene's character at (u, v)."""
	w, h = s["TEXTURE_WIDTH"], s["TEXTURE_HEIGHT"]
	return s["texture"][min(int(place[1] * h), h - 1) * w + min(int(place[0] * w), w - 1)]


def repeated_corner(quad):
	"""True when the quad repeats a corner, so the bilinear map is a triangle, not a quad."""
	for i in range(4):
		for j in range(i + 1, 4):
			if abs(quad[i][0] - quad[j][0]) < EPS and abs(quad[i][1] - quad[j][1]) < EPS:
				return True
	return False


def barycentric(p, t0, t1, t2):
	"""p's barycentric coordinates in the triangle t0 t1 t2, or None when the triangle is degenerate."""
	den = (t1[1] - t2[1]) * (t0[0] - t2[0]) + (t2[0] - t1[0]) * (t0[1] - t2[1])
	if abs(den) < EPS:
		return None
	l0 = ((t1[1] - t2[1]) * (p[0] - t2[0]) + (t2[0] - t1[0]) * (p[1] - t2[1])) / den
	l1 = ((t2[1] - t0[1]) * (p[0] - t2[0]) + (t0[0] - t2[0]) * (p[1] - t2[1])) / den
	return (l0, l1, 1.0 - l0 - l1)


def triangle_uv(p, quad):
	"""The uv of p in a quad that repeats a corner: the three distinct corners' own uv, by barycentric.
	The repeated corner's later index is dropped; the map's image is the triangle of the rest."""
	uvs = ((0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0))
	drop = None
	for i in range(4):
		for j in range(i + 1, 4):
			if abs(quad[i][0] - quad[j][0]) < EPS and abs(quad[i][1] - quad[j][1]) < EPS:
				drop = j
				break
		if drop is not None:
			break
	if drop is None:
		return None
	keep = [k for k in range(4) if k != drop]
	lam = barycentric(p, quad[keep[0]], quad[keep[1]], quad[keep[2]])
	if lam is None or lam[0] < -EPS or lam[1] < -EPS or lam[2] < -EPS:
		return None
	u = sum(lam[i] * uvs[keep[i]][0] for i in range(3))
	v = sum(lam[i] * uvs[keep[i]][1] for i in range(3))
	return (u, v)


def u_from_v(e, f, g, h, v):
	"""u at a solved v: the x equation, or the y one when x is the smaller (the map is planar)."""
	dx = e[0] + g[0] * v
	dy = e[1] + g[1] * v
	if abs(dx) >= abs(dy):
		return None if abs(dx) < EPS else (h[0] - f[0] * v) / dx
	return None if abs(dy) < EPS else (h[1] - f[1] * v) / dy


def linear_uv(p, quad, e, f, g, h, k1, k0):
	"""The uv when the quad's edges are parallel: the quadratic's leading coefficient is 0."""
	den = e[0] * k1 - g[0] * k0
	if abs(den) < EPS or abs(k1) < EPS:
		return triangle_uv(p, quad)
	return ((h[0] * k1 + f[0] * k0) / den, -k0 / k1)


def inv_bilinear(p, quad):
	"""The (u, v) of the character's square under the bilinear map A B C D = quad that lands on p, or
	None: the standard closed form, the quadratic in v, with the parallel-edge and repeated-corner
	cases fallen back."""
	a, b, c, d = quad
	if repeated_corner(quad):
		return triangle_uv(p, quad)
	e = (b[0] - a[0], b[1] - a[1])
	f = (d[0] - a[0], d[1] - a[1])
	g = (a[0] - b[0] + c[0] - d[0], a[1] - b[1] + c[1] - d[1])
	h = (p[0] - a[0], p[1] - a[1])
	k2 = cross2(g, f)
	k1 = cross2(e, f) + cross2(h, g)
	k0 = cross2(h, e)
	if abs(k2) < EPS:
		return linear_uv(p, quad, e, f, g, h, k1, k0)
	w = k1 * k1 - 4.0 * k0 * k2
	if w < 0.0:
		return None
	w = math.sqrt(w)
	ik2 = 0.5 / k2
	for v in ((-k1 - w) * ik2, (-k1 + w) * ik2):
		u = u_from_v(e, f, g, h, v)
		if u is not None and 0.0 <= u <= 1.0 and 0.0 <= v <= 1.0:
			return (u, v)
	return None


def draw_bilinear(picture, quad, ctrl, part=(0.0, 0.0, 1.0, 1.0)):
	"""The whole character over the screen quad A B C D, or the part of it from its (u0, v0) to its (u1, v1)
	(#147): a pixel centre is drawn when it has a solution u, v in 0..1 of the bilinear map, its place on the
	character the solution with ctrl's flips, which are the orientation's alone, the near floor's and the
	control's own control flipping nothing."""
	flip_h = bool(ctrl & projection.CTRL_FLIP_H)
	flip_v = bool(ctrl & projection.CTRL_FLIP_V)
	xs = [q[0] for q in quad]
	ys = [q[1] for q in quad]
	px0 = max(0, int(math.floor(min(xs) + HALF_W - 0.5)))
	px1 = min(SW - 1, int(math.ceil(max(xs) + HALF_W - 0.5)))
	py0 = max(0, int(math.floor(min(ys) + HALF_H - 0.5)))
	py1 = min(SH - 1, int(math.ceil(max(ys) + HALF_H - 0.5)))
	for py in range(py0, py1 + 1):
		for px in range(px0, px1 + 1):
			uv = inv_bilinear((px + 0.5 - HALF_W, py + 0.5 - HALF_H), quad)
			if uv is None:
				continue
			u, v = uv
			if not (0.0 <= u <= 1.0 and 0.0 <= v <= 1.0):
				continue
			if flip_h:
				u = 1.0 - u
			if flip_v:
				v = 1.0 - v
			picture[py * SW + px] = (part[0] + (part[2] - part[0]) * u, part[1] + (part[3] - part[1]) * v)


def whole_character_picture(scene, name):
	"""What render.c draws of a face drawn whole: the whole character over the face or over each of its cut
	quads, in the order the VDP1 reads them. Returns the picture and the quads it takes."""
	picture = [None] * (SW * SH)
	quads = 0
	for face in projection.project(scene)["faces"]:
		if face["name"] == name or face["name"].startswith(name + " piece"):
			draw_bilinear(picture, face["vertices"], face["ctrl"])
			quads += 1
	return picture, quads


def pieces_picture(scene, mesh, poly, near, distance, columns, rows):
	"""What render.c draws of a face drawn as pieces (#147): the face cut evenly in view space, each piece cut by
	the clip planes, and its own part of the character over each quad left of it that is on the screen. Returns
	the picture and the quads it takes. projection.py, which the disc's check uses (subdivide.py), refuses a
	piece with a corner too near the near plane to tell fix16's side of it; here every piece is cut, which
	leaves one that is in front as it is."""
	view_r, view_t = view_transform(scene, mesh)
	a, b, c, d = [vec_add(projection.mat_vec(view_r, mesh["points"][i]), view_t) for i in poly["indices"]]
	planes = projection.view_planes(near, projection.CLIP_GUARD / (distance * DOTS_X),
		projection.CLIP_GUARD / (distance * DOTS_Y))

	def at(u, v):
		return [(a[i] + (b[i] - a[i]) * u) * (1.0 - v) + (d[i] + (c[i] - d[i]) * u) * v for i in range(3)]

	picture = [None] * (SW * SH)
	quads = 0
	for row in range(rows):
		for column in range(columns):
			u0, v0, u1, v1 = column / columns, row / rows, (column + 1) / columns, (row + 1) / rows
			left = projection.clip_polygon([(at(u, v), ()) for u, v in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))],
				planes)
			pts = [(distance * DOTS_X / p[2] * p[0], -distance * DOTS_Y / p[2] * p[1]) for p, _ in left]
			for fan in projection.cut_pieces([at(u, v) for u, v in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))], planes,
					lambda p: (distance * DOTS_X / p[2] * p[0], -distance * DOTS_Y / p[2] * p[1])):
				quad = [pts[i] for i in fan]
				xs, ys = [q[0] for q in quad], [q[1] for q in quad]
				if max(xs) < -HALF_W or min(xs) > HALF_W or max(ys) < -HALF_H or min(ys) > HALF_H:
					continue
				draw_bilinear(picture, quad, 0, (u0, v0, u1, v1))
				quads += 1
	return picture, quads


def whole_face_picture(scene, mesh, poly, distance):
	"""The uncut face with the whole character, drawn only when every corner is in front of the eye
	and every projected coordinate fits the VDP1's range; otherwise nothing."""
	view_r, view_t = view_transform(scene, mesh)
	quad = []
	for i in poly["indices"]:
		v = vec_add(projection.mat_vec(view_r, mesh["points"][i]), view_t)
		if v[2] >= 0.0:
			return [None] * (SW * SH)
		x = distance * DOTS_X / v[2] * v[0]
		y = -distance * DOTS_Y / v[2] * v[1]
		if abs(x) > projection.VDP1_VERTEX_MAX or abs(y) > projection.VDP1_VERTEX_MAX:
			return [None] * (SW * SH)
		quad.append((x, y))
	picture = [None] * (SW * SH)
	draw_bilinear(picture, quad, 0)
	return picture


def counts(s, reference, picture):
	"""Right, wrong and missing over the screen: right a pixel both draw the same colour, wrong a pixel
	the picture colours differently or the reference does not have, missing a pixel only the reference
	has."""
	right = wrong = missing = 0
	for r, o in zip(reference, picture):
		if r is None:
			if o is not None:
				wrong += 1
		elif o is None:
			missing += 1
		elif texel(s, r) == texel(s, o):
			right += 1
		else:
			wrong += 1
	return (right, wrong, missing)


def texel_distance(s, reference, picture):
	"""Over the pixels both draw, how far the picture's place on the character is from the reference's, the
	greater of the two directions', in texels of the character the pieces are cut from: the mean, and the share
	of the reference's pixels within one texel (a missing one is not)."""
	w, h = (CHARACTER_SCALE * s[k] for k in ("TEXTURE_WIDTH", "TEXTURE_HEIGHT"))
	off = [max(abs(r[0] - o[0]) * w, abs(r[1] - o[1]) * h) for r, o in zip(reference, picture)
		if r is not None and o is not None]
	drawn = sum(1 for r in reference if r is not None)
	return (sum(off) / max(len(off), 1), sum(1 for d in off if d <= 1.0) / max(drawn, 1))


def pieces_vram(s, columns, rows):
	"""The VDP1 VRAM the pieces of the scene's character (CHARACTER_SCALE) add to the whole one's: none with one
	column, whose pieces are its own rows, and a copy of it, column by column, with more (tlist.c
	tlist_pieces_make). It fails when they are not pieces the VDP1 takes."""
	width, height = (CHARACTER_SCALE * s[k] for k in ("TEXTURE_WIDTH", "TEXTURE_HEIGHT"))
	size = width * height * DOT_BYTES
	if (width % (columns * CHARACTER_WIDTH_UNIT) or height % rows
			or (size // (columns * rows)) % CHARACTER_BOUNDARY):
		raise SystemExit("near_texture: a %dx%d character has no %dx%d pieces" % (width, height, columns, rows))
	return size if columns > 1 else 0


def measure_case(s, frame, case, distance):
	"""One near case's numbers: its z, the reference's pixel count, each option's right, wrong and missing over
	the screen, and (#147) the whole face's and each of GRIDS's {"counts", "texels", "quads", "vram"}."""
	scene = mode_scene(s, frame, case)
	mesh = scene["meshes"][s["NEAR_MESH"]]
	poly = mesh["polygons"][NEAR_POLYGON]
	near = projection.near_far(distance, scene["near_level"], scene["far_level"])[0]
	reference = reference_picture(scene, mesh, poly, near, distance)
	R = sum(1 for c in reference if c is not None)
	name = "%s %s" % (mesh["name"], poly["name"])
	z = s["near_cases"][case * s["NEAR_CASE_FIELDS"] + mic3d.NEAR_CASE_Z]

	def measured(drawn, vram):
		picture, quads = drawn
		return {"counts": counts(s, reference, picture), "texels": texel_distance(s, reference, picture),
			"quads": quads, "vram": vram}

	whole = measured(whole_character_picture(scene, name), 0)
	grids = {}
	for grid in GRIDS:
		grids[grid] = measured(pieces_picture(scene, mesh, poly, near, distance, *grid), pieces_vram(s, *grid))
	return {"z": z, "R": R,
		"culled": counts(s, reference, [None] * (SW * SH)),
		"whole character on each quad": whole["counts"],
		"whole face until a corner is behind the eye": counts(s, reference,
			whole_face_picture(scene, mesh, poly, distance)),
		"whole": whole, "grids": grids}


def run_control(s, frame, distance):
	"""The control: the model on scene.h's own textured quad, far and facing the camera, must draw every
	pixel of it and the right colour at CONTROL_RIGHT_SHARE of them. Prints the numbers either way."""
	scene = mode_scene(s, frame)
	mesh = scene["meshes"][CONTROL_MESH]
	poly = mesh["polygons"][CONTROL_POLYGON]
	near = projection.near_far(distance, scene["near_level"], scene["far_level"])[0]
	reference = reference_picture(scene, mesh, poly, near, distance)
	R = sum(1 for c in reference if c is not None)
	right, wrong, missing = counts(s, reference, whole_character_picture(scene, "%s %s" % (mesh["name"],
		poly["name"]))[0])
	ok = R > 0 and missing == 0 and right >= CONTROL_RIGHT_SHARE * R
	print("control: %s %s  reference %d  right %d (%.1f %%)  wrong %d  missing %d  %s" % (mesh["name"],
		poly["name"], R, right, 100.0 * right / max(R, 1), wrong, missing, "ok" if ok else "FAILED"))
	return ok


def print_table(cases):
	"""The table: a line a case and option with its counts, then the best option."""
	print("case  z  option  reference  right  wrong  missing")
	for n, data in enumerate(cases):
		for option in OPTIONS:
			right, wrong, missing = data[option]
			pct = "-" if data["R"] == 0 else "%.1f" % (100.0 * right / data["R"])
			print("case %d z %s  %s  reference %d  right %d (%s %%)  wrong %d  missing %d"
				% (n, data["z"], option, data["R"], right, pct, wrong, missing))
	totals = dict((o, sum(d[o][0] - d[o][1] for d in cases)) for o in OPTIONS)
	print("best: %s" % max(OPTIONS, key=lambda o: totals[o]))


def print_pieces(s, cases):
	"""The floor whole and as pieces (#147), a line a case and grid. Returns the cases where GRID_WANTED is not
	closer than the whole face, or leaves a pixel out."""
	print("\nas pieces, with a character of %dx%d dots (RGB, %d bytes): case  z  columns x rows  right pixels  "
		"texels from perspective  quads  VDP1 VRAM added" % (CHARACTER_SCALE * s["TEXTURE_WIDTH"],
		CHARACTER_SCALE * s["TEXTURE_HEIGHT"], pieces_vram(s, 2, 1)))
	worse = []
	for n, data in enumerate(cases):
		if data["R"] == 0:
			continue
		for grid, m in [(None, data["whole"])] + sorted(data["grids"].items()):
			right, _, missing = m["counts"]
			print("case %d z %s  %s  right %d (%.1f %%)  missing %d  %.2f texels, %.1f %% within one  quads %d  "
				"VRAM %d" % (n, data["z"], "%dx%d" % grid if grid else "whole", right, 100.0 * right / data["R"],
				missing, m["texels"][0], 100.0 * m["texels"][1], m["quads"], m["vram"]))
		whole, pieces = data["whole"], data["grids"][GRID_WANTED]
		if (pieces["counts"][0] <= whole["counts"][0] or pieces["texels"][0] >= whole["texels"][0]
				or pieces["counts"][2] > whole["counts"][2]):
			worse.append(n)
	return worse


def main():
	"""Read scene.h, run the control, then print the table and the pieces'."""
	parser = argparse.ArgumentParser(description="What a textured face cut by the near plane can draw.")
	parser.add_argument("--scene", default=DEFAULT_SCENE, help="the scene.h to read")
	parser.add_argument("--mode", type=int, help="measure in this row of scene_mode_cases (#111), not 352x224")
	args = parser.parse_args()
	s = chipcheck.read_scene(args.scene)
	if args.mode is not None:
		set_mode(mic3d.scene_mode(s, args.mode))
		print("mode %d: %s" % (args.mode, mic3d.mode_name(MODE)))
	frame = s["frames"][s["NEAR_FRAME_INDEX"]]
	distance = projection.view_distance(mic3d.scene_at(s, frame, None, 0)["fov"], MODE["unit"][0])
	ncases = len(s["near_cases"]) // s["NEAR_CASE_FIELDS"]
	if not run_control(s, frame, distance):
		return 2
	cases = [measure_case(s, frame, c, distance) for c in range(ncases)]
	print_table(cases)
	worse = print_pieces(s, cases)
	if worse:
		print("near_texture: %dx%d pieces are no closer than the whole face in case %s" % (GRID_WANTED + (
			", ".join(map(str, worse)),)))
		return 1
	print("near_texture: %dx%d pieces are closer than the whole face in every case the floor is drawn" % GRID_WANTED)
	return 0


if __name__ == "__main__":
	sys.exit(main())
