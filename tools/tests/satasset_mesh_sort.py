"""
    Name:         satasset_mesh_sort.py
    Description:  The test of satasset's mesh sort types (#894), which satasset_mesh.py runs: --sort gives every
                  face of a mesh one of libmic3d's sort types, --sort-material the faces of one material another,
                  and with neither every face stays SORT_TYPE_CENTER. Each case is compared byte for byte with
                  satasset_mesh.py's reference given the faces' sort types this module works out from model.c's
                  header; the control runs satasset on the same model without the options, whose output must be
                  the reference's default and must differ from the sorted one, so a satasset that doesn't write
                  the flag fails here. Then the options satasset refuses.
    Version:      0.1.0
    Created:      18-12-2026
    Modified:     18-12-2026
    Author:       Sebastian Toyos

    The reference is this module's rule, from model.c's header and mic3d/types.h's sort_type_t, never satasset's
    output or its source.
"""

import json
import os

import satasset_gltf
import satasset_mesh

# mic3d/types.h's sort_type_t, by the names satasset writes and takes (model.c's header).
SORT_TYPES = ("SORT_TYPE_BFR", "SORT_TYPE_MIN", "SORT_TYPE_MAX", "SORT_TYPE_CENTER")


def face_sorts(model, sort=None, sort_material=None):
	"""Each face's sort type's name, by model.c's header: the face's material's --sort-material, else --sort,
	else SORT_TYPE_CENTER. sort_material: {material name: sort type name}."""
	sort_material = sort_material or {}
	whole = sort or satasset_mesh.SORT_DEFAULT
	return [sort_material.get(name, whole) if name is not None else whole for name in model["face_materials"]]


def _options(sort, sort_material):
	"""satasset's arguments for --sort and --sort-material, the materials in the dict's order."""
	args = []
	if sort is not None:
		args += ["--sort", sort]
	for name, kind in (sort_material or {}).items():
		args += ["--sort-material", name, kind]
	return args


def _convert(run, tmp, name, obj, extra, sort, sort_material, fails):
	"""One sorting case: satasset's three files against the reference with the faces' sort types; then the
	control, the same model converted without the options, against the default reference, and the sorted
	reference against the default one, which must differ when any face is not SORT_TYPE_CENTER."""
	satasset_mesh._put(os.path.join(tmp, name + ".obj"), obj)
	for path, text in extra.items():
		satasset_mesh._put(os.path.join(tmp, path), text)
	model = satasset_mesh.read_model(os.path.join(tmp, name + ".obj"))
	model["deps"] = [satasset_mesh._relative(tmp, dep) for dep in model["deps"]]
	sorts = face_sorts(model, sort, sort_material)

	r = run("mesh", name + ".obj", name + ".c", name + ".h", name, "--depfile", name + ".d", *_options(sort, sort_material))
	if r.returncode:
		fails.append(f"{name} (mesh sort): exit {r.returncode}: {r.stderr.strip()}")
		return
	want = satasset_mesh.expected_files(model, name + ".obj", name + ".c", name + ".h", name, sorts)
	for ext, text in zip((".c", ".h", ".d"), want):
		got = satasset_mesh._get(os.path.join(tmp, name + ext))
		if got != text:
			fails.append(f"{name}{ext} (mesh sort) differs:\n--- got\n{got}--- want\n{text}")

	# The control: no options, so the faces keep the default, and the sorted reference is not that.
	control = name + "_control"
	r = run("mesh", name + ".obj", control + ".c", control + ".h", name, "--depfile", control + ".d")
	if r.returncode:
		fails.append(f"{control} (mesh sort): exit {r.returncode}: {r.stderr.strip()}")
		return
	default_c = satasset_mesh.expected_files(model, name + ".obj", control + ".c", control + ".h", name)[0]
	got = satasset_mesh._get(os.path.join(tmp, control + ".c"))
	if got != default_c:
		fails.append(f"{control}.c (mesh sort): the control without options is not every face SORT_TYPE_CENTER")
	moved = any(kind != satasset_mesh.SORT_DEFAULT for kind in sorts)
	default_named = satasset_mesh.expected_files(model, name + ".obj", name + ".c", name + ".h", name)[0]
	if moved == (default_named == want[0]):
		fails.append(f"{name} (mesh sort): the sorted reference {'is' if moved else 'is not'} the default's, though "
			f"{'some' if moved else 'no'} face is sorted otherwise")


def _exit(run, tmp, name, what, args, code, fails):
	"""One set of options on name.obj: satasset must exit with code (2 a usage error, 1 an input error, 0 the
	controls)."""
	r = run("mesh", name + ".obj", name + ".c", name + ".h", name, *args)
	if r.returncode != code:
		fails.append(f"mesh sort {what}: exit {r.returncode}, expected {code}")


def _gltf_case(run, tmp, fails):
	"""A glTF material's name picks its faces' sort type as usemtl's does: satasset_gltf.py's plain model with one
	named material, against the reference of its OBJ twin with the same options."""
	d = satasset_gltf._plain_gltf_dict()
	d["materials"] = [{"name": "stone", "pbrMetallicRoughness": {"baseColorFactor": [1.0, 1.0, 1.0, 1.0]}}]
	d["meshes"][0]["primitives"][0]["material"] = 0
	satasset_mesh._put(os.path.join(tmp, "sortg.gltf"), json.dumps(d))
	# The twin: the plain OBJ, its faces of a white material "stone" (Kd 1 1 1 is baseColorFactor 1 1 1's colour).
	obj = "mtllib sortg.mtl\nusemtl stone\n" + satasset_gltf._plain_obj_text()
	satasset_mesh._put(os.path.join(tmp, "sortg.obj"), obj)
	satasset_mesh._put(os.path.join(tmp, "sortg.mtl"), "newmtl stone\nKd 1 1 1\n")
	sort, sort_material = "SORT_TYPE_MAX", {"stone": "SORT_TYPE_MIN"}

	r = run("mesh", "sortg.gltf", "sortg.c", "sortg.h", "sortg", *_options(sort, sort_material))
	if r.returncode:
		fails.append(f"sortg.gltf (mesh sort): exit {r.returncode}: {r.stderr.strip()}")
		return
	model = satasset_mesh.read_model(os.path.join(tmp, "sortg.obj"))
	want = satasset_mesh.expected_files(model, "sortg.gltf", "sortg.c", "sortg.h", "sortg",
		face_sorts(model, sort, sort_material))[0]
	got = satasset_mesh._get(os.path.join(tmp, "sortg.c"))
	if got != want:
		fails.append(f"sortg.c (mesh sort, glTF) differs:\n--- got\n{got}--- want\n{want}")
	r = run("mesh", "sortg.gltf", "sortg_r.c", "sortg_r.h", "sortg", "--sort-material", "rock", "SORT_TYPE_MIN")
	if r.returncode != 1:
		fails.append(f"mesh sort a glTF --sort-material of a material it doesn't have: exit {r.returncode}, expected 1")


def check(run, tmp):
	"""satasset_mesh.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	fails = []
	if face_sorts({"face_materials": [None, "a", "b"]}, "SORT_TYPE_MAX", {"a": "SORT_TYPE_MIN"}) != \
			["SORT_TYPE_MAX", "SORT_TYPE_MIN", "SORT_TYPE_MAX"]:
		fails.append("this test's own sort rule is wrong")

	# Every sort type for the whole mesh: a quad and a triangle, no materials.
	obj_plain = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 2 2 0\nf 1 2 3 4\nf 1 2 5\n"
	for kind in SORT_TYPES:
		_convert(run, tmp, "sort_" + kind[len("SORT_TYPE_"):].lower(), obj_plain, {}, kind, None, fails)

	# By material: a face before any usemtl and one of a material no option names take --sort's; the others
	# their material's, each sort type once.
	mtl = "newmtl a\nKd 1 0 0\nnewmtl b\nKd 0 1 0\nnewmtl c\nKd 0 0 1\nnewmtl d\nKd 1 1 1\n"
	obj_mats = (
		"mtllib sortm.mtl\n"
		"v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 2 2 0\n"
		"f 1 2 3 4\n"
		"usemtl a\nf 1 2 3\n"
		"usemtl b\nf 2 3 4\n"
		"usemtl c\nf 1 2 5 4\n"
		"usemtl d\nf 3 4 5\n"
		"usemtl a\nf 1 3 5\n"
	)
	_convert(run, tmp, "sortm", obj_mats, {"sortm.mtl": mtl}, "SORT_TYPE_MAX",
		{"a": "SORT_TYPE_BFR", "b": "SORT_TYPE_MIN", "c": "SORT_TYPE_CENTER"}, fails)
	# --sort-material alone: the other faces keep the default.
	_convert(run, tmp, "sortn", obj_mats.replace("sortm.mtl", "sortn.mtl"), {"sortn.mtl": mtl}, None,
		{"b": "SORT_TYPE_MIN"}, fails)

	_gltf_case(run, tmp, fails)

	# Refused: usage errors exit 2, a material the model hasn't exits 1. The model converts without them (the
	# control of each: the refusal comes from the option, not the model).
	satasset_mesh._put(os.path.join(tmp, "sortr.obj"), "mtllib sortr.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl a\nf 1 2 3\n")
	satasset_mesh._put(os.path.join(tmp, "sortr.mtl"), "newmtl a\nKd 1 1 1\nnewmtl b\nKd 0 0 0\n")
	_exit(run, tmp, "sortr", "with no options (the control)", [], 0, fails)
	_exit(run, tmp, "sortr", "a defined material no face uses (the control)", ["--sort-material", "b", "SORT_TYPE_MIN"], 0, fails)
	_exit(run, tmp, "sortr", "--sort of a name libmic3d hasn't", ["--sort", "SORT_TYPE_NEAR"], 2, fails)
	_exit(run, tmp, "sortr", "--sort in lower case", ["--sort", "sort_type_min"], 2, fails)
	_exit(run, tmp, "sortr", "--sort without its type", ["--sort"], 2, fails)
	_exit(run, tmp, "sortr", "--sort twice", ["--sort", "SORT_TYPE_MIN", "--sort", "SORT_TYPE_MIN"], 2, fails)
	_exit(run, tmp, "sortr", "--sort-material without its type", ["--sort-material", "a"], 2, fails)
	_exit(run, tmp, "sortr", "--sort-material of a name libmic3d hasn't", ["--sort-material", "a", "MIN"], 2, fails)
	_exit(run, tmp, "sortr", "--sort-material of one material twice",
		["--sort-material", "a", "SORT_TYPE_MIN", "--sort-material", "a", "SORT_TYPE_MAX"], 2, fails)
	_exit(run, tmp, "sortr", "--sort-material of no material", ["--sort-material", "", "SORT_TYPE_MIN"], 2, fails)
	_exit(run, tmp, "sortr", "--sort-material of a material the model hasn't",
		["--sort-material", "e", "SORT_TYPE_MIN"], 1, fails)
	return fails
