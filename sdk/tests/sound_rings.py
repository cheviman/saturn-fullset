"""
Name:         sound_rings.py
Description:  A long sample on three slots at once (#1130): builds sdk/tests/sound_rings from a reference build of the
              sdk and runs its three discs. With a ring for each from scsp_sound_sample_ring_take(), --scsp-keys must
              show the three keyed on, each from its own ring and at its own pitch, until the program stops them. In the
              control, copies of one sample, the first two must be keyed off by the next. The margin's disc says how
              long after a slot enters a ring's block the driver has the other one written, with three streams.
Version:      0.2.0
Created:      28-12-2026
Modified:     28-12-2026 (0.2.0: three streams at 88,200 Hz and one at 176,400 must arrive, #1136)
Author:       Sebastian Toyos

The words of --scsp-keys are the slot's registers (ST-077-R2 p. 25, Figure 4.2): SA's high bits in $00, its low ones in
$02, OCT and FNS in $10.

    py sdk/tests/sound_rings.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "sound_rings"
DISC = "sound_rings"
CONTROL = "sound_rings_one"
MARGIN = "sound_rings_margin"
# SDK discs reach their program around frame 855 with the US BIOS.
FRAMES = 1300
MARGIN_FRAMES = 3600
LAST_LINE = "done"

# main.c's
SLOTS = (1, 2, 3)
FNS = (0, 256, 512)
# $10 of a slot at OCT -1: OCT in bits 14-11 as two's complement, FNS in bits 9-0.
OCT_WORD = 0xF << 11
RATE = 44100
# The program stops them after 120 fields: nothing but the stop may key them off before 1.5 seconds of sound.
SOUNDS = int(1.5 * RATE)
# A key off made by the next slot's play comes within the driver's time to fill a ring's block: far under this.
AT_ONCE = RATE // 4
FRT_HZ = 26874100 / 128


def said(lines, name):
	return [[int(n) for n in line.split()[1:]] for line in lines if line.split() and line.split()[0] == name]


def keys(path):
	"""(sample, on or off, slot, SA, FNS word) for each key on and off of main.c's slots."""
	found = []
	for line in path.read_text().splitlines():
		fields = line.split()
		slot = int(fields[3])
		if fields[2] not in ("on", "off") or slot not in SLOTS:
			continue
		words = [int(w, 16) for w in fields[4:]]
		found.append((int(fields[1]), fields[2], slot, (words[0] & 0xF) << 16 | words[1], words[8]))
	return found


def lives(found):
	"""Each slot's (sample of its key on, samples it sounded or None, SA, pitch word): its last key on."""
	out = {}
	for sample, kind, slot, sa, pitch in found:
		if kind == "on":
			out[slot] = (sample, None, sa, pitch)
		elif slot in out and out[slot][1] is None:
			out[slot] = (out[slot][0], sample - out[slot][0], out[slot][2], out[slot][3])
	return out


def check(lines, found, control):
	rings = {slot: ring for slot, ring, _ in said(lines, "ring")}
	results = [
		("6 wrong calls refused, nothing taken", None if said(lines, "arguments") == [[6, 6, 0]]
			else str(said(lines, "arguments"))),
		("with no room: the error, other and sound RAM as they were", None if said(lines, "noroom") == [[-1, 1, 1]]
			else str(said(lines, "noroom"))),
	]
	if not control:
		results.append(("two rings take 16,392 bytes, the same data", None
			if said(lines, "rings") == [[16392, 0, 0]] else str(said(lines, "rings"))))
		results.append(("three rings, each its own", None if len(set(rings.values())) == 3 else str(rings)))
	slots = lives(found)
	for i, slot in enumerate(SLOTS):
		if slot not in slots:
			results.append((f"slot {slot}: keyed on", "it was not"))
			continue
		sample, sounded, sa, pitch = slots[slot]
		who = f"control, slot {slot}" if control else f"slot {slot}"
		results.append((f"{who}: from its ring, FNS {FNS[i]}", None if sa == rings.get(slot) and pitch == OCT_WORD | FNS[i]
			else f"SA {sa:#x} of {rings.get(slot)}, pitch word {pitch:#06x}"))
		if control and slot != SLOTS[-1]:
			results.append((f"{who}: keyed off by the next play, after {sounded} samples",
				None if sounded is not None and sounded < AT_ONCE else "it was not"))
		else:
			results.append((f"{who}: sounds {sounded} samples, to the stop",
				None if sounded is not None and sounded >= SOUNDS else "keyed off before the stop"))
	return results


def check_margin(lines):
	results = []
	for streams, bits, oct_, worst, block, late, wrong in said(lines, "margin"):
		ms = worst * 1000 / FRT_HZ
		whole = block * 1000 / FRT_HZ
		text = (f"streams: {streams}, {bits}-bit, {RATE << oct_} Hz: the last refill ends {ms:.1f} ms after the block is entered, "
			f"of {whole:.1f} ms; {late} late")
		# What scsp.h states arrives in time: three streams at 88,200 Hz, one at twice that. Past it, only reported.
		if oct_ <= 1 or (oct_ == 2 and streams == 1):
			results.append((text, None if late == 0 and wrong == 0 else f"{late} late, {wrong} halves wrong"))
		else:
			results.append((text, None))
	if len(results) != 16:
		results.append(("the margin's 16 lines", str(len(results))))
	return results


def main():
	parser = argparse.ArgumentParser(description="A long sample on three slots at once (#1130).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_rings.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sound_rings.py: --scsp-keys is the native emulator's (chevoz_headless, #61)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-sound_rings-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		results = []
		for disc in (DISC, CONTROL, MARGIN):
			record = base / f"{disc}-keys.txt"
			extra = [] if disc == MARGIN else ["--scsp-keys", str(record)]
			lines = sci_project.run_disc(run, base, disc, MARGIN_FRAMES if disc == MARGIN else FRAMES, extra,
				until=LAST_LINE)
			if LAST_LINE not in lines:
				results.append((disc, "it did not reach its end\n" + "\n".join(lines[-10:])))
			results += check_margin(lines) if disc == MARGIN else check(lines, keys(record), disc == CONTROL)

		failed = 0
		for what, problem in results:
			if problem:
				failed += 1
				print(f"FAIL {what}: {problem}")
			else:
				print(f"ok   {what}")
		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
