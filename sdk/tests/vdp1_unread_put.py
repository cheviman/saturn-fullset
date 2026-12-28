#!/usr/bin/env python3
"""
Name:         vdp1_unread_put.py
Description:  The unread put discs' script (#1106): runs sdk/tests/vdp1_unread_put's discs on an emulator and reads their
              records from the VDP2 VRAM dump. It checks:
              - unread: every picture read back is wholly its own, with its list written while the one before was being
                drawn, in the variable interval, with the change held for the commit, in the fixed one and with the puts
                and the render back to back, in both orders; one render callback a picture and no put callback for an unread put; and
                vdp2_sync_busy() is true from vdp2_sync() until the V-blank-in;
              - before (the control of the wait): the same pictures with vdp1_sync_cmdt_put(), whose call waits for the
                drawing: over WAIT_RATIO times the unread put's, in every step where the list is put during a drawing,
                and still one render callback a picture, with that put returning before the list's change (#1126);
              - over (the control of the pictures): an unread put over the list being drawn leaves pictures that aren't
                their own.
              Every disc also counts the puts still going when the sync before them ends, and vdp1_sync_put_wait() must
              leave none of them going (#1126).
Version:      0.2.0
Created:      28-12-2026
Modified:     28-12-2026 (0.2.0: vdp1_sync_put_wait() after the sync's end, #1126;
              0.1.1: the put of before counts its render callbacks, #1126)
Author:       Sebastian Toyos

    py sdk/tests/vdp1_unread_put.py build/sdk/tests/vdp1_unread_put [--out FOLDER] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The program starts near frame 855 (#832), and its five steps of 20 pictures take under 300 fields
FRAMES = 1600
VDP2_VRAM_SIZE = 0x80000
DISCS = (("unread", "vdp1_unread_put"), ("before", "vdp1_unread_put_before"), ("over", "vdp1_unread_put_over"))
STEPS = ("variable", "commit", "fixed 2", "back to back, jump first", "back to back, list first")
# A tick of the FRT at phi/32 on NTSC at 320 dots (26.8741 MHz), in microseconds
TICK_US = 32 / 26.8741
# The put of before must take this many times the unread one's
WAIT_RATIO = 10


def parse_header(path):
	"""The numbers vdp1_unread_put_test.h defines."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(VU_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}
	d["VU_W_DONE"] = d["VU_W_STEPS"] + d["VU_STEPS"] * d["VU_STEP_WORDS"]
	return d


def read_record(path, d):
	vram = pathlib.Path(path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	words = [int.from_bytes(vram[at:at + 4], "big")
		for at in range(d["VU_RECORD_OFFSET"], d["VU_RECORD_OFFSET"] + 4 * (d["VU_W_DONE"] + 1), 4)]
	return words if words[d["VU_W_MAGIC"]] == d["VU_MAGIC"] and words[d["VU_W_DONE"]] == d["VU_DONE"] else None


def steps_of(words, d):
	def step(k):
		base = d["VU_W_STEPS"] + d["VU_STEP_WORDS"] * k
		return {name[len("VU_S_"):].lower(): words[base + at] for name, at in d.items() if name.startswith("VU_S_")}
	return [step(k) for k in range(d["VU_STEPS"])]


def said(s, d):
	mean = s["put_sum"] / (d["VU_PICTURES"] - 1)
	return ("%d of %d pictures wrong (%d torn), %d puts during a drawing; the list's put %.0f to %.0f us (%.0f mean), "
		"the jump's at most %.0f us; %d fields, %d renders, %d put callbacks over the sync's") % (s["wrong"],
		s["checked"], s["torn"], s["drawing"], s["put_min"] * TICK_US, s["put_max"] * TICK_US, mean * TICK_US,
		s["jump_max"] * TICK_US, s["fields"], s["renders"], s["puts"])


def check(records, d):
	"""(ok, line) for every check."""
	pictures, checked = d["VU_PICTURES"], d["VU_PICTURES"] - 2
	for disc, words in records.items():
		for k, s in enumerate(steps_of(words, d)):
			# The back to back steps put their list after the drawing before, not in it
			back = k in (d["VU_STEP_AROUND"], d["VU_STEP_AFTER"])
			during = 0 if back else pictures - 1
			ok = (s["checked"], s["drawing"]) == (checked, during)
			if disc == "over":
				ok = ok if back else ok and s["wrong"] > 0
			else:
				ok = ok and (s["wrong"], s["renders"], s["puts"]) == (0, pictures, 0)
			# The put of before waits for the list being drawn to end and returns before its change: one render callback
			# a picture all the same (#1126, in the fixed interval 39 for 20)
			if disc == "before":
				ok = (s["checked"], s["wrong"], s["drawing"], s["renders"]) == (checked, 0, during, pictures)
			yield ok, "%s, %s: %s" % (disc, STEPS[k], said(s, d))
		across, early = words[d["VU_W_WAIT_ACROSS"]], words[d["VU_W_WAIT_EARLY"]]
		yield across > 0 and early == 0, "%s: %d puts still going after the sync before them ended, %d after " \
			"vdp1_sync_put_wait()" % (disc, across, early)
	if "unread" in records and "before" in records:
		for k, (new, old) in enumerate(zip(steps_of(records["unread"], d), steps_of(records["before"], d))):
			if k not in (d["VU_STEP_AROUND"], d["VU_STEP_AFTER"]):
				yield old["put_sum"] > WAIT_RATIO * new["put_sum"], "%s: the put of before takes %.1f times the unread " \
					"one's" % (STEPS[k], old["put_sum"] / max(new["put_sum"], 1))
	words = records.get("unread")
	if words:
		idle, asked, turns, fields, done = (words[d["VU_W_VDP2_" + n]] for n in
			("IDLE", "ASKED", "TURNS", "FIELDS", "DONE"))
		yield (idle, asked, fields, done) == (0, 1, 1, 0) and turns > 0, ("vdp2_sync_busy: %d before vdp2_sync, %d "
			"after it, %d turns over %d V-blank-ins, %d after them") % (idle, asked, turns, fields, done)


def main(argv=None):
	parser = argparse.ArgumentParser(description="The unread put discs (#1106).")
	parser.add_argument("build", help="the folder with the discs (build/sdk/tests/vdp1_unread_put)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_unread_put_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "vdp1_unread_put" / "vdp1_unread_put_test.h")
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_unread_put_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures = 0
	records = {}
	for name, disc in DISCS:
		dump = out / name
		code, _lines, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES,
			str(out / (name + ".png")), dump_dir=str(dump))
		words = read_record(dump / "vdp2-vram.bin", d) if code == 0 else None
		if words is None:
			print("FAIL %s: no whole record, the disc didn't finish %s" % (name, stderr.strip()[-300:]))
			failures += 1
			continue
		records[name] = words
	for ok, line in check(records, d):
		failures += not ok
		print("%s %s" % ("ok  " if ok else "FAIL", line))
	print("vdp1_unread_put: %s" % ("FAIL %d" % failures if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
