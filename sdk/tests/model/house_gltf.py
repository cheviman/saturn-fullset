#!/usr/bin/env python3
# Name:         house_gltf.py
# Description:  Writes #141's glTF 2.0 test models from house_tri.obj and house.mtl: house_tri.gltf with its
#               buffer in house_tri.bin, and house_tri.glb, the same model in one file. satasset's mesh format
#               must make of both the mesh it makes of house_tri.obj (satasset_test.py), and model.py checks
#               the disc model_house_gltf that draws house_tri.glb.
# Version:      0.1.0
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos
#
# Written from the Khronos glTF 2.0 specification. The models are laid out to go through the parts of a reader
# a plain export may skip: one primitive a material, in the order the OBJ first uses them; POSITION and NORMAL
# interleaved in one bufferView (byteStride 24) and each primitive's accessors at an offset in it; the indices
# as unsigned shorts in a bufferView of their own; and the mesh under a node that is scaled by 2 and moved up
# by 10, with the positions stored as (p - T) / 2, so the node's matrix must be applied to give the OBJ's
# coordinates back. Every value of house.obj is a multiple of 0.5, so the stored ones are multiples of 0.25,
# which a float holds exactly: the reader's doubles are the OBJ's. The normals are the OBJ's vn as they are;
# the node's scale turns them by the inverse transpose, half their length, and satasset normalizes both.
#
#     py sdk/tests/model/house_gltf.py
#
#? No modelling tool wrote these files: they are this script's reading of the specification, and the reader
#? is checked against them and against the OBJ. A model a tool exported is still to be tried (#141).

import json
import pathlib
import struct

HERE = pathlib.Path(__file__).resolve().parent
OBJ = HERE / "house_tri.obj"
MTL = HERE / "house.mtl"

# The node's transform (glTF 2.0 specification, 5.25 Node: translation, scale).
NODE_TRANSLATION = (0.0, 10.0, 0.0)
NODE_SCALE = 2.0

# Component types and targets (specification, 5.1 Accessor, 5.11 Buffer View).
FLOAT = 5126
UNSIGNED_SHORT = 5123
ARRAY_BUFFER = 34962
ELEMENT_ARRAY_BUFFER = 34963
# A vertex: POSITION then NORMAL, three floats each.
VERTEX_BYTES = 24
NORMAL_OFFSET = 12
INDEX_BYTES = 2
# Mode 4, triangles (specification, 5.24 Mesh Primitive).
TRIANGLES = 4

# The GLB container (specification, 4.4 GLB File Format): magic "glTF", version 2, chunks of JSON and BIN,
# each padded to 4 bytes, the JSON with spaces and the BIN with zeros.
GLB_MAGIC = 0x46546C67
GLB_VERSION = 2
CHUNK_JSON = 0x4E4F534A
CHUNK_BIN = 0x004E4942
GLB_ALIGN = 4


def read_mtl(path):
	"""{name: (r, g, b)} from newmtl and Kd."""
	colors, name = {}, None
	for line in path.read_text(encoding="utf-8").splitlines():
		t = line.split()
		if not t or t[0].startswith("#"):
			continue
		if t[0] == "newmtl":
			name = t[1]
		elif t[0] == "Kd":
			colors[name] = tuple(float(x) for x in t[1:4])
	return colors


def read_obj(path):
	"""(vertices, normals, faces): faces [(material, [(v, vn)] * 3)], indices from 0."""
	v, vn, faces, material = [], [], [], None
	for line in path.read_text(encoding="utf-8").splitlines():
		t = line.split()
		if not t or t[0].startswith("#"):
			continue
		if t[0] == "v":
			v.append(tuple(float(x) for x in t[1:4]))
		elif t[0] == "vn":
			vn.append(tuple(float(x) for x in t[1:4]))
		elif t[0] == "usemtl":
			material = t[1]
		elif t[0] == "f":
			corners = []
			for c in t[1:]:
				a, _, b = c.split("/")
				corners.append((int(a) - 1, int(b) - 1))
			if len(corners) != 3:
				raise SystemExit("house_gltf: %s has a face of %d corners: glTF holds triangles" % (path.name, len(corners)))
			faces.append((material, corners))
	return v, vn, faces


def build():
	"""The glTF's JSON (without its buffer's uri) and its binary buffer."""
	v, vn, faces = read_obj(OBJ)
	colors = read_mtl(MTL)
	materials = []
	for m, _ in faces:
		if m not in materials:
			materials.append(m)
	vertex_data, index_data = bytearray(), bytearray()
	accessors, primitives = [], []
	for m in materials:
		# The primitive's own vertices: each distinct (v, vn) of its faces, in the order they first come.
		order, index = [], {}
		indices = []
		for fm, corners in faces:
			if fm != m:
				continue
			for c in corners:
				if c not in index:
					index[c] = len(order)
					order.append(c)
				indices.append(index[c])
		first = len(vertex_data)
		for pv, pn in order:
			p = [(a - t) / NODE_SCALE for a, t in zip(v[pv], NODE_TRANSLATION)]
			vertex_data += struct.pack("<3f", *p) + struct.pack("<3f", *vn[pn])
		low = [min(((v[pv][i] - NODE_TRANSLATION[i]) / NODE_SCALE) for pv, _ in order) for i in range(3)]
		high = [max(((v[pv][i] - NODE_TRANSLATION[i]) / NODE_SCALE) for pv, _ in order) for i in range(3)]
		index_first = len(index_data)
		for i in indices:
			index_data += struct.pack("<H", i)
		a = len(accessors)
		accessors.append({"bufferView": 0, "byteOffset": first, "componentType": FLOAT, "count": len(order),
			"type": "VEC3", "min": low, "max": high})
		accessors.append({"bufferView": 0, "byteOffset": first + NORMAL_OFFSET, "componentType": FLOAT,
			"count": len(order), "type": "VEC3"})
		accessors.append({"bufferView": 1, "byteOffset": index_first, "componentType": UNSIGNED_SHORT,
			"count": len(indices), "type": "SCALAR"})
		primitives.append({"attributes": {"POSITION": a, "NORMAL": a + 1}, "indices": a + 2,
			"material": materials.index(m), "mode": TRIANGLES})
	while len(vertex_data) % GLB_ALIGN:
		vertex_data += b"\0"
	data = bytes(vertex_data) + bytes(index_data)
	while len(data) % GLB_ALIGN:
		data += b"\0"
	gltf = {
		"asset": {"version": "2.0", "generator": "saturn-fullset house_gltf.py"},
		"scene": 0,
		"scenes": [{"nodes": [0]}],
		"nodes": [{"name": "house", "mesh": 0, "translation": list(NODE_TRANSLATION),
			"scale": [NODE_SCALE] * 3}],
		"meshes": [{"name": "house", "primitives": primitives}],
		"materials": [{"name": m, "pbrMetallicRoughness": {"baseColorFactor": list(colors[m]) + [1.0]}}
			for m in materials],
		"buffers": [{"byteLength": len(data)}],
		"bufferViews": [
			{"buffer": 0, "byteOffset": 0, "byteLength": len(vertex_data), "byteStride": VERTEX_BYTES,
				"target": ARRAY_BUFFER},
			{"buffer": 0, "byteOffset": len(vertex_data), "byteLength": len(index_data),
				"target": ELEMENT_ARRAY_BUFFER}],
		"accessors": accessors,
	}
	return gltf, data


def main():
	gltf, data = build()
	(HERE / "house_tri.bin").write_bytes(data)
	text = dict(gltf)
	text["buffers"] = [{"byteLength": len(data), "uri": "house_tri.bin"}]
	(HERE / "house_tri.gltf").write_text(json.dumps(text, indent=1) + "\n", encoding="utf-8", newline="\n")
	js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
	js += b" " * (-len(js) % GLB_ALIGN)
	total = 12 + 8 + len(js) + 8 + len(data)
	glb = (struct.pack("<III", GLB_MAGIC, GLB_VERSION, total) + struct.pack("<II", len(js), CHUNK_JSON) + js
		+ struct.pack("<II", len(data), CHUNK_BIN) + data)
	(HERE / "house_tri.glb").write_bytes(glb)
	print("house_gltf: house_tri.gltf, house_tri.bin (%d bytes), house_tri.glb (%d bytes)" % (len(data), len(glb)))


if __name__ == "__main__":
	main()
