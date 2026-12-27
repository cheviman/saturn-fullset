#!/usr/bin/env python3
"""
Name:         satasset_mesh_cost.py
Description:  The test of satasset's estimate of what a model costs (#1050), which satasset_mesh.py runs: a box's counts, dots
              and bytes worked out by hand, the walker's against the files the conversion wrote, the worst frame, the budget
              that stops the build and the options refused.
Version:      0.1.0
Created:      27-12-2026
Author:       Sebastian Toyos

The times aren't checked against a clock here: sdk/tests/model_cost.py does, on the emulator. By itself:
    py tools/tests/satasset_mesh_cost.py <satasset>
"""

import json
import os
import re
import subprocess
import sys
import tempfile

import satasset_mesh_frames as frames
import satasset_mesh_view as view

CORNER = "distance 100\nheight 0\nturn 45\ntarget 0 0 0\n"
FRONT = "distance 110\nheight 0\nturn 0\ntarget 0 0 0\n"
# polygon_t, attribute_t, fix16_vec3_t, mesh_fixed_list_t and a command table
POLYGON, ATTRIBUTE, VECTOR, LIST, COMMAND = 12, 12, 12, 8, 32
FIELD_MS = 1000 / 59.94


def _costs(tmp, name="box"):
	return json.loads(frames._text(tmp, f"{name}.json"))


def _bigger(times):
	return re.sub(r"(-?)10\b", lambda m: f"{m[1]}{10 * times}", view.BOX)


def _box_checks(run, tmp, fails):
	frames._put(tmp, "box.obj", view.BOX)
	frames._put(tmp, "big.obj", _bigger(2))
	frames._put(tmp, "box.mtl", "".join(f"newmtl m{i}\nKd 0.5 0.5 0.{i}\n" for i in range(6)))
	frames._put(tmp, "corner.view", CORNER)
	frames._put(tmp, "front.view", FRONT)
	r = run("mesh", "box.obj", "box.c", "box.h", "box", "--view", "corner.view", "--costs", "box.json")
	if r.returncode:
		fails.append(f"a box's costs: exit {r.returncode}: {r.stderr.strip()}")
		return
	got = _costs(tmp)
	want = {"points": 8, "faces": 6, "bytes": {"model": 8 * VECTOR + 6 * (POLYGON + ATTRIBUTE + VECTOR), "vectors": 0, "vdp1_vram": 0,
		"commands": 2 * COMMAND, "colour_ram": 0}}
	if {k: got[k] for k in want} != want or [f["usual"]["commands"] for f in got["frames"]] != [2] or got["frames"][0]["list"]:
		fails.append(f"a box's costs: {got}, {want} and a frame of 2 commands expected")
	if got["frames"][0]["usual"]["split_ms"] is not None or "split with the slave not known" not in r.stdout:
		fails.append("a box's costs: how the slave shares has a figure, and nothing measured it")
	# A side of 20, 100 away, is 35.2 dots long: the VDP1 draws both its ends
	run("mesh", "box.obj", "box.c", "box.h", "box", "--view", "front.view", "--costs", "box.json")
	usual = _costs(tmp)["frames"][0]["usual"]
	if usual["commands"] != 1 or not 35 ** 2 <= usual["dots"] <= 37 ** 2:
		fails.append(f"a box's front: {usual}, 1 command and about 36 by 36 dots expected")
	# With no view: the memory, and nothing said of a frame
	r = run("mesh", "box.obj", "box.c", "box.h", "box", "--costs", "box.json")
	got = _costs(tmp)
	if r.returncode or got["frames"] or got["bytes"]["commands"] is not None or got["bytes"]["model"] != want["bytes"]["model"]:
		fails.append(f"a box's costs with no view: exit {r.returncode}, {got}")


def _budget_checks(run, tmp, fails):
	args = ("mesh", "box.obj", "two.c", "two.h", "two", "--frame", "big.obj", "--view", "corner.view", "--costs", "two.json")
	r = run(*args)
	if r.returncode:
		fails.append(f"two boxes' costs: exit {r.returncode}: {r.stderr.strip()}")
		return
	written = frames._text(tmp, "two.c"), frames._text(tmp, "two.h")
	costs = _costs(tmp, "two")
	small, big = (f["usual"] for f in costs["frames"])
	if costs["worst"]["vdp1"] != 1 or not small["vdp1_ms"] < big["vdp1_ms"] < FIELD_MS:
		fails.append(f"two boxes: the bigger one isn't the worst of {costs}")
	between = (max(small["vdp1_ms"], small["master_ms"], big["master_ms"]) + big["vdp1_ms"]) / 2
	# Each option, its value, and what the message says, or None when the model is in the budget
	for option, value, says in (("--max-ms", between, ("frame 1", f"VDP1 {big['vdp1_ms']:.3f} ms", f"{big['dots']} dots")),
			("--max-ms", big["vdp1_ms"] * 1.01, None), ("--max-faces", 1, ("draws 2 faces", "--max-faces 1")), ("--max-faces", 2, None)):
		for name in ("two.c", "two.h", "two.json"):
			if os.path.exists(os.path.join(tmp, name)):
				os.remove(os.path.join(tmp, name))
		r = run(*args, option, f"{value:g}")
		made = os.path.exists(os.path.join(tmp, "two.c"))
		if says is None:
			if r.returncode or (frames._text(tmp, "two.c"), frames._text(tmp, "two.h")) != written:
				fails.append(f"{option} {value:g}, over what the model takes: exit {r.returncode}, or other files: {r.stderr.strip()}")
		elif r.returncode != 1 or made or any(s not in r.stderr for s in ("box.obj", *says)):
			fails.append(f"{option} {value:g}: exit {r.returncode}, {r.stderr.strip()!r}; 1, {says} and no file expected")
		if _costs(tmp, "two") != costs:
			fails.append(f"{option} {value:g}: the costs aren't the ones without it")
	for count, code in ((5, 1), (6, 0)):
		r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", "--max-faces", str(count))
		if r.returncode != code or (code and "has 6 faces" not in r.stderr):
			fails.append(f"--max-faces {count} of a box with no view: exit {r.returncode}, {r.stderr.strip()!r}")
	for bad, says in ((("--max-ms", "1"), "--max-ms"), (("--max-faces", "0"), "--max-faces"), (("--max-faces", "2.5"), "--max-faces"),
			(("--max-faces", "9", "--max-faces", "9"), "--max-faces"), (("--view", "front.view", "--max-ms", "0"), "--max-ms"),
			(("--view", "front.view", "--max-ms", "nan"), "--max-ms"), (("--view", "front.view", "--max-ms", "1", "--max-ms", "1"), "--max-ms"),
			(("--costs",), "--costs"), (("--costs", "a.json", "--costs", "a.json"), "--costs")):
		r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", *bad)
		if r.returncode != 2 or f"'{says}'" not in r.stderr:
			fails.append(f"mesh {' '.join(bad)}: exit {r.returncode}, {r.stderr.strip()!r}, 2 and {says} expected")
	r = run("mesh", "box.obj", "bad.c", "bad.h", "bad", "--costs", "none/a.json")
	if r.returncode != 1 or "none/a.json" not in r.stderr:
		fails.append(f"costs in no folder: exit {r.returncode}, {r.stderr.strip()!r}")


def _walker_checks(run, tmp, fails):
	files = [os.path.join(frames.WALKER, f"walk_{i}.dae") for i in range(frames.WALK_FRAMES)]
	args = [a for f in files[1:] for a in ("--frame", f)] + ["--view", os.path.join(frames.WALKER, "walk.view"), "--fixed"]
	for r in (run("mesh", files[0], "walk.c", "walk.h", "walk", *args, "--costs", "walk.json"),
			run("--disc", "mesh", files[0], "walk.bin", "walkd.h", "walk", *args, "--costs", "walkd.json")):
		if r.returncode:
			fails.append(f"the walker's costs: exit {r.returncode}: {r.stderr.strip()}")
			return
	costs, c, h = _costs(tmp, "walk"), frames._text(tmp, "walk.c"), frames._text(tmp, "walk.h")
	if costs != _costs(tmp, "walkd"):
		fails.append("the walker's costs: a file for the disc has others than the C file's")
	number = {name: int(n) for name, n in re.findall(r"#define WALK_(\w+) (\d+)", h)}
	lists = [len(faces) for faces in view.lists_of(c, "walk")]
	got = costs["bytes"]
	want = {"model": os.path.getsize(os.path.join(tmp, "walk.bin")) + len(lists) * LIST, "vectors": number["VECTORS"] * VECTOR,
		"vdp1_vram": number["CHARACTERS_SIZE"], "commands": max(lists) * COMMAND, "colour_ram": 0}
	if got != want or (costs["points"], costs["faces"]) != (number["POINTS"], number["POLYGONS"]):
		fails.append(f"the walker's costs: {got} and {costs['points']} points, {costs['faces']} faces; its files have {want}")
	if [f["list"]["commands"] for f in costs["frames"]] != lists or costs["drawn"] != "list":
		fails.append(f"the walker's costs: its lists' commands aren't {lists}")
	for key, name in (("vdp1", "vdp1_ms"), ("master", "master_ms")):
		times = [f["list"][name] for f in costs["frames"]]
		if times[costs["worst"][key]] != max(times):
			fails.append(f"the walker's costs: {costs['worst'][key]} isn't the worst of {times}")


def check(run, tmp):
	"""satasset_mesh.py's hook: run(*args) runs satasset in tmp; returns the failures, empty when all pass."""
	fails = []
	_box_checks(run, tmp, fails)
	_budget_checks(run, tmp, fails)
	_walker_checks(run, tmp, fails)
	return fails


def main():
	satasset = os.path.abspath(sys.argv[1])
	with tempfile.TemporaryDirectory(prefix="satasset-cost-") as tmp:
		fails = check(lambda *args: subprocess.run([satasset, *args], cwd=tmp, capture_output=True, text=True), tmp)
	print("\n".join(f"FAIL {f}" for f in fails) or "satasset_mesh_cost: all checks pass")
	return bool(fails)


if __name__ == "__main__":
	sys.exit(main())
