#!/usr/bin/env python3
"""
Name:         console_probes.py
Description:  The console probes (sdk/tests/console_probes) on the native emulator: each disc must reach its end with
              its controls right and print the rows a photo of the console's screen will show, and its _control disc,
              the same one with its reading spoiled, must not pass. What the native answers in each row is printed,
              to have beside the console's: it is a reading, not what the console must give.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/console_probes.py <build/sdk/tests/console_probes> [<probe>...] [--config <emulator.ini>] [--keep <folder>]

A probe's rows are its text screen's, which it sends through the SCI as well (probe.h). PROBES has, for each, the
rows its answer needs (a pattern each) and what a control row must say. The control disc fails when one of those
patterns has no row, or the disc says its controls are bad.
"""

import argparse
import concurrent.futures
import re
import sys
import tempfile
from pathlib import Path

import framecheck

DONE = "probe: done"
# Past every probe's end; the runs stop on DONE (--sci-until), so a probe costs its own length.
FRAMES = 6000
WORKERS = 2

# Per probe: its issue, and the patterns that must have a row on its disc.
PROBES = {
	"dma_vdp2": ("#808", (r"vram 64B end ok 16 bad 0 ", r"vram 8KB ", r"cram 64B ", r"cram 1KB ", r"regs 12B ")),
	"dma_vblank": ("#814", tuple(r"level %d blank at \d+" % level for level in range(3))
		+ (r" ist -?\d+ dma \d+ to \d+ end -?\d+", r"control: dma -1 end -1 copied 0$")),
	"list_clear": ("#844", (r"none +\d+ +\d+ over none 0", r"cover +\d+ +\d+ over none [1-9]",
		r"full +\d+ +\d+ over none [1-9]", r"the V blank \d+")),
	"srca_align": ("#965", tuple(r"%s +%s +0( +\d+){3}$" % (mode, kind) for mode in ("4bank", "4lut", "8bank", "16rgb")
		for kind in ("nrm", "scl"))),
	"hires_clear": ("#589", (r"320x224 clear left +0 +\d+$", r"704x480 clear left ", r"8bit field 0  left ",
		r"8bit field 1  left ", r"704x480 none  left 131072 ")),
	"zone_cost": ("#712", (r"master alone: a write \d+\.\d\d, a zone \d+\.\d\d$", r"slave alone: a write ",
		r"master, both: a write ", r"slave, both: a write ")),
	"blocking_read": ("#915", (r"first  ok \d+ ms, blanks [1-9]", r"second ok \d+ ms, blanks [1-9]\d* of ",
		r"masked ok \d+ ms, blanks 0 of ", r"fread  ok \d+ ms, blanks [1-9]")),
}

# boot_size's discs (#915): the program's KB and the frame its first line goes out in on the native. #910 measured
# 849 up to 604 KB, and 861, 881 and 901 for 706, 808 and 911 KB, with 29c9953e.
BOOTS = {"113": 849, "399": 849, "604": 849, "706": 861, "808": 881, "911": 901}
# Its control has the smallest program under the biggest one's name.
BOOT_CONTROL = "911"
# What the sizes' own order is told by: two of the steps between the big ones are 20 frames. saturn-chevoz fb2acf6d
# starts every program 7 frames later than 29c9953e (#1017), and that is not this probe's to tell.
BOOT_TOLERANCE = 8


def rows_read(run, cue, folder):
	"""The rows a disc sent through the SCI up to DONE, and the frame of the first character. Raises ValueError when it
	doesn't get there."""
	folder.mkdir(parents=True, exist_ok=True)
	out = folder / "sci.txt"
	out.unlink(missing_ok=True)
	code, lines, _ = framecheck.run_emulator(run, cue, FRAMES, folder / "frame.png",
		extra_args=["--sci-out", str(out), "--sci-until", DONE])
	if code != 0 or not out.is_file():
		raise ValueError("emulator exit %d: %s" % (code, lines[-1] if lines else "no output"))
	text = bytearray()
	first = None
	for line in out.read_text(encoding="ascii").splitlines():
		words = line.split()
		if len(words) == 4 and words[1] == "master":
			text.append(int(words[3], 16))
			first = int(words[0]) if first is None else first
	rows = text.decode("ascii", "replace").replace("\r", "").split("\n")
	if DONE not in rows:
		raise ValueError("the disc never got to its end: %s" % (rows[-3:],))
	return rows[:rows.index(DONE)], first


def problems_find(rows, patterns):
	"""What a disc's rows lack: a pattern with no row, or controls the disc itself calls bad."""
	problems = [f"no row like {p}" for p in patterns if not any(re.match(p, row) for row in rows)]
	if "controls ok" not in rows:
		problems.append("the disc says its controls are bad")
	return problems


def probe_run(run, build, folder, name):
	"""Both discs of a probe. Returns (its rows, its failures)."""
	issue, patterns = PROBES[name]
	failures = []
	rows = []
	try:
		rows, _ = rows_read(run, build / f"{name}.cue", folder / name)
		failures += problems_find(rows, patterns)
		spoiled, _ = rows_read(run, build / f"{name}_control.cue", folder / f"{name}_control")
		if not problems_find(spoiled, patterns):
			failures.append("its control disc passes: the check can't tell")
	except (ValueError, OSError) as e:
		failures.append(str(e))
	return rows, [f"{name} ({issue}): {f}" for f in failures]


def boots_run(run, build, folder):
	"""boot_size's discs: the frame main() starts in for each size. Returns (rows, failures)."""
	def start(name):
		return rows_read(run, build / f"boot_size_{name}.cue", folder / f"boot_size_{name}")[1]

	rows, failures = [], []
	try:
		for name, want in BOOTS.items():
			frame = start(name)
			rows.append("a program of %s KB: main() at frame %d" % (name, frame))
			if abs(frame - want) > BOOT_TOLERANCE:
				failures.append("%s KB starts at frame %d, not about %d" % (name, frame, want))
		frame = start(BOOT_CONTROL + "_control")
		if abs(frame - BOOTS[BOOT_CONTROL]) <= BOOT_TOLERANCE:
			failures.append("the control, a small program, starts as late as %s KB: frame %d" % (BOOT_CONTROL, frame))
	except (ValueError, OSError) as e:
		failures.append(str(e))
	return rows, [f"boot_size (#915): {f}" for f in failures]


def main():
	parser = argparse.ArgumentParser(description="The console probes on the native emulator.")
	parser.add_argument("build", help="the folder with the discs (build/sdk/tests/console_probes)")
	parser.add_argument("probes", nargs="*", metavar="probe", help="which ones (default: all): " + ", ".join([*PROBES, "boot_size"]))
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep what the runs write")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	unknown = [p for p in args.probes if p not in PROBES and p != "boot_size"]
	if unknown:
		parser.error("no such probe: " + ", ".join(unknown))
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"console_probes: {e}")
		return 2
	if run.kind != "native":
		print("console_probes: --sci-out is the native emulator's (chevoz_headless)")
		return 2
	print(f"emulator: {run}")

	names = args.probes or [*PROBES, "boot_size"]
	failures = []
	with tempfile.TemporaryDirectory(prefix="console-probes-") as temporary:
		folder = Path(args.keep).resolve() if args.keep else Path(temporary)
		with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
			build = Path(args.build).resolve()
			results = pool.map(lambda n: boots_run(run, build, folder) if n == "boot_size" else
				probe_run(run, build, folder, n), names)
			for name, (rows, failed) in zip(names, results):
				print(f"\n{name}, the native's rows:")
				for row in rows:
					print("  " + row)
				failures += failed
	print()
	for failure in failures:
		print("FAIL " + failure)
	print("console_probes: %s" % ("%d failures" % len(failures) if failures else "%d probes ok" % len(names)))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
