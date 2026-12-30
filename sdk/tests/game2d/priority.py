#!/usr/bin/env python3
"""
Name:         priority.py
Description:  Checks libgame2d's sounds with every slot taken (#1243), from priority.c's discs. The rules: which sound
              each slot's registers hold at the end (the native's --scsp-keys), and that every call said what the rule
              says (a green screen). game2d_priority_turned, every priority the other way round, must fail. The click:
              game2d_priority_takes takes the one audible slot again and again, and the output never jumps further than
              its waves do; game2d_priority_over plays over the slot with no release, and jumps, or the check sees
              nothing.
Version:      0.1.0
Created:      30-12-2026
Modified:     30-12-2026
Author:       Sebastian Toyos

    py sdk/tests/game2d/priority.py <build of the sdk>/tests/game2d [the emulator's options, framecheck.py's]
"""

import argparse
import math
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import framecheck

# The program starts near frame 855 on the native, and the longest scenario is over 250 frames later.
FRAMES = 1180
# The fit scenario's 60 sounds, one after another, end about 620 frames after the start.
FIT_FRAMES = 1600
# The BIOS keys a slot on and is heard while it boots: nothing before this frame is the program's. A frame is 735
# samples of --audio at the least.
BOOT_FRAMES = 800
BOOT_SAMPLES = BOOT_FRAMES * 735
GREEN = (0, 31, 0)
CHANNEL_SHIFT = 3
SLOTS = 32
# The slot's registers (ST-077-R2 p. 25, figure 4.2): SA's high bits and low word, and TL.
WORD_SA_HI, WORD_SA_LO, WORD_TL = 0, 1, 6
SA_HI_MASK = 0x000F
TL_MASK = 0x00FF
TL_MAX = 255
# priority.c's volumes, and what the rule leaves on each of the four slots asked about: the volume of the sound that
# is on it, or None for a slot keyed off.
FILL_VOLUME = 100
SPECIALS = 4
REQUEST_VOLUME = 209
EXPECTED = {0: REQUEST_VOLUME + 9, 1: REQUEST_VOLUME + 8, 2: None, 3: REQUEST_VOLUME + 6}
# The key ons the rule gives: one a slot, then requests 1, 2, 3, 5, 6, 8 and 9.
KEY_ONS = SLOTS + 7
# The slot each of them is keyed on, in order.
TAKEN = (2, 3, 1, 2, 3, 1, 0)
# priority.c's takes, and the sines' periods in samples: b's steps are the larger.
TAKES = 30
PERIOD_B = 50
# A silence longer than this is a slot keyed off and not yet on again.
GAP = 20
QUIET = 1e-4


def keys_read(path):
	"""The --scsp-keys record: (kind, slot, words) a line (emu/src/headless/scsp_keys.h)."""
	out = []
	for line in path.read_text(encoding="utf-8").splitlines():
		fields = line.split()
		if len(fields) >= 20 and int(fields[0]) >= BOOT_FRAMES:
			out.append((fields[2], int(fields[3]), [int(word, 16) for word in fields[4:]]))
	return out


def run_disc(run, folder, disc, extra, frames=FRAMES):
	cue, out = folder / (disc + ".cue"), folder / (disc + ".check")
	out.mkdir(exist_ok=True)
	png = out / "frame.png"
	png.unlink(missing_ok=True)
	record = out / "record"
	record.unlink(missing_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, None, None, [extra, record])
	if code != 0 or not record.is_file():
		raise ValueError("%s: the emulator ended with %d: %s %s" % (disc, code, " ".join(lines), stderr))
	w, h, rgba = framecheck.read_rgba(png)
	green = all(tuple(v >> CHANNEL_SHIFT for v in rgba[i:i + 3]) == GREEN for i in range(0, w * h * 4, 4))
	return record, green


def rules(run, folder, disc):
	"""What is wrong with the slots after the rules' disc; nothing when the rule was followed."""
	record, green = run_disc(run, folder, disc, "--scsp-keys")
	keys = keys_read(record)
	wrong = []
	on = [(slot, words) for kind, slot, words in keys if kind == "on"]
	if len(on) != KEY_ONS:
		wrong.append("%d key ons, expected %d" % (len(on), KEY_ONS))
	taken = tuple(slot for slot, _ in on[SLOTS:])
	if taken != TAKEN:
		wrong.append("the slots taken were %s, expected %s" % (list(taken), list(TAKEN)))
	state = {}
	for kind, slot, words in keys:
		if kind == "on":
			state[slot] = words
		elif kind == "off":
			state[slot] = None
		elif kind == "set" and state.get(slot) is not None:
			state[slot] = words
	for slot in range(SLOTS):
		words = state.get(slot)
		volume = None if words is None else TL_MAX - (words[WORD_TL] & TL_MASK)
		expected = EXPECTED[slot] if slot < SPECIALS else FILL_VOLUME + slot
		if volume != expected:
			wrong.append("slot %d holds volume %s, expected %s" % (slot, volume, expected))
	# A sound is where it was loaded: the slot's sound is told by its address too, the later one the greater.
	address = [((words[WORD_SA_HI] & SA_HI_MASK) << 16) | words[WORD_SA_LO] for _, words in on]
	if len(set(address)) != len(address):
		wrong.append("two key ons of one sound")
	if not green:
		wrong.append("a call didn't say what the rule says: the screen isn't green")
	return wrong


def wav_left(path):
	"""The left output of --audio's WAV: 32-bit floats, stereo."""
	data = path.read_bytes()
	at = data.index(b"data")
	size = struct.unpack_from("<I", data, at + 4)[0]
	values = struct.unpack_from("<%df" % (size // 4), data, at + 8)
	return values[0::2]


def clicks(run, folder, disc):
	"""(the largest step between two samples over the loudest one, the silences between sounds)."""
	record, green = run_disc(run, folder, disc, "--audio")
	left = wav_left(record)[BOOT_SAMPLES:]
	heard = [n for n, value in enumerate(left) if abs(value) > QUIET]
	if not heard:
		raise ValueError("%s: nothing is heard" % disc)
	if not green:
		raise ValueError("%s: a call failed: the screen isn't green" % disc)
	sound = left[heard[0]:heard[-1] + 1]
	peak = max(abs(value) for value in sound)
	step = max(abs(b - a) for a, b in zip(sound, sound[1:]))
	gaps = sum(1 for a, b in zip(heard, heard[1:]) if b - a > GAP)
	return step / peak, gaps


def main(argv):
	parser = argparse.ArgumentParser(description="Check libgame2d's sounds with every slot taken.")
	parser.add_argument("folder", help="the build's folder with the discs (tests/game2d)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
		if run.kind != "native":
			raise ValueError("--scsp-keys is the native's")
		folder = pathlib.Path(args.folder).resolve()
		print("emulator: %s" % run)
		failed = False

		wrong = rules(run, folder, "game2d_priority")
		print("%s rules: %s" % ("FAIL" if wrong else "ok  ", "; ".join(wrong) or "%d slots hold what the rule says" % SLOTS))
		failed = failed or bool(wrong)
		wrong = rules(run, folder, "game2d_priority_turned")
		print("%s control, priorities the other way round: %s" %
			("ok  " if wrong else "FAIL", "; ".join(wrong[:3]) or "the check passed it"))
		failed = failed or not wrong

		# The sine of the shorter period steps the furthest between two samples.
		wave = 2 * math.sin(math.pi / PERIOD_B)
		step, gaps = clicks(run, folder, "game2d_priority_takes")
		good = step <= 1.5 * wave and gaps == TAKES
		print("%s takes: the output steps %.3f of its peak at most (its waves %.3f), %d silences for %d takes" %
			("ok  " if good else "FAIL", step, wave, gaps, TAKES))
		failed = failed or not good
		step, gaps = clicks(run, folder, "game2d_priority_over")
		good = step > 3 * wave
		print("%s control, played over the slot: %.3f of its peak" % ("ok  " if good else "FAIL", step))
		failed = failed or not good
		# Its sound is compared between builds, by the whole --audio; here only that its calls said what they must.
		_, green = run_disc(run, folder, "game2d_priority_fit", "--audio", FIT_FRAMES)
		print("%s fewer sounds than slots: %s" % (("ok  ", "every one plays") if green else ("FAIL", "the screen isn't green")))
		failed = failed or not green
	except ValueError as e:
		sys.stderr.write("priority: %s\n" % e)
		return 2
	print("priority: %s" % ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
