#!/usr/bin/env python3
"""
Name:         vdp1_first_list.py
Description:  The first list disc's script (#983, #989): runs sdk/tests/vdp1_first_list on an emulator and reads its
              record from the VDP2 VRAM dump. A list started as soon as vdp1_sync_interval_set(-1) returns must end, also
              with a V-blank-in callback that lasts until the display, and so must one started as soon as the fixed mode's
              vdp1_sync_interval_set(1) or (3) returns, called at different lines of the field. The disc's three
              controls ask for the change without waiting for it: as Janus did before #983, with the change written in the
              display, and as the fixed mode's setter did before #989. On the native none of the last two's lists may end,
              or the disc doesn't start its lists soon enough to see the fault. The first one's are only told: on the
              console 5 of 16 ended, because the change falls where the disc starts its list, some tens of cycles that
              aren't measured; since the native changes 180 cycles into line 0 (cheviman/saturn-chevoz#304) all do.
              Before #983 no list of the first two ended either, on both natives tried (29c9953e and
              saturn-chevoz#329's).
Version:      0.2.2
Created:      23-12-2026
Modified:     28-12-2026 (0.2.2: LINE_0 is told and not judged, cheviman/saturn-chevoz#304);
              23-12-2026 (0.2.1: the disc's line of the V blank, #989);
              23-12-2026 (0.2.0: the fixed mode's forms, #989)
Author:       Sebastian Toyos

    py sdk/tests/vdp1_first_list.py build/sdk/tests/vdp1_first_list [--out FOLDER] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The program starts near frame 855 (#832); its 112 trials take 7 to 9 fields each.
FRAMES = 2400
VDP2_VRAM_SIZE = 0x80000
# The forms, and whether their lists must end; None is told and not judged.
FORMS = (("JANUS", True), ("HELD", True), ("LINE_0", None), ("LATE", False), ("FIXED_1", True), ("FIXED_3", True),
	("FIXED_OLD", False))


def parse_header(path):
	"""The numbers vdp1_first_list_test.h defines."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	return {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(FL_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}


def main(argv=None):
	parser = argparse.ArgumentParser(description="The first list disc (#983, #989).")
	parser.add_argument("build", help="the folder with vdp1_first_list.cue (build/sdk/tests/vdp1_first_list)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_first_list_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "vdp1_first_list" / "vdp1_first_list_test.h")
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_first_list_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	code, _lines, stderr = framecheck.run_emulator(run, str(build / "vdp1_first_list.cue"), FRAMES,
		str(out / "vdp1_first_list.png"), dump_dir=str(out / "dump"))
	if code != 0:
		print("FAIL the emulator exited %d: %s" % (code, stderr.strip()[-300:]))
		return 1
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		print("FAIL no VDP2 VRAM dump")
		return 1
	words = [int.from_bytes(vram[at:at + 4], "big")
		for at in range(d["FL_RECORD_OFFSET"], d["FL_RECORD_OFFSET"] + 4 * (d["FL_W_DONE"] + 1), 4)]
	if words[d["FL_W_MAGIC"]] != d["FL_MAGIC"] or words[d["FL_W_DONE"]] != d["FL_DONE"]:
		print("FAIL no whole record: the disc didn't finish")
		return 1

	failures = 0
	trials = words[d["FL_W_TRIALS"]]
	if trials != d["FL_TRIALS"]:
		print("FAIL %d trials, not %d" % (trials, d["FL_TRIALS"]))
		failures += 1
	for form, ends in FORMS:
		at = d["FL_FORM_" + form]
		irq, cef = words[d["FL_W_ENDS"] + at], words[d["FL_W_CEF"] + at]
		want = trials if ends else 0
		ok = ends is None or (irq == want and cef == want)
		failures += not ok
		print("%s %-9s %d of %d lists ended, CEF set after %d; %s" % ("ok  " if ok else "FAIL", form, irq, trials, cef,
			"not judged" if ends is None else "every one must" if ends else "the control: none may"))
	print("vdp1_first_list: %s" % ("FAIL %d" % failures if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
