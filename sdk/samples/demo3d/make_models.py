#!/usr/bin/env python3
"""
Name:         make_models.py
Description:  Writes the 3D tech demo's models (#666) as Wavefront OBJ and MTL files, which satasset's mesh format
              converts at build time: the ground's sixteen tiles (hills round a flat valley the camera flies along), the
              obelisk, the pyramid, the ring and the crystal. All made for this repository, CC0 (sdk/ASSETS.md). Y is
              up; every face is counter-clockwise seen from outside, so (C - A) x (D - B) points out of it, the rule
              satasset works the faces' normals out by (tools/asset/model.c). The output is the same byte for byte on
              every run.
Version:      0.1.1
Created:      17-12-2026
Modified:     21-12-2026 (0.1.1: who works the normals out, #618; the models are the same)
Author:       Sebastian Toyos

    py make_models.py [<folder>]      (default: models/ beside this script)
"""

import math
import os
import sys

# Ground geometry constants.
GROUND_HALF_EXTENT = 1200.0  # half-size of the whole ground in world units (x and z run -1200..1200)
GROUND_CELL_SIZE = 100.0  # side length of one ground cell
GROUND_CELLS_PER_SIDE = 24  # number of cells along each axis of the whole ground
GROUND_TILE_CELLS = 6  # cells along each axis in one tile: small enough that main.c's cull leaves most tiles out
GROUND_TILE_GRID = 7  # grid points along each axis in one tile (GROUND_TILE_CELLS + 1)
GROUND_TILES_PER_SIDE = 4  # tiles per axis (24 / 6)

# Terrain height constants.
PATH_RADIUS = 700.0  # radius of the flat valley the camera flies through
VALLEY_INNER = 80.0  # distance from the path where terrain starts rising
VALLEY_OUTER = 260.0  # distance from the path where terrain is fully raised
TERRAIN_BASE_AMP_1 = 70.0  # amplitude of the first terrain sine/cosine term
TERRAIN_BASE_FREQ_X = 173.0  # x frequency divisor of the first terrain term
TERRAIN_BASE_FREQ_Z = 211.0  # z frequency divisor of the first terrain term
TERRAIN_BASE_AMP_2 = 45.0  # amplitude of the second terrain sine term
TERRAIN_BASE_FREQ_2 = 137.0  # frequency divisor of the second terrain term
TERRAIN_BASE_AMP_3 = 30.0  # amplitude of the third terrain cosine term
TERRAIN_BASE_FREQ_3 = 97.0  # frequency divisor of the third terrain term
TERRAIN_BASE_OFFSET = 120.0  # offset added to the base terrain before flattening
TERRAIN_MIN_HEIGHT = 0.0  # floor applied to the raised terrain before flattening
HEIGHT_ROUND_SCALE = 4.0  # reciprocal of the 0.25 height quantum
CLAMP_LOW = 0.0  # lower bound for the valley blend factor
CLAMP_HIGH = 1.0  # upper bound for the valley blend factor
SMOOTHSTEP_CUBIC = 3.0  # cubic coefficient in t*t*(3 - 2*t)
SMOOTHSTEP_QUADRATIC = 2.0  # quadratic coefficient in t*t*(3 - 2*t)
TERRAIN_PHASE_Z_WEIGHT = 2.0  # weight of z in the (x + 2*z) sine phase
TERRAIN_PHASE_X_WEIGHT = 3.0  # weight of x in the (3*x - z) cosine phase
TERRAIN_PHASE_Z_SIGN = -1.0  # sign of z in the (3*x - z) cosine phase

# Ground material thresholds.
GROUND_MEAN_VALLEY_MAX = 8.0  # mean height below this selects valley
GROUND_MEAN_GRASS_MAX = 90.0  # mean height below this selects grass
GROUND_MEAN_ROCK_MAX = 170.0  # mean height below this selects rock

# Shared parity constants.
PARITY_MASK = 1  # bit mask used for checkerboard parity
PARITY_MODULUS = 2  # modulus used for alternating ring materials

# Material table: 5-bit RGB triplets, divided by 31 when written to MTL.
MATERIALS_5BIT = {
	"valley": (7, 10, 9),
	"grass_a": (8, 14, 7),
	"grass_b": (9, 15, 8),
	"rock_a": (13, 12, 11),
	"rock_b": (12, 11, 11),
	"peak": (20, 21, 24),
	"stone": (14, 14, 15),
	"cap": (24, 19, 6),
	"sandstone": (20, 16, 10),
	"gold_a": (24, 18, 5),
	"gold_b": (22, 14, 4),
	"crystal_a": (10, 20, 24),
	"crystal_b": (18, 8, 22),
}
MATERIAL_CHANNEL_MAX = 31.0  # maximum 5-bit channel value

# Obelisk constants.
OBELISK_BASE_HALF = 18.0  # half-width of the obelisk base square
OBELISK_SHAFT_HALF = 12.0  # half-width of the obelisk shaft top
OBELISK_SHAFT_Y = 220.0  # height of the obelisk shaft top
OBELISK_APEX_Y = 260.0  # height of the obelisk apex

# Pyramid constants.
PYRAMID_BASE_HALF = 90.0  # half-width of the pyramid base square
PYRAMID_APEX_Y = 110.0  # height of the pyramid apex

# Ring constants.
RING_MAJOR_RADIUS = 70.0  # major radius of the torus
RING_MINOR_RADIUS = 9.0  # minor radius of the torus cross-section
RING_MAJOR_SEGMENTS = 12  # number of major segments around the ring
RING_MINOR_SEGMENTS = 4  # number of minor points around the cross-section
RING_MAJOR_MIDPOINT = 0.5  # half a major segment, used to pick the tube centre line
TWO_PI = 2.0 * math.pi  # full turn in radians
RING_MAJOR_STEP = TWO_PI / RING_MAJOR_SEGMENTS  # angle step between major segments
RING_MINOR_STEP = TWO_PI / RING_MINOR_SEGMENTS  # angle step between minor points

# Crystal constants.
CRYSTAL_RADIUS = 22.0  # equatorial radius of the crystal octahedron
CRYSTAL_HALF_HEIGHT = 45.0  # half-height of the crystal octahedron

# Shared coordinate constant.
ORIGIN = 0.0  # zero coordinate for centred axes and base planes


def fmt2(value):
	"""Format a coordinate with %.2f, avoiding a negative-zero artifact."""
	text = "%.2f" % value
	if text == "-0.00":
		return "0.00"
	return text


def fmt4(value):
	"""Format an MTL channel with %.4f."""
	return "%.4f" % value


def ground_height(x, z):
	"""Return the rounded terrain height at world position (x, z)."""
	r = math.sqrt(x * x + z * z)
	d = abs(r - PATH_RADIUS)
	base = (
		TERRAIN_BASE_AMP_1
		* math.sin(x / TERRAIN_BASE_FREQ_X)
		* math.cos(z / TERRAIN_BASE_FREQ_Z)
		+ TERRAIN_BASE_AMP_2
		* math.sin((x + TERRAIN_PHASE_Z_WEIGHT * z) / TERRAIN_BASE_FREQ_2)
		+ TERRAIN_BASE_AMP_3
		* math.cos(
			(TERRAIN_PHASE_X_WEIGHT * x + TERRAIN_PHASE_Z_SIGN * z)
			/ TERRAIN_BASE_FREQ_3
		)
	)
	t = (d - VALLEY_INNER) / (VALLEY_OUTER - VALLEY_INNER)
	if t < CLAMP_LOW:
		t = CLAMP_LOW
	elif t > CLAMP_HIGH:
		t = CLAMP_HIGH
	flat = t * t * (SMOOTHSTEP_CUBIC - SMOOTHSTEP_QUADRATIC * t)
	h = flat * max(TERRAIN_MIN_HEIGHT, TERRAIN_BASE_OFFSET + base)
	return round(h * HEIGHT_ROUND_SCALE) / HEIGHT_ROUND_SCALE


def sub(a, b):
	"""Subtract two 3D points."""
	return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
	"""Cross product of two 3D vectors."""
	return (
		a[1] * b[2] - a[2] * b[1],
		a[2] * b[0] - a[0] * b[2],
		a[0] * b[1] - a[1] * b[0],
	)


def dot(a, b):
	"""Dot product of two 3D vectors."""
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def face_center(points, corners):
	"""Return the average position of a face's corners."""
	sx = ORIGIN
	sy = ORIGIN
	sz = ORIGIN
	for index in corners:
		p = points[index]
		sx += p[0]
		sy += p[1]
		sz += p[2]
	count = len(corners)
	return (sx / count, sy / count, sz / count)


def face_normal(points, corners):
	"""Return (C - A) x (D - B), with D = C for a triangle."""
	a = points[corners[0]]
	b = points[corners[1]]
	c = points[corners[2]]
	if len(corners) > 3:
		d = points[corners[3]]
	else:
		d = c
	return cross(sub(c, a), sub(d, b))


def orient_face(points, corners, inside_point):
	"""Flip a face's corner order when its normal points toward inside_point."""
	normal = face_normal(points, corners)
	center = face_center(points, corners)
	outward = sub(center, inside_point)
	if dot(normal, outward) < ORIGIN:
		return tuple(reversed(corners))
	return tuple(corners)


def centroid(points):
	"""Return the average of all model points, used as an interior reference."""
	sx = ORIGIN
	sy = ORIGIN
	sz = ORIGIN
	for p in points:
		sx += p[0]
		sy += p[1]
		sz += p[2]
	count = len(points)
	return (sx / count, sy / count, sz / count)


def write_model(out_dir, name, description, points, faces):
	"""Write <name>.obj and <name>.mtl for one model."""
	used_materials = []
	seen_materials = set()
	for material, _corners in faces:
		if material not in seen_materials:
			seen_materials.add(material)
			used_materials.append(material)

	obj_path = os.path.join(out_dir, name + ".obj")
	with open(obj_path, "w", encoding="ascii", newline="\n") as obj_file:
		obj_file.write("# Name: %s.obj\n" % name)
		obj_file.write("# made by make_models.py (#666), CC0, %s\n" % description)
		obj_file.write("mtllib %s.mtl\n" % name)
		for p in points:
			obj_file.write(
				"v %s %s %s\n" % (fmt2(p[0]), fmt2(p[1]), fmt2(p[2]))
			)
		previous_material = None
		for material, corners in faces:
			if material != previous_material:
				obj_file.write("usemtl %s\n" % material)
				previous_material = material
			indices = " ".join(str(index + 1) for index in corners)
			obj_file.write("f %s\n" % indices)

	mtl_path = os.path.join(out_dir, name + ".mtl")
	with open(mtl_path, "w", encoding="ascii", newline="\n") as mtl_file:
		mtl_file.write("# Name: %s.mtl\n" % name)
		mtl_file.write(
			"# made by make_models.py (#666), CC0, materials for %s.obj\n" % name
		)
		for material in used_materials:
			r, g, b = MATERIALS_5BIT[material]
			mtl_file.write("newmtl %s\n" % material)
			mtl_file.write(
				"Kd %s %s %s\n"
				% (
					fmt4(r / MATERIAL_CHANNEL_MAX),
					fmt4(g / MATERIAL_CHANNEL_MAX),
					fmt4(b / MATERIAL_CHANNEL_MAX),
				)
			)


def make_ground_tile(tx, tz):
	"""Build one ground tile's points and faces."""
	points = []
	for j in range(GROUND_TILE_GRID):
		z = -GROUND_HALF_EXTENT + (tz * GROUND_TILE_CELLS + j) * GROUND_CELL_SIZE
		for i in range(GROUND_TILE_GRID):
			x = -GROUND_HALF_EXTENT + (tx * GROUND_TILE_CELLS + i) * GROUND_CELL_SIZE
			points.append((x, ground_height(x, z), z))

	faces = []
	for j in range(GROUND_TILE_CELLS):
		for i in range(GROUND_TILE_CELLS):
			a = j * GROUND_TILE_GRID + i
			b = (j + 1) * GROUND_TILE_GRID + i
			c = (j + 1) * GROUND_TILE_GRID + (i + 1)
			d = j * GROUND_TILE_GRID + (i + 1)
			corners = (a, b, c, d)
			mean_height = (
				points[a][1] + points[b][1] + points[c][1] + points[d][1]
			) / len(corners)
			global_i = tx * GROUND_TILE_CELLS + i
			global_j = tz * GROUND_TILE_CELLS + j
			parity = (global_i + global_j) & PARITY_MASK
			if mean_height < GROUND_MEAN_VALLEY_MAX:
				material = "valley"
			elif mean_height < GROUND_MEAN_GRASS_MAX:
				material = "grass_a" if parity == 0 else "grass_b"
			elif mean_height < GROUND_MEAN_ROCK_MAX:
				material = "rock_a" if parity == 0 else "rock_b"
			else:
				material = "peak"
			faces.append((material, corners))
	return points, faces


def make_obelisk():
	"""Build the obelisk model."""
	points = [
		(-OBELISK_BASE_HALF, ORIGIN, -OBELISK_BASE_HALF),
		(OBELISK_BASE_HALF, ORIGIN, -OBELISK_BASE_HALF),
		(OBELISK_BASE_HALF, ORIGIN, OBELISK_BASE_HALF),
		(-OBELISK_BASE_HALF, ORIGIN, OBELISK_BASE_HALF),
		(-OBELISK_SHAFT_HALF, OBELISK_SHAFT_Y, -OBELISK_SHAFT_HALF),
		(OBELISK_SHAFT_HALF, OBELISK_SHAFT_Y, -OBELISK_SHAFT_HALF),
		(OBELISK_SHAFT_HALF, OBELISK_SHAFT_Y, OBELISK_SHAFT_HALF),
		(-OBELISK_SHAFT_HALF, OBELISK_SHAFT_Y, OBELISK_SHAFT_HALF),
		(ORIGIN, OBELISK_APEX_Y, ORIGIN),
	]
	inside = centroid(points)
	faces = []
	for q in range(4):
		q_next = (q + 1) % 4
		corners = (q, q_next, q_next + 4, q + 4)
		faces.append(("stone", orient_face(points, corners, inside)))
	for q in range(4):
		q_next = (q + 1) % 4
		corners = (q + 4, q_next + 4, 8)
		faces.append(("cap", orient_face(points, corners, inside)))
	return points, faces


def make_pyramid():
	"""Build the pyramid model."""
	points = [
		(-PYRAMID_BASE_HALF, ORIGIN, -PYRAMID_BASE_HALF),
		(PYRAMID_BASE_HALF, ORIGIN, -PYRAMID_BASE_HALF),
		(PYRAMID_BASE_HALF, ORIGIN, PYRAMID_BASE_HALF),
		(-PYRAMID_BASE_HALF, ORIGIN, PYRAMID_BASE_HALF),
		(ORIGIN, PYRAMID_APEX_Y, ORIGIN),
	]
	inside = centroid(points)
	faces = []
	for q in range(4):
		q_next = (q + 1) % 4
		corners = (q, q_next, 4)
		faces.append(("sandstone", orient_face(points, corners, inside)))
	return points, faces


def make_ring():
	"""Build the ring model."""
	points = []
	for s in range(RING_MAJOR_SEGMENTS):
		a = s * RING_MAJOR_STEP
		ca = math.cos(a)
		sa = math.sin(a)
		for k in range(RING_MINOR_SEGMENTS):
			b = k * RING_MINOR_STEP
			cb = math.cos(b)
			sb = math.sin(b)
			radius = RING_MAJOR_RADIUS + RING_MINOR_RADIUS * cb
			points.append(
				(radius * ca, radius * sa, RING_MINOR_RADIUS * sb)
			)

	faces = []
	for s in range(RING_MAJOR_SEGMENTS):
		s_next = (s + 1) % RING_MAJOR_SEGMENTS
		a_mid = (s + RING_MAJOR_MIDPOINT) * RING_MAJOR_STEP
		tube_center = (
			RING_MAJOR_RADIUS * math.cos(a_mid),
			RING_MAJOR_RADIUS * math.sin(a_mid),
			ORIGIN,
		)
		for k in range(RING_MINOR_SEGMENTS):
			k_next = (k + 1) % RING_MINOR_SEGMENTS
			corners = (
				s * RING_MINOR_SEGMENTS + k,
				s * RING_MINOR_SEGMENTS + k_next,
				s_next * RING_MINOR_SEGMENTS + k_next,
				s_next * RING_MINOR_SEGMENTS + k,
			)
			material = "gold_a" if s % PARITY_MODULUS == 0 else "gold_b"
			faces.append(
				(material, orient_face(points, corners, tube_center))
			)
	return points, faces


def make_crystal():
	"""Build the crystal model."""
	points = [
		(ORIGIN, CRYSTAL_HALF_HEIGHT, ORIGIN),
		(CRYSTAL_RADIUS, ORIGIN, ORIGIN),
		(ORIGIN, ORIGIN, CRYSTAL_RADIUS),
		(-CRYSTAL_RADIUS, ORIGIN, ORIGIN),
		(ORIGIN, ORIGIN, -CRYSTAL_RADIUS),
		(ORIGIN, -CRYSTAL_HALF_HEIGHT, ORIGIN),
	]
	inside = centroid(points)
	faces = []
	for q in range(4):
		q_next = (q + 1) % 4
		upper = (0, 1 + q, 1 + q_next)
		faces.append(("crystal_a", orient_face(points, upper, inside)))
	for q in range(4):
		q_next = (q + 1) % 4
		lower = (5, 1 + q, 1 + q_next)
		faces.append(("crystal_b", orient_face(points, lower, inside)))
	return points, faces


def main():
	"""Write all models into the requested folder."""
	if len(sys.argv) > 1:
		out_dir = sys.argv[1]
	else:
		out_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "models")
	os.makedirs(out_dir, exist_ok=True)

	for tx in range(GROUND_TILES_PER_SIDE):
		for tz in range(GROUND_TILES_PER_SIDE):
			name = "ground%d%d" % (tx, tz)
			points, faces = make_ground_tile(tx, tz)
			write_model(
				out_dir,
				name,
				"ground tile %d%d" % (tx, tz),
				points,
				faces,
			)

	points, faces = make_obelisk()
	write_model(out_dir, "obelisk", "obelisk", points, faces)

	points, faces = make_pyramid()
	write_model(out_dir, "pyramid", "pyramid", points, faces)

	points, faces = make_ring()
	write_model(out_dir, "ring", "ring", points, faces)

	points, faces = make_crystal()
	write_model(out_dir, "crystal", "crystal", points, faces)


if __name__ == "__main__":
	main()
