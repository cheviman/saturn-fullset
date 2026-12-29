#!/usr/bin/env python3
"""
Name:         draw_list_memory.py
Description:  Checks the draw_list memory test (#1152). It runs the discs and reads VDP1 VRAM: the list from the
              program's memory, whole or in two parts, must leave the command tables, the kept run and the frame the
              heap's list leaves; with no room in the heap, with asserts and without, the calls must answer as
              draw_list.h says and every table must be as the program filled it; and the linker's maps of the discs
              with memory of their own must hold no malloc() nor free(), which the heap's map holds. A list given back
              512 times must leave the heap its room, and then every table as the program filled it, or, taken once more,
              the heap's frame (#1153). --control runs the same checks where they must fail: a list a table short
              against the heap's, the heap's disc, which had room, as the one with none, and the heap losing a list's
              bytes each of those 512 times.
Version:      0.2.0
Created:      29-12-2026
Modified:     29-12-2026 (0.2.0: draw_list_deinit, #1153)
Author:       Sebastian Toyos

    py -3.14t sdk/tests/draw_list_memory/draw_list_memory.py <build>/tests/draw_list_memory [--control] [--emulator ...]
"""

import argparse
import pathlib
import re
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck

# Janus discs reach main() near frame 855 with the US BIOS; 1380 leaves room for the frames.
FRAMES = 1380

# A command table's bytes (ST-013-R3 §6).
TABLE_SIZE = 0x20
# A kept run of one table and its return.
KEPT_SIZE = 2 * TABLE_SIZE

RESULT_NAMES = ("MAGIC", "INIT", "CAPACITY", "ADDED", "WINDOW", "KEPT", "REFUSED", "COUNT", "ROOM", "GUARD")

# A symbol the link kept, in a map: an address in high work RAM and the name alone. A discarded one has no such line.
ALLOCATOR = re.compile(r"^\s+0x0*06[0-9a-f]{6}\s+(_malloc|_free|___user_malloc|___user_free)\s*$", re.M)


def expected(scene, disc):
	"""The result words the disc must leave, in RESULT_NAMES' order."""
	adds = scene["ADDS"]
	full = scene["LIST_TABLES"] - 1  # the end isn't counted
	magic = scene["RESULT_MAGIC"]

	if disc == "noheap":
		# The window, the adds and the kept run, each refused and counted.
		return [magic, 0, 0, 0, 0, 0, adds + 2, 0, 1, 1]
	if disc == "short":
		return [magic, 1, scene["LIST_TABLES"] - 1, adds, 1, 0, 1, full - 1, 1, 1]

	capacity = 1 + scene["CMDT_COUNT"] if disc == "heap" else scene["LIST_TABLES"]

	return [magic, 1, capacity, adds, 1, 1, 0, full, 1, 1]


def run_disc(run, build, out_dir, name):
	"""Runs a disc; returns (VDP1 VRAM, the frame's pixels)."""
	png = out_dir / (name + ".png")
	dump = out_dir / ("dump_" + name)
	code, _, stderr = framecheck.run_emulator(run, str(build / (name + ".cue")), FRAMES, str(png), dump_dir=str(dump))
	if code != 0:
		raise RuntimeError("%s: the emulator gave %d: %s" % (name, code, stderr))
	return (dump / "vdp1-vram.bin").read_bytes(), framecheck.read_rgba(str(png))


def check_results(name, vram, scene, disc):
	fails = []
	got = [int.from_bytes(vram[scene["RESULT_VRAM"] + 2 * i:][:2], "big") for i in range(len(RESULT_NAMES))]
	for result, value, want in zip(RESULT_NAMES, got, expected(scene, disc)):
		if value != want:
			fails.append("%s: result %s: got %d, expected %d" % (name, result, value, want))
	return fails


def check_same(name, disc, heap, scene):
	"""The disc's tables, kept run and frame against the heap's."""
	fails = []
	for i in range(scene["LIST_TABLES"]):
		span = slice(i * TABLE_SIZE, (i + 1) * TABLE_SIZE)
		if disc[0][span] != heap[0][span]:
			fails.append("%s: table %d differs from the heap's" % (name, i))
	kept = slice(scene["KEPT_VRAM"], scene["KEPT_VRAM"] + KEPT_SIZE)
	if disc[0][kept] != heap[0][kept]:
		fails.append("%s: the kept run differs from the heap's" % name)
	if disc[1] != heap[1]:
		fails.append("%s: the frame differs from the heap's" % name)
	return fails


def check_untouched(name, vram, scene):
	"""Table 0 as the program wrote it and every other table as it filled it."""
	fails = []
	if vram[0:2] != b"\x80\x00":
		fails.append("%s: table 0 was written" % name)
	fill = scene["TABLE_FILL"].to_bytes(2, "big") * (TABLE_SIZE // 2)
	for i in range(1, scene["CMDT_COUNT"] + 1):
		if vram[i * TABLE_SIZE:(i + 1) * TABLE_SIZE] != fill:
			fails.append("%s: table %d was written" % (name, i))
	return fails


def main(argv=None):
	parser = argparse.ArgumentParser(description="The draw_list memory test (#1152).")
	parser.add_argument("build", help="the folder with the discs")
	parser.add_argument("--control", action="store_true", help="the checks where they must fail")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/draw_list_memory_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "draw_list_memory_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
		disc = lambda name: run_disc(run, build, out_dir, "draw_list_memory_" + name)
		heap = disc("heap")
		# A frame of nothing would be equal in every disc: the heap's list must be there.
		fails = check_results("heap", heap[0], scene, "heap")

		if args.control:
			short = disc("short")
			short_fails = check_same("short", short, heap, scene)
			noheap_fails = check_results("heap as noheap", heap[0], scene, "noheap") + \
				check_untouched("heap as noheap", heap[0], scene)
			leak_fails = check_results("leak", disc("leak")[0], scene, "noheap")
			for line in fails + short_fails + noheap_fails + leak_fails:
				print("FAIL " + line)
			if fails:
				print("draw_list_memory: CONTROL: the heap's own results are wrong")
				return 1
			# The missing table is the end's place: the call to the kept run isn't there.
			missing = "short: table %d differs from the heap's" % (scene["LIST_TABLES"] - 2)
			no_room = "leak: result ROOM: got 0, expected 1"
			if missing not in short_fails or not noheap_fails or no_room not in leak_fails:
				print("draw_list_memory: CONTROL: passed where it must fail")
				return 1
			print("draw_list_memory: failed as expected")
			return 0

		for name, like in (("own", "own"), ("split", "split"), ("again", "heap")):
			got = disc(name)
			fails += check_results(name, got[0], scene, like)
			fails += check_same(name, got, heap, scene)

		fails += check_results("short", disc("short")[0], scene, "short")

		for name in ("noheap", "noheap_ndebug", "deinit"):
			vram = disc(name)[0]
			fails += check_results(name, vram, scene, "noheap")
			fails += check_untouched(name, vram, scene)

		for name, links in (("heap", True), ("own", False), ("split", False)):
			path = build / ("draw_list_memory_%s.map" % name)
			found = sorted(set(ALLOCATOR.findall(path.read_text(encoding="utf-8", errors="replace"))))
			if links and "_malloc" not in found:
				fails.append("%s: its map holds no malloc(), so the check of the others tells nothing" % name)
			if not links and found:
				fails.append("%s: its map holds %s" % (name, ", ".join(found)))
	except (ValueError, OSError, RuntimeError) as e:
		print("draw_list_memory: FAIL: %s" % e)
		return 2

	for line in fails:
		print("FAIL " + line)
	print("draw_list_memory: %s" % ("%d FAIL lines" % len(fails) if fails else "passed"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
