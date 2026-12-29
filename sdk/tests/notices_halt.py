#!/usr/bin/env python3
"""
Name:         notices_halt.py
Description:  The test of notice_halt (#1204): sdk/tests/notices_halt's discs on the native emulator, called from the
              V-blank-in's handler and from main with a VDP1 list, a DMA and a slave job on their way and a sound looping.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

Each case's last frame has to be, pixel for pixel, the one of the same call with nothing on its way, and its last second of
sound, silence:

    handler, main                     as quiet_stop, which is notice_stop in a quiet machine
    handler_picture, main_picture     as quiet_picture
    handler_picture_fixed             as quiet_picture_fixed

and over the picture the three sprites have to be there, darkened, or two empty frames would pass for equal ones.
The port of pads has a multitap with six 3D pads, so each field's INTBACK has two batches. --control runs stop_handler and
stop_main, the same discs with notice_stop, and each one has to fail; then handler and main must have had sound before the
stop, or the silence proves nothing.

    python3 sdk/tests/notices_halt.py <build of the sdk> [--control] [--jobs N] [--out DIR] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH]
"""

import argparse
import json
import struct
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck

# The program starts near 855 with the US BIOS and stops 90 fields later; the last second is well past it.
FRAMES = 1100
RATE = 44100
WIDTH = 320
# A dot inside each of main.c's three sprites: their darkened colour keeps some green, the plane's two don't.
SPRITE_DOTS = ((64, 174), (154, 174), (244, 174))

CASES = {
	"handler": "quiet_stop",
	"main": "quiet_stop",
	"handler_picture": "quiet_picture",
	"main_picture": "quiet_picture",
	"handler_picture_fixed": "quiet_picture_fixed",
}
CONTROLS = {"stop_handler": "quiet_stop", "stop_main": "quiet_stop"}


def levels(path):
	"""The WAV's loudest sample before its last second, and in it (32-bit float stereo, chevoz's --audio)."""
	data = path.read_bytes()
	at = data.find(b"data")
	if at < 0:
		raise SystemExit(f"{path}: no data chunk")
	samples = [abs(v) for v in struct.unpack(f"<{(len(data) - at - 8) // 4}f", data[at + 8:])]
	tail = 2 * RATE
	return max(samples[:-tail], default=0.0), max(samples[-tail:], default=0.0)


def run_disc(run, build, name, out):
	folder = out / name
	folder.mkdir(parents=True, exist_ok=True)
	cue = build / "tests" / "notices_halt" / f"notices_halt_{name}.cue"
	pads = {"peripheral1": "6p", **{f"peripheral1_{c}": "pad3d" for c in range(1, 7)}}
	(folder / "input.json").write_text(json.dumps([{"frame": 700, "set": pads}]), encoding="utf-8")
	wav = folder / "audio.wav"
	wav.unlink(missing_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, folder / "frame.png", folder / "input.json", None,
		["--audio", wav])
	if code != 0:
		raise SystemExit(f"{name}: the emulator ended with {code}\n" + "\n".join(lines[-5:]) + stderr[-800:])
	_, _, rgba = framecheck.read_rgba(str(folder / "frame.png"))
	return bytes(rgba), levels(wav)


def main():
	parser = argparse.ArgumentParser(description="notice_halt with the frame half done (#1204).")
	parser.add_argument("build", type=Path)
	parser.add_argument("--control", action="store_true")
	parser.add_argument("--jobs", type=int, default=2)
	parser.add_argument("--out", type=Path)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	if run.kind != "native":
		print("notices_halt: --audio is the native emulator's: skipped")
		return 0
	cases = CONTROLS if args.control else CASES
	out = args.out or Path(tempfile.mkdtemp(prefix="notices_halt-"))
	build = args.build.resolve()
	names = sorted(set(cases) | set(cases.values()))
	with ThreadPoolExecutor(args.jobs) as pool:
		done = dict(zip(names, pool.map(lambda n: run_disc(run, build, n, out), names)))

	failed = 0
	for case, quiet in cases.items():
		frame, (before, after) = done[case]
		bad = []
		wrong = sum(1 for i in range(0, len(frame), 4) if frame[i:i + 4] != done[quiet][0][i:i + 4])
		if wrong:
			bad.append(f"{wrong} pixels aren't as {quiet}'s")
		if "picture" in case:
			gone = sum(1 for x, y in SPRITE_DOTS if frame[((y * WIDTH) + x) * 4 + 1] == 0)
			if gone:
				bad.append(f"{gone} of the sprites aren't there")
		if after != 0.0:
			bad.append(f"sound in the last second, up to {after:.4f}")
		if before == 0.0:
			bad.append("no sound before the stop")
		passed = bool(bad) if args.control else not bad
		failed += not passed
		print(f"notices_halt {case}: {'ok' if passed else 'FAILED'}{', as it must fail' if args.control and passed else ''}"
			+ (f" ({'; '.join(bad)})" if bad else ""))
	print(f"notices_halt: {'FAILED, %d' % failed if failed else 'passed'}; frames in {out}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
