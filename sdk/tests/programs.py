#!/usr/bin/env python3
"""
Name:         programs.py
Description:  A program that starts another one of its disc (#1138): the programs sample's menu and level, going from one to
              the other several times with the slave and the sound driver at work, each with its memory as the build left it,
              the message of the one before and, in the level's load, the menu's picture on screen. Its control, whose loader
              doesn't write the zeros a .PRG leaves out, must fail; and what program_exec() refuses.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

The three discs, on the native emulator:

- programs (sdk/samples/programs): the lines of ROUNDS rounds must be the ones LINES gives, in order: the first menu with no
  message, the others and every level with the round and the score of the one before; no shared word that isn't zero, though
  the slave wrote them all in every run and the other program was there since; every variable with its first value; no slot
  still keyed; the slave and the sound driver working. The frame in which the level, already running, says it has loaded must
  be the one the menu left, dot by dot, and not one colour; and the one after it draws, another. Its .PRG files must
  put together again the program's .bin.
- programs_zeros_left (sdk/tests/programs): the same program, whose program_exec() doesn't clear. The first menu is the
  BIOS's and must be right; a later start must find shared words that aren't zero.
- programs_refused: a file that isn't there, one that is no program, one damaged, a buffer too small, one the new program
  goes over, and a message and a picture for a program that never asks for its message: each its own error, with the program going
  on; then the same file with nothing wrong, which must start.

    py sdk/tests/programs.py <repository's build of the sdk> [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import struct
import sys
import tempfile
from pathlib import Path

import framecheck
from sci_out import parse_sci_out
from sci_project import until_args

ROUNDS = 3
# The most frames of a run: some 855 to the first line (#832), and each round's loads and waits.
FRAMES = 4000
SCORE_ROUND = 7
# program_file.h: the header's size and its words from offset 8.
HEADER = 48
MAGIC = b"JPRG"
ZEROS_LEAST = 8192 * 4
# program.h's errors, and newlib's ENOENT.
REFUSED = [("missing", -2), ("header", -0x320), ("crc", -0x321), ("size", -0x322), ("message", -0x324), ("picture", -0x324),
	("buffer", -0x323)]


def start_lines(who):
	"""What programs_start() prints when all is right."""
	return [f"{who}: shared words not zero 0, data 1, bss 1", f"{who}: slots keyed 0", f"{who}: slave works yes",
		f"{who}: driver works yes"]


def lines_wanted():
	"""The sample's lines from the console's start to ROUNDS levels and the menu after the last."""
	lines = ["menu: no message"] + start_lines("menu") + ["menu: loading"]
	score = 0
	for number in range(1, ROUNDS + 1):
		lines += [f"level: round {number}, score {score}, picture kept yes"] + start_lines("level")
		lines += ["level: loaded", "level: drawn"]
		score += number * SCORE_ROUND
		lines += [f"menu: round {number}, score {score}"] + start_lines("menu") + ["menu: loading"]
	return lines


def shown(run, cue, folder, until, name):
	"""The master's lines up to the frame of the wait, and that frame."""
	out, png = folder / f"{name}.txt", folder / f"{name}.png"
	code, lines, err = framecheck.run_emulator(run, cue, FRAMES, png,
		extra_args=["--sci-out", str(out)] + until_args(run, until))
	if code:
		sys.exit(f"FAIL {name}: exit {code}\n" + "\n".join(lines) + err[-2000:])
	text = bytes(b for _, cpu, _, b in parse_sci_out(out) if cpu == "master").decode("ascii", errors="replace")
	return text.splitlines(), framecheck.read_rgba(png)


class Report:
	"""PASS and FAIL lines, and whether any failed."""

	def __init__(self):
		self.ok = True

	def say(self, good, what, detail=""):
		self.ok = self.ok and good
		print(f"{'PASS' if good else 'FAIL'} {what}" + (f": {detail}" if detail and not good else ""))


def difference(got, want):
	"""The first line that isn't the wanted one."""
	for at, line in enumerate(want):
		if at >= len(got) or got[at] != line:
			return f"line {at + 1} is {got[at] if at < len(got) else 'missing'!r}, want {line!r}"
	return ""


def file_check(report, prg, binary):
	"""The .PRG's parts and zeros against the program's own binary."""
	data, whole = prg.read_bytes(), binary.read_bytes()
	size, _, _, first, zeros, second = struct.unpack(">6I", data[8:32])
	again = data[HEADER:HEADER + first] + bytes(zeros) + data[HEADER + first:]
	report.say(data[:4] == MAGIC and size == len(data) == HEADER + first + second and zeros >= ZEROS_LEAST and
		again.rstrip(b"\0") == whole.rstrip(b"\0") and len(again) - len(whole) in range(4),
		f"{prg.name} is {binary.name} without {zeros} bytes of zeros", f"{first} + {zeros} + {second}")


def main():
	parser = argparse.ArgumentParser(description="Several programs on a disc (#1138).")
	parser.add_argument("build", type=Path, help="the repository's build of the sdk")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run}")
	report = Report()
	sample, tests = args.build / "samples/programs", args.build / "tests/programs"

	file_check(report, sample / "programs.programs/MENU.PRG", sample / "programs.bin")
	file_check(report, sample / "programs.programs/LEVEL.PRG", sample / "level.bin")

	with tempfile.TemporaryDirectory() as folder:
		folder = Path(folder)
		cue, want = sample / "programs.cue", lines_wanted()
		got, _ = shown(run, cue, folder, want[-6], "programs")
		wrong = difference(got, want[:-5])
		report.say(not wrong, f"the menu and the level, {ROUNDS} rounds", wrong)
		_, left = shown(run, cue, folder, "menu: loading", "menu")
		_, kept = shown(run, cue, folder, "level: loaded", "loaded")
		_, drawn = shown(run, cue, folder, "level: drawn", "drawn")
		colours = {bytes(left[2][at:at + 4]) for at in range(0, len(left[2]), 4)}
		report.say(kept == left and len(colours) > 1, "the menu's picture while the level loads",
			f"{sum(a != b for a, b in zip(kept[2], left[2]))} bytes differ, {len(colours)} colours")
		report.say(drawn != left, "the level's own picture after")

		got, _ = shown(run, tests / "programs_zeros_left.cue", folder, want[-6], "zeros_left")
		dirty = [line for line in got if "shared words not zero" in line and "not zero 0," not in line]
		report.say(difference(got, want[:2]) == "" and bool(dirty), "the control, whose loader leaves the zeros out, is wrong",
			"\n".join(got[:20]))

		got, _ = shown(run, tests / "programs_refused.cue", folder, "quiet: started", "refused")
		wrong = difference(got, [f"refused: {what} {error}" for what, error in REFUSED] + ["quiet: started"])
		report.say(not wrong, "what is refused, and then the same file", wrong)
	return 0 if report.ok else 1


if __name__ == "__main__":
	sys.exit(main())
