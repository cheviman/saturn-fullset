#!/usr/bin/env python3
"""
Name:         vdp1_late.py
Description:  The VDP1 late disc's script (#1211): runs sdk/tests/vdp1_late's discs on the native emulator, reads each
              record from the VDP2 VRAM dump and the hashes of every frame's picture, and checks:
              - vdp1_late (vdp1_sync_late_set()), in every phase with the option: a list that ends before the
                V-blank-in changes as ever, one field and no change taken; one that ends in the V blank, up to the
                stated line, changes in that blank (one field, not two), with the commit of VDP1_SYNC_CHANGE_COMMIT and
                VDP1_SYNC_CHANGE_TOGETHER in the change's blank; one past it waits a field, as without the option; and
                the phase with the option off loses a field for every list that ends after the V-blank-in;
              - its pictures: every one is one the reference disc (vdp1_late_off, the option never set) shows too, so
                none has dots of an older list or a half erased buffer;
              - the two controls: vdp1_late_off fails the fields' check, and vdp1_late_bare, whose lists don't clear
                themselves though the option is told they do, fails the pictures'.
              It prints the fields the runs of heavy lists back to back took, without and with the option.
Version:      0.1.1
Created:      29-12-2026
Modified:     30-12-2026 (0.1.1: a folder of results for each console)
Author:       Sebastian Toyos

    py sdk/tests/vdp1_late.py build/sdk/tests/vdp1_late [--lines 224|240] [emulator options]

--lines 240 runs vdp1_late_240 alone, with no reference pictures. With --bios eur the discs run on PAL.
"""

import argparse
import concurrent.futures
import pathlib
import re
import sys

import framecheck

# The disc's program starts near frame 855 (an SDK disc's boot on the native with the console's drive, #832); the sweep
# and the runs take some 1,400 fields.
FRAMES = 3400
VDP2_VRAM_SIZE = 0x80000
# A run of one picture this long is the marker's or the page's: the sweep changes pictures every few frames
LONG_RUN = 60
# The lines the screen's blank has left after the latest one a change is asked at (vdp_sync.c, VDP1_LATE_LINES_LEFT)
LINES_LEFT = 2
# What the measured end of a draw may be off by, in lines: the handler that reads it runs after Janus's
NEAR = 1.6
# A V-blank-in's handler may still write VBE for a list that ended this far into the blank (VDP1_VBE_DOTS)
VBE_LINES = 1.0
NONE = 0xFFFFFFFF
PHASES = ("off", "on", "commit", "together")


def parse_header(path):
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {m.group(1): int(m.group(2).strip("()"), 0)
		for m in re.finditer(r"^#define\s+(LT_\w+)\s+(\(?-?(?:0x[0-9A-Fa-f]+|\d+)\)?)(?:\s|$)", text, re.M)}
	d["LT_W_TRIAL"] = d["LT_W_RUNS"] + d["LT_RUNS"] * d["LT_RUN_WORDS"]
	d["LT_W_END"] = d["LT_W_TRIAL"] + d["LT_PHASE_COUNT"] * d["LT_TRIALS_MAX"] * d["LT_T_WORDS"]
	d["LT_RECORD_WORDS"] = d["LT_W_END"] + 1
	return d


def run_disc(run, build, out, name, d):
	"""Runs one disc. Returns (record words, hashes of the frames before the marker)."""
	folder = out / name
	folder.mkdir(parents=True, exist_ok=True)
	hashes = folder / "hashes.txt"
	code, lines, stderr = framecheck.run_emulator(run, str(build / (name + ".cue")), FRAMES, str(folder / "frame.png"),
		dump_dir=str(folder / "dump"), extra_args=["--frame-hashes", hashes])
	if code:
		raise ValueError("%s: the emulator exited %d: %s %s" % (name, code, lines[-3:], stderr.strip()[-300:]))
	vram = (folder / "dump" / "vdp2-vram.bin").read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		raise ValueError("%s: no VDP2 VRAM dump" % name)
	off = d["LT_RECORD_OFFSET"]
	words = [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["LT_RECORD_WORDS"])]
	if words[d["LT_W_MAGIC"]] != d["LT_MAGIC"] or words[d["LT_W_END"]] != d["LT_DONE"]:
		raise ValueError("%s: the record isn't whole: the disc didn't finish in %d frames" % (name, FRAMES))

	table = [line.split()[1] for line in hashes.read_text().splitlines()]
	runs, at = [], 0
	for i in range(1, len(table) + 1):
		if i == len(table) or table[i] != table[at]:
			if i - at >= LONG_RUN:
				runs.append(at)
			at = i
	if len(runs) < 2:
		raise ValueError("%s: no marker in the frames' pictures" % name)
	return words, table[:runs[-2]]


def signed(v):
	return v - 0x100000000 if v >= 0x80000000 else v


def check_fields(words, d, report):
	"""What is wrong with the fields of a disc's phases, as vdp1_late's must be."""
	lines, field_lines = words[d["LT_W_LINES"]], words[d["LT_W_FIELD_LINES"]]
	per_line = words[d["LT_W_FIELD_TICKS"]] / field_lines
	limit = field_lines - lines - LINES_LEFT
	trials = words[d["LT_W_TRIALS"]]
	fails, seen = [], {"before": 0, "window": 0, "past": 0}
	rows = []

	for i in range(trials):
		row = []
		for p, phase in enumerate(PHASES):
			base = d["LT_W_TRIAL"] + (p * d["LT_TRIALS_MAX"] + i) * d["LT_T_WORDS"]
			w = words[base:base + d["LT_T_WORDS"]]
			end = signed(w[d["LT_T_END"]]) / per_line
			fields, taken, commit = w[d["LT_T_FIELDS"]], w[d["LT_T_BLANK"]], w[d["LT_T_COMMIT"]]
			row.append("%+6.1f %d%s" % (end, fields, "*" if taken else " "))
			what = "%s, end %+.1f" % (phase, end)
			if end < -NEAR:
				kind, want = "before", (1, 0)
			elif NEAR < end < limit - NEAR:
				kind, want = "window", (2, 0) if phase == "off" else (1, None if end < VBE_LINES + NEAR else 1)
			elif end > limit + NEAR:
				kind, want = "past", (2, 0)
			else:
				continue
			seen[kind] += 1
			if fields != want[0]:
				fails.append("%s: %d fields, not %d" % (what, fields, want[0]))
			if want[1] is not None and taken != want[1]:
				fails.append("%s: %d changes taken in the blank, not %d" % (what, taken, want[1]))
			# The commit of a list the option saves goes with its change
			if phase in ("commit", "together") and kind == "window" and commit != fields:
				fails.append("%s: the commit in field %s, the change in %d" % (what,
					"none" if commit == NONE else commit, fields))
		rows.append(row)

	for kind, count in seen.items():
		if not count:
			fails.append("no list ended %s: the sweep doesn't test it" % kind)
	if report:
		print("lines from the V-blank-in, fields (* taken in the blank); the latest line stated: %d" % limit)
		print("".join("%-11s" % p for p in PHASES))
		for row in rows:
			print("".join("%-11s" % c for c in row))
	return fails


def print_runs(words, d):
	per_line = words[d["LT_W_FIELD_TICKS"]] / words[d["LT_W_FIELD_LINES"]]
	for i in range(d["LT_RUNS"]):
		base = d["LT_W_RUNS"] + i * d["LT_RUN_WORDS"]
		off, on, taken, draw = words[base:base + 4]
		print("run %d: %d lists of %.0f lines' drawing: %d fields off, %d on (%+d), %d changes taken in the blank" % (
			i, d["LT_RUN_LISTS"], draw / per_line, off, on, on - off, taken))


def main(argv=None):
	parser = argparse.ArgumentParser(description="The VDP1 late disc (#1211).")
	parser.add_argument("build", help="the folder with vdp1_late.cue (build/sdk/tests/vdp1_late)")
	parser.add_argument("--lines", type=int, choices=(224, 240), default=224)
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_late_out, with _<bios> after it with --bios)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "vdp1_late" / "vdp1_late_test.h")
	build = pathlib.Path(args.build)
	# A folder for each console: the US and the PAL run are two checks that may run at once
	out = pathlib.Path(args.out) if args.out else build / ("vdp1_late_out" + ("_" + pathlib.Path(args.bios).stem if args.bios else ""))
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	names = ["vdp1_late", "vdp1_late_off", "vdp1_late_bare"] if args.lines == 224 else ["vdp1_late_240"]
	try:
		with concurrent.futures.ThreadPoolExecutor(2) as pool:
			results = dict(zip(names, pool.map(lambda n: run_disc(run, build, out, n, d), names)))
	except ValueError as e:
		print("vdp1_late: FAIL: %s" % e)
		return 1

	words, pictures = results[names[0]]
	failures = check_fields(words, d, True)
	print_runs(words, d)

	if args.lines == 224:
		reference = set(results["vdp1_late_off"][1])
		new = sorted(set(pictures) - reference)
		print("pictures: %d different ones, %d the reference doesn't show" % (len(set(pictures)), len(new)))
		if new:
			first = next(i for i, h in enumerate(pictures) if h in new)
			failures.append("%d pictures the reference doesn't show, the first at frame %d" % (len(new), first))

		control = check_fields(results["vdp1_late_off"][0], d, False)
		print("control, the option never set: %d checks of the fields fail" % len(control))
		if not control:
			failures.append("the control with no option passed the fields' check")
		bare = set(results["vdp1_late_bare"][1]) - reference
		print("control, lists that don't clear themselves: %d pictures the reference doesn't show" % len(bare))
		if not bare:
			failures.append("the control with no cover showed no new picture")

	for line in failures:
		print("vdp1_late: FAIL: " + line)
	if failures:
		return 1
	print("vdp1_late: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
