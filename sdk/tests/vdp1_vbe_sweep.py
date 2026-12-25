#!/usr/bin/env python3
"""
Name:         vdp1_vbe_sweep.py
Description:  The script of the disc that finds where in the V blank the VDP1 looks at TVMR's VBE (#977): runs
              sdk/tests/vdp1_vbe_sweep on an emulator, reads its record from the VDP2 VRAM dump, prints for each sweep
              the places where the write still counted, and checks the disc:
              - every trial's buffer came back with its words, as painted or erased, and its write fell where it was
                asked for;
              - the controls: no trial of NEVER erased, and every one of EARLY did;
              - VBE set in the display, before the V blank, always erases;
              - Janus's bound (vdp_sync.c's VDP1_VBE_DOTS) isn't past the place found: a write on that bound's answer
                would come too late.
              --look 0.75 also asks for that place, in lines from the V blank's start: saturn-chevoz takes VBE there
              since its #329, and at the change before it, where no write in the blank is late.
Version:      0.1.1
Created:      22-12-2026
Modified:     25-12-2026 (0.1.1: JANUS_WRITE_DOTS as #1035 measured it)
Author:       Sebastian Toyos

    py sdk/tests/vdp1_vbe_sweep.py build/sdk/tests/vdp1_vbe_sweep [--look 0.75] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The disc's program starts near frame 855 (an SDK disc's boot on the native with the console's drive, #832); its 1,554
# trials take a field each, and the edges and the page some 60 more.
FRAMES = 2800
VDP2_VRAM_SIZE = 0x80000
VDP_SYNC = "janus/libjanus/scu/bus/b/vdp/vdp_sync.c"
# How far from its place a write may fall, in dots: the reads that take the bearings, before, and the loop on FRC and
# the accesses around the write, after.
PLACE_BEFORE, PLACE_AFTER = 30, 60
# From Janus's latch of the counters to its write of TVMR, in dots (VDP1_VBE_DOTS's comment).
JANUS_WRITE_DOTS = 44
# How near --look's place must be to the two writes it falls between, in lines.
LOOK_TOLERANCE = 0.03


def parse_header(path):
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(SW_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}
	sweeps = [(m.group(1), int(m.group(2)), int(m.group(3)))
		for m in re.finditer(r"^\tSWEEP\((\w+),\s*(\d+),\s*(\d+)\)", text, re.M)]
	d["SW_W_DONE"] = d["SW_W_TRIALS"] + d["SW_PLACE_COUNT"] * d["SW_REPEATS"]
	d["SW_RECORD_WORDS"] = d["SW_W_DONE"] + 1
	return d, sweeps


def janus_dots(sdk):
	m = re.search(r"^#define VDP1_VBE_DOTS\s+(\d+)", (sdk / VDP_SYNC).read_text(encoding="utf-8"), re.M)
	if not m:
		raise ValueError("vdp_sync.c has no VDP1_VBE_DOTS")
	return int(m.group(1))


def read_record(path, d):
	vram = pathlib.Path(path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	off = d["SW_RECORD_OFFSET"]
	return [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["SW_RECORD_WORDS"])]


class Trial:
	def __init__(self, word, d, asked, after):
		self.result = (word >> d["SW_T_RESULT_SHIFT"]) & 3
		vcnt = (word >> d["SW_T_VCNT_SHIFT"]) & d["SW_T_COUNTER_MASK"]
		hcnt = word & d["SW_T_COUNTER_MASK"]
		self.place = vcnt * d["SW_LINE_DOTS"] + (((hcnt >> 1) + d["SW_HCNT_STEP_DOTS"]) & d["SW_HCNT_DOTS_MASK"])
		self.asked = asked
		self.after = after


def read_trials(words, d, sweeps):
	trials, at = {}, d["SW_W_TRIALS"]
	for name, line, tenths in sweeps:
		trials[name] = []
		for k in range(tenths * d["SW_REPEATS"]):
			asked = line * d["SW_LINE_DOTS"] + k * d["SW_LINE_DOTS"] // (10 * d["SW_REPEATS"])
			trials[name].append(Trial(words[at], d, asked, k % d["SW_REPEATS"] % 2 == 1))
			at += 1
	return trials


def lines(place, d):
	return (place - d["SW_BLANK_LINE"] * d["SW_LINE_DOTS"]) / d["SW_LINE_DOTS"]


def turn(trials, early):
	"""Between which places the outcome turned from early to another: the last write with it, by a latch before the
	write, and the first without it, by a latch after. None where there is no such write."""
	before = [t.place for t in trials if not t.after and t.result == early]
	after = [t.place for t in trials if t.after and t.result != early]
	return (max(before) if before else None), (min(after) if after else None)


def main(argv=None):
	parser = argparse.ArgumentParser(description="The disc that finds where the VDP1 looks at VBE (#977).")
	parser.add_argument("build", help="the folder with vdp1_vbe_sweep.cue (build/sdk/tests/vdp1_vbe_sweep)")
	parser.add_argument("--look", type=float, metavar="LINES",
		help="the place the emulator must take VBE at, in lines from the V blank's start")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_vbe_sweep_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	d, sweeps = parse_header(here / "vdp1_vbe_sweep" / "vdp1_vbe_sweep_test.h")
	if len(sweeps) != d["SW_SWEEP_COUNT"] or sum(s[2] for s in sweeps) != d["SW_PLACE_COUNT"]:
		print("vdp1_vbe_sweep: FAIL: the header has %d sweeps of %d tenths, not %d of %d" % (len(sweeps),
			sum(s[2] for s in sweeps), d["SW_SWEEP_COUNT"], d["SW_PLACE_COUNT"]))
		return 1
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_vbe_sweep_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
		bound = janus_dots(here.parent)
	except ValueError as e:
		print("vdp1_vbe_sweep: %s" % e, file=sys.stderr)
		return 2

	code, _lines, stderr = framecheck.run_emulator(run, str(build / "vdp1_vbe_sweep.cue"), FRAMES,
		str(out / "vdp1_vbe_sweep.png"), dump_dir=str(out / "dump"))
	if code != 0:
		print("vdp1_vbe_sweep: FAIL: the emulator exited %d: %s" % (code, stderr.strip()[-300:]))
		return 1
	words = read_record(out / "dump" / "vdp2-vram.bin", d)
	if words is None:
		print("vdp1_vbe_sweep: FAIL: no VDP2 VRAM dump")
		return 1
	if words[d["SW_W_MAGIC"]] != d["SW_MAGIC"] or words[d["SW_W_DONE"]] != d["SW_DONE"]:
		print("vdp1_vbe_sweep: FAIL: the record has no %s: the disc didn't finish" %
			("magic" if words[d["SW_W_MAGIC"]] != d["SW_MAGIC"] else "done mark"))
		return 1

	print("emulator: %s" % run)
	print("places in lines from the V counter's step to line %d" % d["SW_BLANK_LINE"])
	print("TVSTAT's VBLANK rises at %+.2f to %+.2f, its first HBLANK at %+.2f to %+.2f" % tuple(
		lines(words[d[w]], d) for w in ("SW_W_VBLANK_FIRST", "SW_W_VBLANK_LAST", "SW_W_HBLANK_FIRST",
			"SW_W_HBLANK_LAST")))

	trials = read_trials(words, d, sweeps)
	kept, erased = d["SW_KEPT"], d["SW_ERASED"]
	fails, turns = [], {}
	for name, _line, _tenths in sweeps:
		ts = trials[name]
		counts = [sum(1 for t in ts if t.result == r) for r in range(4)]
		early = kept if name == "CLEAR" else erased
		said = "%-6s %3d trials: %d erased, %d kept, %d cut short, %d bad" % (name, len(ts), counts[erased],
			counts[kept], counts[d["SW_PARTIAL"]], counts[d["SW_BAD"]])
		if name in ("SET", "FBCR", "CLEAR"):
			turns[name] = turn(ts, early)
			a, b = turns[name]
			said += "; turned between %s and %s" % tuple("--" if p is None else "%+.2f" % lines(p, d)
				for p in (a, b))
		print(said)
		if counts[d["SW_BAD"]]:
			fails.append("%s: %d trials whose change didn't come or whose words didn't hold" % (name,
				counts[d["SW_BAD"]]))
		off = [t for t in ts if not -PLACE_BEFORE <= t.place - t.asked <= PLACE_AFTER]
		if off:
			fails.append("%s: %d writes away from their place, the first at %+.2f for %+.2f" % (name, len(off),
				lines(off[0].place, d), lines(off[0].asked, d)))
	if any(t.result != kept for t in trials["NEVER"]):
		fails.append("NEVER: a trial erased with VBE at 0")
	if any(t.result != erased for t in trials["EARLY"]):
		fails.append("EARLY: a trial didn't erase with VBE set in the display")
	first = d["SW_BLANK_LINE"] * d["SW_LINE_DOTS"]
	if any(t.result != erased for t in trials["SET"] if t.after and t.place < first):
		fails.append("SET: a VBE set before the V blank didn't erase")

	last_good, first_late = turns["SET"]
	if first_late is None:
		print("VBE is late nowhere in the sweep: the emulator takes it at the change (saturn-chevoz before #329)")
	elif last_good is not None:
		janus = first + bound + JANUS_WRITE_DOTS
		print("Janus writes VBE by %+.2f (VDP1_VBE_DOTS %d)" % (lines(janus, d), bound))
		if janus >= first_late:
			fails.append("Janus's bound is past the place: VBE at %+.2f erased nothing" % lines(first_late, d))
	if args.look is not None:
		if first_late is None or last_good is None:
			fails.append("VBE isn't taken at %+.2f" % args.look)
		elif not lines(last_good, d) - LOOK_TOLERANCE <= args.look <= lines(first_late, d) + LOOK_TOLERANCE:
			fails.append("VBE is taken between %+.2f and %+.2f, not at %+.2f" % (lines(last_good, d),
				lines(first_late, d), args.look))

	for line in fails:
		print("vdp1_vbe_sweep: FAIL: " + line)
	if fails:
		return 1
	print("vdp1_vbe_sweep: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
