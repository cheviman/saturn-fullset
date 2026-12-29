#!/usr/bin/env python3
"""
Name:         vdp1_together.py
Description:  The VDP1 together disc's script (#1147): runs sdk/tests/vdp1_together's two discs on an emulator, reads
              each record from the VDP2 VRAM dump and the picture left on the screen, and checks:
              - vdp1_together (vdp1_sync_change_set(VDP1_SYNC_CHANGE_TOGETHER)): every frame's commit comes in the
                blank that changes the frame buffers, so its layers never show without its sprites, and no later than
                the first blank after the ask and the draw end, so no field is lost when the list is in time; a frame
                with no list commits at the next blank; no change counted late; vdp2_sync_busy() true after
                vdp2_sync(), and vdp2_sync_wait(), vdp1_sync_wait() and a loop on vdp2_sync_busy() return in the
                commit's blank; short lists at a field a frame; and the picture is the last frame's, with its split,
                though the program wrote other values in the shadow before the blank;
              - vdp1_together_commit, the control (VDP1_SYNC_CHANGE_COMMIT): the lists over a field are committed
                before their change, and the picture has the program's later colour. The check of the other disc must
                catch both.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/vdp1_together.py build/sdk/tests/vdp1_together [--disc together|commit] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The disc's program starts near frame 855 (an SDK disc's boot on the native with the console's drive, #832); its
# frames take about 90 fields.
FRAMES = 1400
VDP2_VRAM_SIZE = 0x80000
DISCS = {"together": ("vdp1_together", 2), "commit": ("vdp1_together_commit", 1)}
# The frames whose list is over a field, which the control commits before their change
LONG = "TG_LIST_LONG"
# RGB1555's components as framecheck reads them, 5 bits a channel
GREEN, BLUE, RED = (0, 31, 0), (0, 0, 31), (31, 0, 0)


def parse_header(path):
	"""The defines and the frames of vdp1_together_test.h."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	defines = {}
	for m in re.finditer(r"^#define\s+(TG_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M):
		defines[m.group(1)] = int(m.group(2), 0)
	frames = [(m.group(1), m.group(2), m.group(3))
		for m in re.finditer(r"FRAME\((\w+),\s*(TG_LIST_\w+),\s*(TG_\w+),\s*\w+\)", text)]
	defines["TG_W_DONE"] = defines["TG_W_FRAME"] + defines["TG_FRAME_WORDS"] * defines["TG_FRAME_COUNT"]
	defines["TG_RECORD_WORDS"] = defines["TG_W_DONE"] + 1
	return defines, frames


def read_record(dump_path, d):
	vram = pathlib.Path(dump_path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	off = d["TG_RECORD_OFFSET"]
	return [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["TG_RECORD_WORDS"])]


def dot(png, x, y):
	w, h, rgba = framecheck.read_rgba(png)
	# The frame may be doubled or bordered: the dot is found by the picture's proportion
	px, py = x * w // 320, y * h // 240
	off = 4 * (py * w + px)
	return tuple(c >> 3 for c in rgba[off:off + 3])


def check_disc(run, build, out, disc, change, d, frames):
	"""Runs one disc. Returns (fails, apart, later): what is wrong, the frames whose commit and change came in two
	blanks, and whether the picture has the program's later colour."""
	dump = out / ("dump_" + disc)
	png = out / (disc + ".png")
	code, _lines, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES, str(png),
		dump_dir=str(dump))
	if code != 0:
		return ["the emulator exited %d: %s" % (code, stderr.strip()[-300:])], [], False
	words = read_record(dump / "vdp2-vram.bin", d)
	if words is None:
		return ["no VDP2 VRAM dump"], [], False
	if words[d["TG_W_MAGIC"]] != d["TG_MAGIC"] or words[d["TG_W_DONE"]] != d["TG_DONE"]:
		return ["the record isn't whole: the disc didn't finish"], [], False
	if words[d["TG_W_CHANGE"]] != change:
		return ["the record's change is %d: the wrong disc ran" % words[d["TG_W_CHANGE"]]], [], False

	none = d["TG_NONE"]
	n_frames, commits, changes, ends, late = (words[d[k]] for k in
		("TG_W_FRAMES", "TG_W_COMMITS", "TG_W_CHANGES", "TG_W_ENDS", "TG_W_LATE"))
	together = change == 2
	lists = sum(1 for f in frames if f[1] != "TG_LIST_NONE")
	fails, apart = [], []
	if n_frames != d["TG_FRAME_COUNT"]:
		fails.append("%d of %d frames ran: a wait didn't end" % (n_frames, d["TG_FRAME_COUNT"]))
	for what, got, want in (("commits", commits, len(frames)), ("changes", changes, lists), ("draw ends", ends, lists)):
		if got != want:
			fails.append("%d %s for %d" % (got, what, want))
	if together and late != 0:
		fails.append("Janus counted %d late changes" % late)

	print("%s: %s" % (disc, "VDP1_SYNC_CHANGE_TOGETHER" if together else "VDP1_SYNC_CHANGE_COMMIT, the control"))
	print("frame name   ask  end  commit change  (fields; commit and change from the ask)")
	for p in range(n_frames):
		base = d["TG_W_FRAME"] + d["TG_FRAME_WORDS"] * p
		w = words[base:base + d["TG_FRAME_WORDS"]]
		name, list_kind, go = frames[p]
		ask, end, commit = w[d["TG_F_ASK"]], w[d["TG_F_END"]], w[d["TG_F_COMMIT"]]
		got, busy, back = w[d["TG_F_CHANGE"]], w[d["TG_F_BUSY"]], w[d["TG_F_RETURN"]]
		first = ask + 1
		notes = []
		if commit == none:
			notes.append("no commit")
		elif list_kind == "TG_LIST_NONE":
			if commit != first:
				notes.append("committed %d fields after the ask, not 1" % (commit - ask))
		elif none in (end, got):
			notes.append("no draw end or no change")
		else:
			if commit != got:
				apart.append(name)
				notes.append("the layers %d blanks before the sprites" % (got - commit))
			if commit > max(first, end):
				notes.append("a field lost: committed %d blanks after it could" % (commit - max(first, end)))
			# The frame is what it says, or the disc doesn't test it
			if list_kind == LONG and end <= first:
				notes.append("its long list ended before the ask's blank")
			if list_kind == "TG_LIST_SHORT" and go != "TG_LATE_ASK" and end > first:
				notes.append("its short list ended after the ask's blank")
		if busy != 1:
			notes.append("vdp2_sync_busy() false after vdp2_sync()")
		if back != none and commit != none and back != commit:
			notes.append("the wait returned in field %d, not in the commit's %d" % (back, commit))
		rel = lambda v: "--" if v == none else "%+d" % (v - ask)
		print("%4d %-5s %5d %4s %6s %6s  %s" % (p, name, ask, rel(end), rel(commit), rel(got),
			"; ".join(notes) or "ok"))
		fails += ["frame %d %s: %s" % (p, name, n) for n in notes]
		# A field a frame for the short lists with no wait between them
		if name.startswith("SH") and p > 0 and frames[p - 1][0].startswith("SH"):
			before = words[base - d["TG_FRAME_WORDS"] + d["TG_F_COMMIT"]]
			if commit - before != 1:
				fails.append("frame %d %s: %d fields after the frame before, not 1" % (p, name, commit - before))

	top, bottom = dot(png, d["TG_SHOT_X"], d["TG_SHOT_TOP"]), dot(png, d["TG_SHOT_X"], d["TG_SHOT_BOTTOM"])
	print("picture: %s above the split, %s below" % (top, bottom))
	later = top == RED
	if together and (top, bottom) != (GREEN, BLUE):
		fails.append("the picture is %s and %s, not the frame's %s and %s" % (top, bottom, GREEN, BLUE))
	return fails, apart, later


def main(argv=None):
	parser = argparse.ArgumentParser(description="The VDP1 together disc (#1147).")
	parser.add_argument("build", help="the folder with vdp1_together.cue (build/sdk/tests/vdp1_together)")
	parser.add_argument("--disc", choices=sorted(DISCS), help="run one disc only (default: both)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_together_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	d, frames = parse_header(here / "vdp1_together" / "vdp1_together_test.h")
	if len(frames) != d["TG_FRAME_COUNT"]:
		print("vdp1_together: FAIL: the header has %d frames, TG_FRAME_COUNT %d" % (len(frames), d["TG_FRAME_COUNT"]))
		return 1

	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_together_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures = []
	for key in ([args.disc] if args.disc else ["together", "commit"]):
		disc, change = DISCS[key]
		fails, apart, later = check_disc(run, build, out, disc, change, d, frames)
		if change == 2:
			failures += ["%s: %s" % (disc, line) for line in fails]
		else:
			# The control: its commit goes before the lists over a field, and the picture is the later one
			want = [f[0] for f in frames if f[1] == LONG]
			missed = [name for name in want if name not in apart]
			if not missed and later:
				print("%s: the control was caught: %s committed before their sprites, and the later colour on "
					"the screen" % (disc, ", ".join(apart)))
			else:
				failures.append("%s: the control was not caught: not apart %s, later colour %s; %s" % (disc,
					", ".join(missed) or "none", later, "; ".join(fails[:3])))
		print()

	for line in failures:
		print("vdp1_together: FAIL: " + line)
	if failures:
		return 1
	print("vdp1_together: passed (every commit in its change's blank and no field lost; the control caught)")
	return 0


if __name__ == "__main__":
	sys.exit(main())
