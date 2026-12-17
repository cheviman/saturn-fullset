"""
Name:         rgb1555_rgb888.py
Description:  gamemath's 5-bit to 8-bit colour widening test (#44) on the native emulator: builds
              sdk/tests/rgb1555_rgb888 from a reference build of the sdk, runs the disc with --sci-out, and checks
              that RGB1555_RGB888 and rgb1555_rgb888_conv widened every 5-bit value of each channel to
              x << 3 | x >> 2 (0 to 0, 1 to 8, 16 to 132, 31 to 255), with the cc bit 0.
Version:      0.1.1
Created:      13-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              13-12-2026
Author:       Sebastian Toyos

The rule is the one Sebas chose (13-12-2026): the channel's top 3 bits go under it, so 0 stays 0, 31 gives 255
and the 32 values spread over 0 to 255 evenly. The reference is that formula, worked out here, not what the
program printed. Its control: libyaul's rule, x << 3 | (x & 7) (1 to 9, 16 to 128), fails it at 28 of the 32
values of each channel; check() is run on that rule's output before the program's, and must fail it.

Why on the emulator: the macro and the function are compiled by the SH-2's GCC into the bit-fields of
rgb888_t, whose layout (the cc bit on top, then blue, green and red) is the big-endian one a PC build would not
give.

    py sdk/tests/rgb1555_rgb888.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855; the 32 lines, about 1 KB at the SCI's 9600
# bit/s, take about a second more.
FRAMES = 1680
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"

CHANNEL_VALUES = 32
BLUE_STEP = 7

# rgb888_t's raw word (rgb888.h): the cc bit is bit 31, blue bits 16 to 23, green 8 to 15, red 0 to 7.
CC_BIT = 1 << 31
BLUE_SHIFT = 16
GREEN_SHIFT = 8
RED_SHIFT = 0
BYTE = 0xFF


def widen(x):
	"""The rule under test: the 5-bit value shifted up 3, its top 3 bits under it."""
	return (x << 3) | (x >> 2)


def widen_libyaul(x):
	"""The control: libyaul's rule, the value's own low 3 bits under it."""
	return (x << 3) | (x & 7)


def channels(v):
	"""Line v's 5-bit red, green and blue (main.c)."""
	return v, (CHANNEL_VALUES - 1) - v, (v * BLUE_STEP) % CHANNEL_VALUES


def raw888(rule, v):
	"""The raw word a right widening gives for line v by rule, cc 0."""
	r, g, b = channels(v)
	return (rule(b) << BLUE_SHIFT) | (rule(g) << GREEN_SHIFT) | (rule(r) << RED_SHIFT)


def describe(word):
	return (f"r {(word >> RED_SHIFT) & BYTE} g {(word >> GREEN_SHIFT) & BYTE} b {(word >> BLUE_SHIFT) & BYTE}"
		f"{' cc' if word & CC_BIT else ''}")


def check(text):
	"""A list of what is wrong with the program's lines against widen(); empty when all 32 lines are right."""
	lines = {}
	for line in text.splitlines():
		fields = line.split(" ")
		if len(fields) == 4 and fields[0].isdigit():
			lines[int(fields[0])] = fields[1:]

	problems = []
	for v in range(CHANNEL_VALUES):
		if v not in lines:
			problems.append(f"line {v} missing from the program's output")
			continue
		try:
			raw1555, by_macro, by_conv = (int(f, 16) for f in lines[v])
		except ValueError:
			problems.append(f"line {v}: not hex: {lines[v]}")
			continue
		r, g, b = channels(v)
		# The 1555 word the program built: a wrong one means the input, not the widening, is off.
		if raw1555 != (1 << 15) | (b << 10) | (g << 5) | r:
			problems.append(f"line {v}: the 1555 colour is {raw1555:04X}, not r {r} g {g} b {b} with the MSB")
			continue
		want = raw888(widen, v)
		for name, got in (("RGB1555_RGB888", by_macro), ("rgb1555_rgb888_conv", by_conv)):
			if got != want:
				problems.append(f"line {v} {name}: {describe(got)} where r {r} g {g} b {b} widen to {describe(want)}")
	return problems


def control():
	"""The check must fail libyaul's rule and pass the formula's own output: (ok, what it found)."""
	def text(rule):
		out = []
		for v in range(CHANNEL_VALUES):
			r, g, b = channels(v)
			raw1555 = (1 << 15) | (b << 10) | (g << 5) | r
			out.append(f"{v} {raw1555:04X} {raw888(rule, v):08X} {raw888(rule, v):08X}")
		return "\n".join(out + [LAST_LINE])

	bad = check(text(widen_libyaul))
	good = check(text(widen))
	differ = sum(widen(x) != widen_libyaul(x) for x in range(CHANNEL_VALUES))
	return bool(bad) and not good, (f"libyaul's rule differs at {differ} of {CHANNEL_VALUES} values and fails "
		f"{len(bad)} checks; the formula's own output fails {len(good)}")


def main():
	parser = argparse.ArgumentParser(description="gamemath's 5-bit to 8-bit colour widening test (#44) on the "
		"native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("rgb1555_rgb888.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	ok, said = control()
	print(f"control: {said}")
	if not ok:
		print("FAIL the control: the check does not tell the two rules apart")
		return 1

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"rgb1555_rgb888.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("rgb1555_rgb888.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as "
			"it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-rgb1555_rgb888-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		if args.discs:
			dirs = Path(args.discs).resolve()
		else:
			build = Path(args.reference).resolve()
			cache = build / "CMakeCache.txt"
			if not cache.is_file():
				print(f"not found: {cache}")
				return 1
			entries = read_cache(cache)

			for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
				if not entries.get(name):
					print(f"FAIL: {name} not in CMakeCache.txt")
					return 1
			sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
			project = Path(__file__).resolve().parent / "rgb1555_rgb888"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")
			# The reference tree's Janus, built once per tree, unless these options change it (#622).
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1
			dirs = base / "build"

		cue = dirs / "rgb1555_rgb888.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "rgb1555_rgb888-sci-out.txt"
		cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
			*sci_project.until_args(run, LAST_LINE)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode != 0:
			print(f"FAIL: exit {r.returncode}\n{r.stderr[-2000:]}")
			return 1
		if not out_file.is_file():
			print(f"FAIL: {out_file} was not written")
			return 1

		try:
			lines = parse_sci_out(out_file)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1

		text = bytes(byte for (_frame, cpu, _cycle, byte) in lines if cpu == "master").decode("ascii", errors="replace")
		if LAST_LINE not in text.splitlines():
			print(f"FAIL the program did not reach its end\n{text[-200:]}")
			return 1

		problems = check(text)
		for p in problems:
			print(f"FAIL {p}")
		if problems:
			print(f"FAIL {len(problems)} wrong of {2 * CHANNEL_VALUES} results ({CHANNEL_VALUES} lines, two each)")
			return 1
		print(f"ok   {CHANNEL_VALUES} lines: every 5-bit value of each channel, by the macro and by the function")
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
