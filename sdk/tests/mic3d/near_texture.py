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
#               textured quad, far and facing the camera, where it must be right.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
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
# The inverse bilinear map's degeneracy guard: below this the quad is taken as a triangle or a line.
EPS = 1e-9
# The options the table compares, in the order it prints them.
OPTIONS = ("culled", "whole character on each quad", "whole face until a corner is behind the eye")
# scene.h beside this script.
DEFAULT_SCENE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "scene.h")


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
	direction = (-x / distance, y / distance, -1.0)
	denom = vec_dot(normal, direction)
	if abs(denom) < EPS:
		return None
	t = vec_dot(normal, origin) / denom
	if t <= 0.0:
		return None
	return [t * direction[i] for i in range(3)]


def reference_picture(s, scene, mesh, poly, near, distance):
	"""The perspective-correct face: a screen grid, each pixel centre's colour where the eye ray meets
	the face in front of the near plane and inside the quad, else None. The hit is carried back to
	mesh space for its texel: the character's x runs A to B, its y A to D."""
	view_r, view_t = view_transform(scene, mesh)
	corners = [mesh["points"][i] for i in poly["indices"]]
	vc = [vec_add(projection.mat_vec(view_r, p), view_t) for p in corners]
	normal = vec_cross(vec_sub(vc[1], vc[0]), vec_sub(vc[3], vc[0]))
	inv = transpose(view_r)
	ab = vec_sub(corners[1], corners[0])
	ad = vec_sub(corners[3], corners[0])
	ab2 = vec_dot(ab, ab)
	ad2 = vec_dot(ad, ad)
	w, h = s["TEXTURE_WIDTH"], s["TEXTURE_HEIGHT"]
	texture = s["texture"]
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
			tx = min(int(abs(su) * w), w - 1)
			ty = min(int(abs(tv) * h), h - 1)
			picture[py * SW + px] = texture[ty * w + tx]
	return picture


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


def draw_bilinear(picture, quad, ctrl, s):
	"""The whole character over the screen quad A B C D: a pixel centre is drawn when it has a solution
	u, v in 0..1 of the bilinear map, its texel the solution with ctrl's flips."""
	w, h = s["TEXTURE_WIDTH"], s["TEXTURE_HEIGHT"]
	texture = s["texture"]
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
			tx = min(int(u * w), w - 1)
			ty = min(int(v * h), h - 1)
			picture[py * SW + px] = texture[ty * w + tx]


def whole_character_picture(s, scene, name):
	"""What render.c does now: the whole character over every drawn face of the near polygon, the
	whole face or its cut pieces, in the order the VDP1 reads them."""
	picture = [None] * (SW * SH)
	for face in projection.project(scene)["faces"]:
		if face["name"] == name or face["name"].startswith(name + " piece"):
			draw_bilinear(picture, face["vertices"], face["ctrl"], s)
	return picture


def whole_face_picture(s, scene, mesh, poly, distance):
	"""The uncut face with the whole character, drawn only when every corner is in front of the eye
	and every projected coordinate fits the VDP1's range; otherwise nothing."""
	view_r, view_t = view_transform(scene, mesh)
	quad = []
	for i in poly["indices"]:
		v = vec_add(projection.mat_vec(view_r, mesh["points"][i]), view_t)
		if v[2] >= 0.0:
			return [None] * (SW * SH)
		x = distance / v[2] * v[0]
		y = -distance / v[2] * v[1]
		if abs(x) > projection.VDP1_VERTEX_MAX or abs(y) > projection.VDP1_VERTEX_MAX:
			return [None] * (SW * SH)
		quad.append((x, y))
	picture = [None] * (SW * SH)
	draw_bilinear(picture, quad, 0, s)
	return picture


def counts(reference, picture):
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
		elif r == o:
			right += 1
		else:
			wrong += 1
	return (right, wrong, missing)


def measure_case(s, frame, case, distance):
	"""One near case's numbers: its z, the reference's pixel count, and each option's right, wrong and
	missing over the screen."""
	scene = mic3d.scene_at(s, frame, None, case)
	mesh = scene["meshes"][s["NEAR_MESH"]]
	poly = mesh["polygons"][NEAR_POLYGON]
	near = projection.near_far(distance, scene["near_level"], scene["far_level"])[0]
	reference = reference_picture(s, scene, mesh, poly, near, distance)
	R = sum(1 for c in reference if c is not None)
	name = "%s %s" % (mesh["name"], poly["name"])
	z = s["near_cases"][case * s["NEAR_CASE_FIELDS"] + mic3d.NEAR_CASE_Z]
	return {"z": z, "R": R,
		"culled": counts(reference, [None] * (SW * SH)),
		"whole character on each quad": counts(reference, whole_character_picture(s, scene, name)),
		"whole face until a corner is behind the eye": counts(reference,
			whole_face_picture(s, scene, mesh, poly, distance))}


def run_control(s, frame, distance):
	"""The control: the model on scene.h's own textured quad, far and facing the camera, must draw every
	pixel of it and the right colour at CONTROL_RIGHT_SHARE of them. Prints the numbers either way."""
	scene = mic3d.scene_at(s, frame)
	mesh = scene["meshes"][CONTROL_MESH]
	poly = mesh["polygons"][CONTROL_POLYGON]
	near = projection.near_far(distance, scene["near_level"], scene["far_level"])[0]
	reference = reference_picture(s, scene, mesh, poly, near, distance)
	R = sum(1 for c in reference if c is not None)
	right, wrong, missing = counts(reference, whole_character_picture(s, scene, "%s %s" % (mesh["name"],
		poly["name"])))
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


def main():
	"""Read scene.h, run the control, then print the table."""
	parser = argparse.ArgumentParser(description="What a textured face cut by the near plane can draw.")
	parser.add_argument("--scene", default=DEFAULT_SCENE, help="the scene.h to read")
	args = parser.parse_args()
	s = chipcheck.read_scene(args.scene)
	frame = s["frames"][s["NEAR_FRAME_INDEX"]]
	distance = projection.view_distance(mic3d.scene_at(s, frame, None, 0)["fov"])
	ncases = len(s["near_cases"]) // s["NEAR_CASE_FIELDS"]
	if not run_control(s, frame, distance):
		return 2
	cases = [measure_case(s, frame, c, distance) for c in range(ncases)]
	print_table(cases)
	return 0


if __name__ == "__main__":
	sys.exit(main())
