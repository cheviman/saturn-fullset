#!/usr/bin/env python3
"""
Name:         vdp1_commit.py
Description:  The VDP1 commit disc's script (#906): runs sdk/tests/vdp1_commit's two discs on an emulator, reads each
              record from the VDP2 VRAM dump and prints, for each pass, the fields of its sync, its VDP2 commit, the
              first V-blank-in after its draw ended and its frame buffer change (seen by the mark, vdp1_change's
              method, #604). It checks:
              - vdp1_commit (vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)): every change comes in its commit's blank,
                or in the first after the draw ends when that is later, one change a pass, and Janus's late count is
                the passes whose list still drew at the commit. A commit asked for in the render callback comes after
                the pads' read, which can be too late for the blank's erase (#977): its change comes in the blank after
                then, and is one more late;
              - vdp1_commit_drawn, the control (Janus's default, VDP1_SYNC_CHANGE_DRAWN): every change comes in the
                first blank after the draw ends, the known answer, and so the D1 and D2 passes' change comes before
                their commit, which the check of the other disc must catch;
              - on both, that each pass is what it says: a short list ends in its sync's field, a late one after its
                commit's V-blank-in, a commit asked for k fields after the sync comes k + 1 after it, and one asked
                for in the render callback comes in the blank that called it.
Version:      0.2.0
Created:      21-12-2026
Modified:     22-12-2026 (#977: the late changes judged a pass, and the callback's commit a blank later when it's late)
Author:       Sebastian Toyos

    py sdk/tests/vdp1_commit.py build/sdk/tests/vdp1_commit [--disc commit|drawn] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The disc's program starts near frame 855 (an SDK disc's boot on the native with the console's drive, #832); its 15
# passes take about 75 fields: 1,200 frames cover them with room.
FRAMES = 1200
VDP2_VRAM_SIZE = 0x80000
DISCS = {"commit": ("vdp1_commit", 1), "drawn": ("vdp1_commit_drawn", 0)}


def parse_header(path):
	"""The defines and the pass types of vdp1_commit_test.h."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	defines = {}
	for m in re.finditer(r"^#define\s+(CM_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M):
		defines[m.group(1)] = int(m.group(2), 0)
	types = [(m.group(1), int(m.group(2)), m.group(3), m.group(4))
		for m in re.finditer(r"TYPE\((\w+),\s*(\d+),\s*(CM_LIST_\w+),\s*(CM_ASK_\w+)\)", text)]
	defines["CM_W_DONE"] = defines["CM_W_PASS"] + defines["CM_PASS_WORDS"] * defines["CM_PASS_COUNT"]
	defines["CM_RECORD_WORDS"] = defines["CM_W_DONE"] + 1
	return defines, types


def read_record(dump_path, d):
	vram = pathlib.Path(dump_path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	off = d["CM_RECORD_OFFSET"]
	return [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["CM_RECORD_WORDS"])]


def field(value, sync, d):
	return "--" if value == d["CM_NONE"] else "%+d" % (value - sync)


def check_disc(run, build, out, disc, change, d, types):
	"""Runs one disc. Returns (fails, early): what is wrong with its record, and the passes whose change came before
	their commit."""
	dump = out / ("dump_" + disc)
	code, _lines, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES,
		str(out / (disc + ".png")), dump_dir=str(dump))
	if code != 0:
		return ["the emulator exited %d: %s" % (code, stderr.strip()[-300:])], []
	words = read_record(dump / "vdp2-vram.bin", d)
	if words is None:
		return ["no VDP2 VRAM dump"], []
	if words[d["CM_W_MAGIC"]] != d["CM_MAGIC"]:
		return ["the record's magic is %08X: the disc didn't write it" % words[d["CM_W_MAGIC"]]], []
	if words[d["CM_W_DONE"]] != d["CM_DONE"]:
		return ["the record has no done mark: the disc didn't finish"], []
	if words[d["CM_W_CHANGE"]] != change:
		return ["the record's change is %d: the wrong disc ran" % words[d["CM_W_CHANGE"]]], []

	none = d["CM_NONE"]
	passes, callbacks = words[d["CM_W_PASSES"]], words[d["CM_W_CALLBACKS"]]
	late, changes = words[d["CM_W_LATE"]], words[d["CM_W_CHANGES"]]
	fails, early = [], []
	if passes != d["CM_PASS_COUNT"]:
		fails.append("%d of %d passes ended: the sync of pass %d stayed running" % (passes, d["CM_PASS_COUNT"], passes))
	if callbacks != passes:
		fails.append("%d render callbacks for %d lists" % (callbacks, passes))
	if changes != passes:
		fails.append("the mark saw %d changes for %d passes" % (changes, passes))

	print("%s: %s" % (disc, "VDP1_SYNC_CHANGE_COMMIT" if change else "VDP1_SYNC_CHANGE_DRAWN, the control"))
	print("pass type  commit  end  change late  (fields from the sync)")
	late_passes = want_late = 0
	for p in range(passes):
		base = d["CM_W_PASS"] + d["CM_PASS_WORDS"] * p
		w = words[base:base + d["CM_PASS_WORDS"]]
		kind = w[d["CM_P_TYPE"]]
		name, delay, list_kind, ask = types[kind]
		sync, commit, end = w[d["CM_P_SYNC"]], w[d["CM_P_COMMIT"]], w[d["CM_P_END"]]
		got, count, waited = w[d["CM_P_CHANGE"]], w[d["CM_P_CHANGES"]], w[d["CM_P_LATE"]]
		notes = []
		if kind != p % len(types):
			notes.append("type %d, not %d" % (kind, p % len(types)))
		if none in (sync, commit, end):
			notes.append("no %s" % ", no ".join(n for n, v in (("sync", sync), ("commit", commit), ("draw end", end))
				if v == none))
		else:
			# The pass is what it says, or the disc doesn't test it
			if list_kind == "CM_LIST_SHORT" and end != sync + 1:
				notes.append("its short list ended %d fields after the sync, not in its field" % (end - 1 - sync))
			if list_kind == "CM_LIST_LATE" and end <= commit:
				notes.append("its late list ended before the commit's V-blank-in")
			if ask == "CM_ASK_PROGRAM" and commit != sync + delay + 1:
				notes.append("its commit came %d fields after the sync, not %d" % (commit - sync, delay + 1))
			if ask == "CM_ASK_CALLBACK" and commit != end:
				notes.append("its commit came in another blank than the render callback's")
			if end > commit:
				late_passes += 1
			want = max(commit, end) if change else end
			want_waited = 1 if change and end > commit else 0
			if change and ask == "CM_ASK_CALLBACK" and waited:
				# Too late for its own blank's erase: the next blank, once (#977)
				want, want_waited = want + 1, 1
			want_late += want_waited
			if waited != want_waited:
				notes.append("%d late changes, not %d" % (waited, want_waited))
			if got == none:
				notes.append("no change")
			elif got != want:
				notes.append("changed in blank %s, not %s" % (field(got, sync, d), field(want, sync, d)))
			if got != none and got < commit:
				early.append("%d %s" % (p, name))
		if count != 1:
			notes.append("%d changes" % count)
		shown = "; ".join(notes) if notes else "ok"
		if none not in (commit, got) and got < commit:
			# The page judges every disc by the commit, so the control's early rows read NO there
			shown += " (before its commit: NO on the page)"
		print("%4d %-5s %6s %4s %7s %4d  %s" % (p, name, field(commit, sync, d), field(end, sync, d),
			field(got, sync, d), waited, shown))
		fails += ["pass %d %s: %s" % (p, name, n) for n in notes]
	print("late changes: %d (Janus's count), %d passes whose list still drew at the commit" % (late, late_passes))
	if late != want_late:
		fails.append("Janus counted %d late changes, not %d" % (late, want_late))
	if late_passes != d["CM_ROUNDS"]:
		fails.append("%d passes drew past their commit, not the %d LATE passes" % (late_passes, d["CM_ROUNDS"]))
	return fails, early


def main(argv=None):
	parser = argparse.ArgumentParser(description="The VDP1 commit disc (#906).")
	parser.add_argument("build", help="the folder with vdp1_commit.cue (build/sdk/tests/vdp1_commit)")
	parser.add_argument("--disc", choices=sorted(DISCS), help="run one disc only (default: both)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_commit_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	d, types = parse_header(here / "vdp1_commit" / "vdp1_commit_test.h")
	if len(types) != d["CM_TYPE_COUNT"] or d["CM_PASS_COUNT"] != d["CM_TYPE_COUNT"] * d["CM_ROUNDS"]:
		print("vdp1_commit: FAIL: the header has %d types, CM_TYPE_COUNT %d, CM_ROUNDS %d and CM_PASS_COUNT %d" % (
			len(types), d["CM_TYPE_COUNT"], d["CM_ROUNDS"], d["CM_PASS_COUNT"]))
		return 1

	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_commit_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures = []
	for key in ([args.disc] if args.disc else ["commit", "drawn"]):
		disc, change = DISCS[key]
		fails, early = check_disc(run, build, out, disc, change, d, types)
		for line in fails:
			failures.append("%s: %s" % (disc, line))
		if change and early:
			failures.append("%s: passes %s changed before their commit" % (disc, ", ".join(early)))
		if not change:
			# The control: Janus's default shows D1's and D2's lists before their commit, the frame ahead of #906
			want = ["%d %s" % (p, types[p % len(types)][0]) for p in range(d["CM_PASS_COUNT"])
				if types[p % len(types)][0] in ("D1", "D2")]
			if early == want:
				print("%s: the control was caught: passes %s changed before their commit" % (disc, ", ".join(early)))
			else:
				failures.append("%s: the control was not caught: changed before their commit %s, not %s" % (disc,
					", ".join(early) or "none", ", ".join(want)))
		print()

	for line in failures:
		print("vdp1_commit: FAIL: " + line)
	if failures:
		return 1
	print("vdp1_commit: passed (every change with its commit or the first after its draw ends that can erase; the "
		"control caught)")
	return 0


if __name__ == "__main__":
	sys.exit(main())
