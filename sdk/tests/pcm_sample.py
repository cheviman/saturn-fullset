#!/usr/bin/env python3
"""
Name:         pcm_sample.py
Description:  Checks the pcm sample (#84) in htmlsaturn's headless: sound RAM holds each WAV's samples as the
              SCSP reads them, worked out here from the WAV as Python's wave module reads it (not satasset), and
              the slot that plays it points at them, steps them at the WAV's rate and is sounding.
Version:      0.1.0
Created:      21-11-2026
Modified:     21-11-2026
Author:       Sebastian Toyos

    py sdk/tests/pcm_sample.py <htmlsaturn folder> <build>/samples/pcm/pcm.cue [--bios us|eur|jp|<path>]
    py sdk/tests/pcm_sample.py <htmlsaturn folder> <build>/samples/pcm/pcm_control.cue --expect-fail "slot 0"

Why it reads the slots as htmlsaturn decodes them (frame.mjs --dump's scsp-slots.json) and not the register
words: the words are what main.c wrote, from bit positions main.c took from htmlsaturn itself (the manual's
Figure 4.2 is a drawing whose columns don't survive its text), so reading them back with the same positions
would check main.c against main.c. What the engine does with them (which address it reads, how fast it steps,
whether the envelope is sounding) is the emulator's answer, and the WAV is the reference for each.

The SCSP's facts, from its manual (ST-077-R2): 8- and 16-bit two's complement samples (p. 37, Table 4.13), SA a
byte address and LSA/LEA counted in samples from it (p. 37), and a slot stepping one source sample an output
sample at 44.1 kHz when OCT and FNS are 0 (p. 10, p. 73). The engine's units, from htmlsaturn's scsp.js: the
addresses LSA/LEA and the phase counter in fixed point of SCSP_FREQ_LB bits, the step finc the same (1 << 10
is one sample an output sample), and the envelope phase PHASE_RELEASE = 3 for a slot that is not sounding.
"""

import argparse
import json
import os
import pathlib
import struct
import sys
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import chipcheck

# The disc's frames: the BIOS boot takes most of them (as the palette sample's 900).
FRAMES = 900
# ST-077-R2 p. 10: the SCSP's output rate.
SCSP_RATE = 44100
# htmlsaturn scsp.js: SCSP_FREQ_LB, the fraction bits of the slot's addresses, phase counter and step.
FREQ_LB = 10
# htmlsaturn scsp.js: the envelope phase of a slot that is released (or never keyed on).
PHASE_RELEASE = 3
# ST-077-R2 p. 38, Table 4.14: LPCTL 1 is the normal loop, which the sample uses so the tone keeps sounding.
LPCTL_NORMAL = 1
# FNS's step: the rate a slot plays is within one part in 1024 of the one asked for (ST-077-R2 p. 73).
FNS_ONE = 1024
# 8-bit WAV samples are unsigned around 128 (the RIFF/WAVE format); the SCSP's are two's complement.
PCM8_SIGN = 0x80
# The back screen colour main.c sets (RGB1555 channels), so frame.mjs has something to check: the program ran.
BACK_RGB555 = [0, 0, 16]
SCREEN_W, SCREEN_H = 320, 224

# Which WAV each slot plays (main.c): the sample's own files.
SAMPLE_DIR = pathlib.Path(__file__).resolve().parent.parent / "samples" / "pcm"
SLOTS = ((0, "tone16.wav"), (1, "tone8.wav"))


def scsp_bytes(path):
	"""The WAV as the wave module reads it, and the bytes sound RAM must hold for it: 16-bit samples as words
	high byte first (the SH-2's and 68000's order), 8-bit ones with the top bit flipped."""
	with wave.open(str(path), "rb") as w:
		if w.getnchannels() != 1:
			raise SystemExit("%s is not mono" % path)
		rate, width, frames = w.getframerate(), w.getsampwidth(), w.readframes(w.getnframes())
	if width == 2:
		data = b"".join(struct.pack(">h", v) for (v,) in struct.iter_unpack("<h", frames))
	elif width == 1:
		data = bytes(b ^ PCM8_SIGN for b in frames)
	else:
		raise SystemExit("%s: %d bytes a sample" % (path, width))
	return rate, width, len(frames) // width, data


def check_slot(num, wav_name, slot, sound_ram):
	"""The FAIL lines for one slot (an empty list when it plays the WAV)."""
	rate, width, count, data = scsp_bytes(SAMPLE_DIR / wav_name)
	name = "slot %d (%s)" % (num, wav_name)
	fails = []
	if slot["key"] != 1:
		fails.append("%s: KYONB is %d, not keyed on" % (name, slot["key"]))
	if slot["ecurp"] == PHASE_RELEASE:
		fails.append("%s: its envelope is released, not sounding" % name)
	if slot["pcm8b"] != (1 if width == 1 else 0):
		fails.append("%s: PCM8B is %d for a %d-bit WAV" % (name, slot["pcm8b"], width * 8))
	sa = slot["sa"]
	if width == 2 and sa & 1:
		fails.append("%s: SA 0x%05X is odd for 16-bit samples (ST-077-R2 p. 37)" % (name, sa))
	held = bytes(sound_ram[sa:sa + len(data)])
	if held != data:
		first = next((i for i in range(min(len(held), len(data))) if held[i] != data[i]), min(len(held), len(data)))
		fails.append("%s: sound RAM at SA 0x%05X differs from the WAV from byte %d of %d" % (name, sa, first, len(data)))
	lsa, lea = slot["lsa"] >> FREQ_LB, slot["lea"] >> FREQ_LB
	if slot["lpctl"] != LPCTL_NORMAL or lsa != 0 or lea != count - 1:
		fails.append("%s: loop LPCTL %d from %d to %d, expected the normal loop over the whole WAV, 0 to %d"
			% (name, slot["lpctl"], lsa, lea, count - 1))
	played = SCSP_RATE * slot["finc"] / (1 << FREQ_LB)
	if abs(played - rate) * FNS_ONE > rate:
		fails.append("%s: steps at %.1f Hz, the WAV is %d Hz" % (name, played, rate))
	position = slot["fcnt"] >> FREQ_LB
	if not lsa <= position <= lea:
		fails.append("%s: reading sample %d, outside its loop %d..%d" % (name, position, lsa, lea))
	return fails


def main(argv):
	parser = argparse.ArgumentParser(description="Check the pcm sample's sound RAM and SCSP slots.")
	parser.add_argument("htmlsaturn", help="htmlsaturn checkout directory")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--bios", help="us, eur, jp or a BIOS path")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.pcm)")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the run must fail and a FAIL line must name TEXT")
	args = parser.parse_args(argv)

	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".pcm")
	out.mkdir(parents=True, exist_ok=True)
	region = {"name": "back", "x": 0, "y": 0, "w": SCREEN_W, "h": SCREEN_H, "rgb555": BACK_RGB555}
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "regions": [region]}))

	code, fail_lines, stderr = chipcheck.run_frame_mjs("pcm_sample", args.htmlsaturn, str(disc), out, args.bios,
		pathlib.Path(__file__).resolve().parent / "frame.mjs")
	dump = out / "dump"
	slots_path = dump / "scsp-slots.json"
	ram_path = dump / "sound-ram.bin"
	if not slots_path.is_file() or not ram_path.is_file():
		sys.stderr.write(stderr)
		sys.stderr.write("pcm_sample: %s or %s is missing\n" % (slots_path, ram_path))
		return 2
	slots = json.loads(slots_path.read_text())
	sound_ram = ram_path.read_bytes()

	for num, wav_name in SLOTS:
		lines = ["FAIL " + f for f in check_slot(num, wav_name, slots[num], sound_ram)]
		for line in lines:
			print(line)
		if not lines:
			print("ok   slot %d plays %s" % (num, wav_name))
		fail_lines += lines
	failed = code == 1 or bool(fail_lines)

	if args.expect_fail:
		if not failed:
			print("control: the run passed, it must fail")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("control: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0

	print("pcm_sample: passed" if not failed else "pcm_sample: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
