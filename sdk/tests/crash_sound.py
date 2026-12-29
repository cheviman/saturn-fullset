#!/usr/bin/env python3
"""
Name:         crash_sound.py
Description:  The crash screen's and an assert's silence (#1213): sdk/tests/crash_sound's discs on the native
              emulator, a sound looping as the program fails, on the master, on the slave and in the V-blank-in's
              handler, by an address error and by an assert.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

Each case has to show the crash screen (its CPU and title read out of VDP2 VRAM), to have had sound, and to be silent
from one field after the screen on. --control runs the same discs with __reset() leaving the sound alone, and each one
has to be still sounding in the run's last second.

The screen's field is the first of the run's last stretch of equal frames (--frame-hashes); the sound's, the one its
last sample that isn't zero is in (--audio), at the run's samples per field.

    python3 sdk/tests/crash_sound.py <build of the sdk> [--control] [--jobs N] [--out DIR] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH]
"""

import argparse
import struct
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import chipcheck
import framecheck

# The program starts near frame 855 with the US BIOS and fails 90 fields later; the crash's text takes about a second
# on the SCI before the screen.
FRAMES = 1200
RATE = 44100

CASES = {
	"master_address": ("master", "Exception occurred: CPU address error"),
	"master_assert": ("master", 'Assertion "_zero == 1" failed'),
	"slave_address": ("slave", "Exception occurred: CPU address error"),
	"slave_assert": ("slave", 'Assertion "_zero == 1" failed'),
	"handler_address": ("master", "Exception occurred: CPU address error"),
	"handler_assert": ("master", 'Assertion "_zero == 1" failed'),
}


def samples_of(path):
	"""The WAV's samples' absolute values (32-bit float stereo, chevoz's --audio)."""
	data = path.read_bytes()
	at = data.find(b"data")
	if at < 0:
		raise SystemExit(f"{path}: no data chunk")
	return [abs(v) for v in struct.unpack(f"<{(len(data) - at - 8) // 4}f", data[at + 8:])]


def run_disc(run, build, name, out):
	folder = out / name
	folder.mkdir(parents=True, exist_ok=True)
	cue = build / "tests" / "crash_sound" / f"crash_sound_{name}.cue"
	wav = folder / "audio.wav"
	hashes = folder / "hashes.txt"
	wav.unlink(missing_ok=True)
	hashes.unlink(missing_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, folder / "frame.png", dump_dir=folder / "dump",
		extra_args=["--audio", wav, "--frame-hashes", hashes])
	if code != 0:
		raise SystemExit(f"{name}: the emulator ended with {code}\n" + "\n".join(lines[-5:]) + stderr[-800:])
	text = "\n".join(chipcheck.dbgio_text((folder / "dump" / "vdp2-vram.bin").read_bytes()))
	frames = [line.split()[1] for line in hashes.read_text().splitlines()]
	screen = len(frames) - 1
	while screen > 0 and frames[screen - 1] == frames[-1]:
		screen -= 1
	samples = samples_of(wav)
	per_field = len(samples) / FRAMES
	last = next((i for i in range(len(samples) - 1, -1, -1) if samples[i] != 0.0), -1)
	silent = int(last // per_field) + 1 if last >= 0 else 0
	tail = max(samples[-2 * RATE:], default=0.0)
	return text, screen, silent, tail


def main():
	parser = argparse.ArgumentParser(description="The crash screen's silence (#1213).")
	parser.add_argument("build", type=Path)
	parser.add_argument("--control", action="store_true")
	parser.add_argument("--jobs", type=int, default=2)
	parser.add_argument("--out", type=Path)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	if run.kind != "native":
		print("crash_sound: --audio and --frame-hashes are the native emulator's: skipped")
		return 0
	out = args.out or Path(tempfile.mkdtemp(prefix="crash_sound-"))
	build = args.build.resolve()
	names = [case + ("_control" if args.control else "") for case in CASES]
	with ThreadPoolExecutor(args.jobs) as pool:
		done = dict(zip(CASES, pool.map(lambda n: run_disc(run, build, n, out), names)))

	failed = 0
	for case, (cpu, title) in CASES.items():
		text, screen, silent, tail = done[case]
		bad = []
		# The screen wraps at 40 columns: the title is looked for with the breaks taken out.
		if title.replace(" ", "") not in text.replace("\n", "").replace(" ", "") or f"On the {cpu} SH-2:" not in text:
			bad.append("the screen isn't the crash's: " + repr(text[:120]))
		if silent == 0:
			bad.append("no sound at all")
		if args.control:
			if tail == 0.0:
				bad.append("silent at the end")
		elif silent > screen + 1 or tail != 0.0:
			bad.append(f"sound up to field {silent}, the screen at {screen}, up to {tail:.4f} at the end")
		failed += bool(bad)
		print(f"crash_sound {case}{' --control' if args.control else ''}: {'FAILED' if bad else 'ok'}"
			+ (f" ({'; '.join(bad)})" if bad else f" (screen at {screen}, sound to {silent}, end {tail:.4f})"))
	print(f"crash_sound: {'FAILED, %d' % failed if failed else 'passed'}; frames in {out}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
