#!/usr/bin/env python3
"""
Name:         fields.py
Description:  The fields probe's record (#46, #554): runs the disc, reads its record from the VDP2 VRAM dump and
              prints every word, then checks the counters: the magic, the control word, that the frames add up,
              that enough fields were measured, that the VBLANK-OUTs cover the frames, that every VBLANK-OUT after
              a change request is counted as late or on time, and that the control's frames took two fields or more
              and read BEF 1 at the VBLANK-OUT after each change asked.
Version:      0.4.1
Created:      08-12-2026
Modified:     16-12-2026 (0.4.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026 (#554: the probe's frames judged, one field each as on the console)
Author:       Sebastian Toyos

The probe's frames must take one field each, with CEF 0 at the VBLANK-OUT after every change asked: the console's
answer (12-12-2026, SD folder 2-604 fields). With Janus's read before #604 they take two, on the console (08-12-2026,
O-554) and, since #554, on the native. The control, whose frames wait a field more by construction, proves the counters
work: no frame of one field, and a BEF of 1 at the VBLANK-OUT after each change asked (the change copies CEF to BEF).
The probe disc run as if it were the control fails the control word's and the frames' checks.
Until 26a67146 the control read CEF 1 at each frame's VBLANK-OUT, its list drawn in the blank; libgame2d's clear by
polygon since (#46) doesn't fit in the blank on the native, and the BEF read took its place.

    py sdk/tests/game2d/fields.py <build of the sdk>/tests/game2d/game2d_fields.cue [--out DIR] [the emulator's options]
"""

import argparse
import os
import pathlib
import re
import sys

# framecheck.py is in sdk/tests, this folder's parent.
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import framecheck

# Where the console's change is over: two H-blank-ins after VBLANK-OUT (vdp_sync.c's VDP1_CHANGE_DONE_LINE, measured
# on the console by sdk/tests/vdp1_change, #604). Janus's VBLANK-OUT work after a change asked waits for it before it
# reads CEF, so the disc's own VBLANK-OUT callback, after Janus's, reads VCNT at this line or later at every VBLANK-OUT
# of the probe, whose frames all ask for a change. Until #604 it read line 0, before the console's change: the
# native up to a5a74ed9, which changed one line after VBLANK-IN, couldn't tell, and this check did. Since #554 the
# native changes where the console does, and that read shows two fields a frame on it too.
CHANGE_DONE_LINE = 2
# An SDK disc boots near frame 855 on the native (664 measured with the ODE); the warm-up's 60 frames and the 600
# fields measured end before 1,680, and the rest shows the results.
FRAMES = 2580
VDP2_VRAM_SIZE = 0x80000
VDP2_BANK_SIZE = 0x20000


def parse_header(path):
	"""The defines of fields_test.h."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {}
	for m in re.finditer(r"^#define\s+(FIELDS_\w+)\s+(0x[0-9A-Fa-f]+|\d+)(UL)?\b", text, re.M):
		d[m.group(1)] = int(m.group(2), 0)
	return d


def read_record(vram_path, d):
	vram = pathlib.Path(vram_path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	off = d["FIELDS_RECORD_BANK"] * VDP2_BANK_SIZE + d["FIELDS_RECORD_OFFSET"]
	return [int.from_bytes(vram[off + 4 * i:off + 4 * i + 4], "big") for i in range(d["FIELDS_RECORD_WORDS"])]


def main(argv=None):
	parser = argparse.ArgumentParser(description="The fields probe's record (#46, #554).")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc>.check)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("fields: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	cue = pathlib.Path(args.cue).resolve()
	out = pathlib.Path(args.out) if args.out else cue.parent / (cue.stem + ".check")
	out.mkdir(parents=True, exist_ok=True)

	here = pathlib.Path(__file__).resolve().parent
	d = parse_header(here / "fields_test.h")

	stem = cue.stem
	control = stem.endswith("_control")
	dump = out / ("dump_" + stem)
	png = out / (stem + ".png")
	code, lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png), dump_dir=str(dump))
	if code != 0:
		sys.stderr.write("\n".join(lines) + "\n" + stderr)
		print("FAIL: the emulator ended with %d" % code)
		return 1

	words = read_record(dump / "vdp2-vram.bin", d)
	if words is None:
		print("FAIL: no VDP2 VRAM dump")
		return 1

	# Print every word by name.
	names = []
	for key in sorted(d, key=lambda k: d[k]):
		if key.startswith("FIELDS_W_") and isinstance(d[key], int) and d[key] < d["FIELDS_RECORD_WORDS"]:
			name = key[len("FIELDS_W_"):].lower()
			names.append((d[key], name))
	seen = set()
	for offset, name in names:
		if offset not in seen:
			seen.add(offset)
			print("  %s: %d" % (name, words[offset]))

	fails = []

	# Magic.
	if words[d["FIELDS_W_MAGIC"]] != d["FIELDS_MAGIC"]:
		fails.append("FAIL: the disc didn't write its record (magic %08X)" % words[d["FIELDS_W_MAGIC"]])

	# Control word.
	expected_control = 1 if control else 0
	if words[d["FIELDS_W_CONTROL"]] != expected_control:
		fails.append("FAIL: control word is %d, expected %d" % (words[d["FIELDS_W_CONTROL"]], expected_control))

	# one + two + more must equal frames.
	frames = words[d["FIELDS_W_FRAMES"]]
	one = words[d["FIELDS_W_ONE"]]
	two = words[d["FIELDS_W_TWO"]]
	more = words[d["FIELDS_W_MORE"]]
	total = one + two + more
	if total != frames:
		fails.append("FAIL: one + two + more = %d, expected the %d frames" % (total, frames))

	# ins must be >= FIELDS_MEASURED.
	ins = words[d["FIELDS_W_INS"]]
	if ins < d["FIELDS_MEASURED"]:
		fails.append("FAIL: ins %d, expected at least %d" % (ins, d["FIELDS_MEASURED"]))

	# one + 2*two <= outs.
	outs = words[d["FIELDS_W_OUTS"]]
	if one + 2 * two > outs:
		fails.append("FAIL: one + 2*two = %d, more than outs %d" % (one + 2 * two, outs))

	# late + on_time <= asked.
	asked = words[d["FIELDS_W_ASKED"]]
	late = words[d["FIELDS_W_LATE"]]
	on_time = words[d["FIELDS_W_ON_TIME"]]
	if late + on_time > asked:
		fails.append("FAIL: late + on_time = %d, more than asked %d" % (late + on_time, asked))

	# The control: one must be 0.
	if control and one != 0:
		fails.append("FAIL: the control's frames took one field: the counter doesn't see the extra wait")
	# The change copies CEF, 1 with the list ended, to BEF (fields_test.h): the control reads BEF 1 at the VBLANK-OUT
	# after every change asked, which shows that the EDSR read sees a 1.
	bef_out = words[d["FIELDS_W_BEF_OUT"]]
	if control and bef_out != asked:
		fails.append("FAIL: the control read BEF 1 at %d VBLANK-OUTs after a change asked, not at its %d: the EDSR read "
			"doesn't see a 1" % (bef_out, asked))

	# The probe: every VBLANK-OUT comes after a change asked, so every one is read past the change's line.
	vcnt_out_min = words[d["FIELDS_W_VCNT_OUT_MIN"]]
	if not control and vcnt_out_min < CHANGE_DONE_LINE:
		fails.append("FAIL: a VBLANK-OUT read at line %d, before the console's change is over at line %d: Janus reads "
			"CEF before the change (#604)" % (vcnt_out_min, CHANGE_DONE_LINE))

	if not control and (one != frames or late != 0):
		fails.append("FAIL: %d of %d frames took one field, and CEF read 1 after %d of %d changes asked: the console "
			"takes one field a frame and no late change (#604)" % (one, frames, late, asked))

	print("fields per frame: %.2f" % (outs / frames if frames else 0.0))

	for line in fails:
		print(line)
	if fails:
		print("fields: failed")
		return 1
	print("fields: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
