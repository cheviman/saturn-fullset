#!/usr/bin/env python3
"""
Name:         sgl_dma.py
Description:  slDMACopy and DMA_ScuMemCopy against spec/sgl/records/dma_purge.txt, what of the cache still reads old
              after each copy (#938, #981), and dma_count.txt, how many bytes slDMACopy writes (#1042): builds
              sdk/tests/sgl_dma against a reference build of the sdk, runs its disc on the native emulator with
              --sci-out and compares its numbers with the records'
Version:      0.2.0
Created:      22-12-2026
Modified:     25-12-2026 (0.2.0: the two records whole, #981 and #1042)
Author:       Sebastian Toyos

The records were taken with Sega's SGL; the program does what their headers say it did, in their order, and prints the
same numbers. Every line of both is compared:
- dma_count.txt: every count from 0 to 100 to work RAM, on a 32-byte boundary and 4 bytes after one, and every even one
  to color RAM: the count of bytes written, with the record's two exceptions (a copied byte equal to the fill).
- dma_purge.txt: the numbers must be equal, but where they hang on where the program's own code sits in the cache and
  on how far a DMA has got when the CPU looks, which are this program's and not SGL's:
  - a part whose copy purges nothing: up to PUSHED_OUT longwords fewer may read old (the record's own has 8 fewer from
    1024 bytes up), and in the record's two copies by a loop, from LOOP_PUSHES bytes on, which lines the loop itself
    pushed out isn't compared, only that some are left;
  - DMA_ScuMemCopy's memory at its return: some of it old where the record has some, none where it has none, which says
    that the call doesn't wait for the transfer's end.

The controls, each with only its own checks failing:
- --control nopurge: slDMACopy's copies by Janus's call, which purges nothing;
- --control rounded: slDMACopy's count rounded down to a multiple of 4, as libsgl's was until #1042;
- --control scupurge: a purge after DMA_ScuMemCopy, as libsgl's was until #981.

    py sdk/tests/sgl_dma.py <repository's build of the sdk> [--control nopurge|rounded|scupurge] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

RECORDS = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records"
# The program starts near frame 855 and prints 4 KB at 9600 bit/s; the run stops at its last line.
FRAMES = 2400
# The two parts of dma_purge.txt with a second witness's two numbers before the others; the rest have these.
NUMBERS = ("bytes", "cached", "cached after", "cached witness", "memory", "cache", "witness", "end memory", "end cache",
	"end witness", "end after")
SECOND = ("second witness", "second witness after slDMAWait")
# The longwords the program's own code may push out of the cache in a copy that purges nothing: 8 lines.
PUSHED_OUT = 32
# The size from which the record's loops push lines out by themselves (its headers).
LOOP_PUSHES = 8192
DMAC, SCU, REFUSED, LOOP, PURGED = "slDMACopy", "DMA_ScuMemCopy", "DMA_ScuMemCopy refused", "loop", "loop and purge"
# dma_purge.txt's parts in order, by what each copies with.
PARTS = (DMAC, DMAC, SCU, SCU, REFUSED, LOOP, LOOP, PURGED)
# What each control's failures must be: a check's first word, and the copies it is of.
CONTROLS = {"nopurge": ("purge", (DMAC,)), "rounded": ("count", (None,)), "scupurge": ("purge", (SCU, REFUSED))}


def purge_record():
	"""dma_purge.txt's parts: a list of lines each, a line its numbers in the order they are written."""
	parts = []
	for line in (RECORDS / "dma_purge.txt").read_text(encoding="utf-8").splitlines():
		if line.startswith("## "):
			parts.append([])
		elif parts and not line.startswith("#"):
			parts[-1].append([int(n) for n in re.findall(r"\d+", line)])
	return parts


def count_record():
	"""dma_count.txt's lines: for each, the bytes written by each count, in the counts' order."""
	out = []
	for line in (RECORDS / "dma_count.txt").read_text(encoding="utf-8").splitlines():
		m = re.search(r": every (even )?count from (\d+) to (\d+) -> the count itself(?:, but (\d+) -> (\d+))?", line)
		if m is None or line.startswith("#"):
			continue
		counts = range(int(m.group(2)), int(m.group(3)) + 1, 2 if m.group(1) else 1)
		out.append([int(m.group(5)) if m.group(4) and n == int(m.group(4)) else n for n in counts])
	return out


def purge_differs(kind, want, got):
	"""The names of the numbers of a line that aren't the record's."""
	names = (SECOND if len(want) > len(NUMBERS) else ()) + NUMBERS
	if len(got) != len(want):
		return ["the line"]
	size = want[len(names) - len(NUMBERS)]
	wrong = []
	for name, w, g in zip(names, want, got):
		same = w == g
		cached = name in ("cache", "witness", "end cache", "end witness", "end after")
		if kind == LOOP and size >= LOOP_PUSHES and cached:
			same = g > 0 or name != "cache"
		elif kind in (SCU, REFUSED, LOOP) and cached and w > 0:
			same = w - PUSHED_OUT <= g <= w + PUSHED_OUT
		elif kind == SCU and name == "memory":
			same = (g > 0) == (w > 0)
		if not same:
			wrong.append(f"{name} {g}, not {w}")
	return wrong


def check(lines):
	"""[(check, its kind, how many comparisons, the ones that fail)]."""
	out = []
	got = {}
	for line in lines:
		m = re.match(r"(count|purge) (\d+): (.*)$", line)
		if m:
			got.setdefault((m.group(1), int(m.group(2))), []).append(m.group(3))
	for i, want in enumerate(count_record()):
		text = got.get(("count", i), [""])[0]
		have = [int(text[j:j + 2], 16) for j in range(0, len(text), 2)]
		wrong = [f"count {j * (2 if i == 2 else 1)}: {h} bytes, not {w}" for j, (w, h) in enumerate(zip(want, have)) if w != h]
		if len(have) != len(want):
			wrong.append(f"{len(have)} counts, not {len(want)}")
		out.append((f"count {i}", None, len(want), wrong))
	for i, (kind, want) in enumerate(zip(PARTS, purge_record())):
		have = [[int(n) for n in line.split()] for line in got.get(("purge", i), [])]
		wrong = [f"line {j}: {', '.join(d)}" for j, (w, h) in enumerate(zip(want, have)) for d in [purge_differs(kind, w, h)] if d]
		if len(have) != len(want):
			wrong.append(f"{len(have)} lines, not {len(want)}")
		out.append((f"purge {i}", kind, len(want), wrong))
	out.append(("end", None, 1, [] if "end" in lines else ["the program's last line didn't come"]))
	return out


def main():
	parser = argparse.ArgumentParser(description="slDMACopy and DMA_ScuMemCopy against their records (#938, #981, #1042).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", choices=sorted(CONTROLS), help="a wrong copy, whose own checks must fail")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if len(count_record()) != 3 or len(purge_record()) != len(PARTS):
		print("sgl_dma: the records no longer have the parts main.c replays")
		return 1
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_dma: {e}")
		return 2
	if run.kind != "native":
		print("sgl_dma: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-dma-")
		sci_project.build(entries, sdk / "tests" / "sgl_dma", base, [f"-DSGL_DMA_CONTROL={(args.control or '').upper()}"])
		lines = sci_project.run_disc(run, base, "sgl_dma", FRAMES, until="end")
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	results = check(lines)
	for name, kind, count, wrong in results:
		print(f"{'FAIL' if wrong else 'ok  '} {name}{f' ({kind})' if kind else ''}: {count - len(wrong)} of {count}")
		for line in wrong[:4]:
			print(f"     {line}")
	if args.control is None:
		if any(wrong for _n, _k, _c, wrong in results):
			return 1
		print("PASS sgl_dma: both records, line by line")
		return 0
	# The control's own checks fail, every one of them, and nothing else does.
	word, copies = CONTROLS[args.control]
	bad = [name for name, kind, _c, wrong in results if bool(wrong) != (name.startswith(word) and kind in copies)]
	print(f"FAIL the control: {', '.join(bad)} came out the other way" if bad else
		f"control {args.control}: its own checks fail and the others pass")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
