#!/usr/bin/env python3
"""
Name:         saroo_ram.py
Description:  The discs of the SAROO's 8 MB of RAM (sdk/tests/saroo_ram, #1062) on the native emulator, which has no
              SAROO: the console's disc must say NOT THERE with a 4 MB RAM cartridge, a 1 MB one and none, with its
              control right wherever there is a cartridge; saroo_ram_known, all its steps over the 4 MB cartridge, must
              end in PASS; and saroo_ram_known_plant, the same with a wrong word put in what it tests, in FAIL with that
              word's address and its owner's. What only the console can say is in sdk/README.md's run sheet.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/saroo_ram.py <build/sdk/tests/saroo_ram> [--config <emulator.ini>] [--keep <folder>]
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

import framecheck

DONE = "probe: done"
# Past the longest disc's end; the runs stop on DONE (--sci-until).
FRAMES = 8000

# What the disc says of a console with no SAROO, whatever cartridge it has: no ID and none of the calls' answers.
ABSENT = (r"SAROO ID [0-9A-F]{4} no, control ", r"saroo_ram: not there, 0 KB at 00000000$")
NOT_THERE = r"NOT THERE: no SAROO in the slot$"
HEAP = r"heap: SAROO's no, 6 MB block no: ok$"
CAUGHT = r"a wrong word put at [0-9A-F]{8}: found$"

# The back screen's colour with each verdict, 5 bits a channel (console_probes/probe.h and the disc's BACK_ABSENT).
BACKS = {"PASS": (0, 8, 0), "FAIL": (12, 0, 0), "NOT THERE": (5, 5, 5)}
# dbgio's text. It never reaches the page's last line, whose last dot is the back screen's.
TEXT_COLOUR = (31, 31, 0)

# saroo_ram_known's halves of the cartridge at 22400000H (dram-cart.h), and the planted word: the middle of the upper
# one, holding its first address's value.
PLANTED, PLANTED_OWNER = "22700000", "22600000"

# Per run: the disc, the cartridge, the rows it must have in their order, its verdict last, and those it must not.
RUNS = (
	("saroo_ram", "ram-4m", (*ABSENT, r"control, known 4096 KB: wrong 0$", CAUGHT, HEAP, NOT_THERE), (r"8M", r"1st:")),
	("saroo_ram", "ram-1m", (*ABSENT, r"control, known 1024 KB: wrong 0$", CAUGHT, HEAP, NOT_THERE), (r"8M", r"1st:")),
	("saroo_ram", "none", (*ABSENT, r"control: no RAM cartridge", HEAP, NOT_THERE), (r"8M", r"1st:")),
	("saroo_ram_known", "ram-4m", (*ABSENT, r"control, known 2048 KB: wrong 0$", CAUGHT,
		r"8M idle: wrong 0 inverse 0$", r" the 4M after it: wrong 0$", r" own: changed 0 ours 0 ",
		r"write a long: 4M \d+\.\d\d 8M \d+\.\d\d$", r"read  a long: 4M \d+\.\d\d 8M \d+\.\d\d$",
		r"8M, the CD reading: wrong 0$", r"held \d+ s", r" wrong 0$", r" the 4M after it: wrong 0$",
		r" own: changed 0 ours 0 ", r"slave: [1-9]\d* reads, 4M wrong 0$", r" CD: other data 0, error 0$", HEAP,
		r"PASS$"), (r"1st:",)),
	("saroo_ram_known_plant", "ram-4m", (CAUGHT, r"8M idle: wrong 1 inverse 0$", r"8M, the CD reading: wrong 0$",
		r"1st: 8M A at %s$" % PLANTED, r" then [0-9A-F]{8}, it is %s's$" % PLANTED_OWNER, r"FAIL$"), (r"PASS",)),
)


def rows_read(run, cue, cartridge, folder):
	"""The rows a disc sent through the SCI up to DONE. Raises ValueError when it doesn't get there."""
	folder.mkdir(parents=True, exist_ok=True)
	out = folder / "sci.txt"
	out.unlink(missing_ok=True)
	code, lines, _ = framecheck.run_emulator(run, cue, FRAMES, folder / "frame.png",
		extra_args=["--cart", cartridge, "--sci-out", str(out), "--sci-until", DONE])
	if code != 0 or not out.is_file():
		raise ValueError("emulator exit %d: %s" % (code, lines[-1] if lines else "no output"))
	words = [line.split() for line in out.read_text(encoding="ascii").splitlines()]
	text = bytes(int(w[3], 16) for w in words if len(w) == 4 and w[1] == "master")
	rows = text.decode("ascii", "replace").replace("\r", "").split("\n")
	if DONE not in rows:
		raise ValueError("the disc never got to its end: %s" % (rows[-3:],))
	return rows[:rows.index(DONE)]


def problems_find(rows, wanted, unwanted):
	"""The rows a run lacks, in their order, the ones it shouldn't have, and a verdict that isn't the last row."""
	problems = []
	at = 0
	for pattern in wanted:
		found = next((i for i in range(at, len(rows)) if re.match(pattern, rows[i])), None)
		if found is None:
			problems.append("no row like %r after row %d" % (pattern, at))
		else:
			at = found + 1
	problems += ["a row like %r" % p for p in unwanted if any(re.match(p, row) for row in rows)]
	if rows and not re.match(wanted[-1], rows[-1]):
		problems.append("it ends in %r" % rows[-1])
	return problems


def screen_problems(png, verdict):
	"""What the photo would lack: the verdict's back colour in the corner no text reaches, and the text."""
	w, h, rgba = framecheck.read_rgba(png)
	dots = [tuple(c >> 3 for c in rgba[i:i + 3]) for i in range(0, w * h * 4, 4)]
	back = next(colour for name, colour in BACKS.items() if verdict.startswith(name))
	problems = []
	if dots[-1] != back:
		problems.append("the back screen is %s, not %s" % (dots[-1], back))
	if TEXT_COLOUR not in dots:
		problems.append("the screen shows no text")
	return problems


def main():
	parser = argparse.ArgumentParser(description="The SAROO's 8 MB of RAM on the native emulator, which has none.")
	parser.add_argument("build", help="the folder with the discs (build/sdk/tests/saroo_ram)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep what the runs write")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"saroo_ram: {e}")
		return 2
	if run.kind != "native":
		print("saroo_ram: --cart and --sci-out are the native emulator's (chevoz_headless)")
		return 2
	print(f"emulator: {run}")

	failures = 0
	with tempfile.TemporaryDirectory(prefix="saroo-ram-") as temporary:
		folder = Path(args.keep).resolve() if args.keep else Path(temporary)
		for disc, cartridge, wanted, unwanted in RUNS:
			name = f"{disc}, --cart {cartridge}"
			out = folder / f"{disc}-{cartridge}"
			try:
				rows = rows_read(run, Path(args.build).resolve() / f"{disc}.cue", cartridge, out)
				problems = problems_find(rows, wanted, unwanted) or screen_problems(out / "frame.png", rows[-1])
			except (ValueError, OSError) as e:
				rows, problems = [], [str(e)]
			print(f"\n{name}:")
			for row in rows:
				print("  " + row)
			for problem in problems:
				print(f"FAIL {name}: {problem}")
			failures += bool(problems)
	print("\nsaroo_ram: %s" % ("%d of %d runs failed" % (failures, len(RUNS)) if failures else "%d runs ok" % len(RUNS)))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
