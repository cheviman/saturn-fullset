#!/usr/bin/env python3
"""
Name:         sci_out.py
Description:  The SCI test (#149) on the native emulator: runs the two discs (the test and the control)
              with --sci-out and checks the characters the SCI sent: the master sends TEXT at 9600 and then
              at 600 bit/s, the slave sends SLAVE_TEXT at 9600, and the control sends nothing.
Version:      0.2.0
Created:      22-11-2026
Modified:     27-12-2026 (0.2.0: the log's rate at 320 and 352 dots, #1079), 16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #149): the SH-2's SCI is the hardware, and the emulator's --sci-out file is
the only record of what left TxD: one line per character, with the frame, the CPU, the cycle and the byte.
The first draft of this script was the local worker's, reviewed.
The expected values come from the SH7604 manual's formulas and tables, not from the emulator, so a pass says
the emulator's SCI matches the hardware's timing. The control disc runs the same program with TE never set:
TDRE stays at 1 (SH7604 manual, 13.2.6, TE) and nothing may leave TxD, so its file must be empty.

The third disc, sci_rate, is the SDK's log (#1079): each character's cycles against the clock of the mode the line was
sent in must be within 1.5% of 9600 bit/s, on both CPUs, and the lines on the wire while the clock changes must come whole.
The control of that is the N of the other clock: it must be out of the same limit at 320 dots.

The discs are either built from sdk/tests/sci (the reference build of the sdk gives the toolchain and the
settings, as m68k_counter.py does) or taken from --discs. The emulator is the native one (chevoz_headless),
as --sci-out is its option; htmlsaturn has no such option and stays as it is.

    py sdk/tests/sci_out.py [reference] [--discs DIR] [--emulator native|htmlsaturn|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]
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


# The program starts near frame 855 and the 600 bit/s burst ends about 15 frames later (measured 22-11-2026 with
# the ODE, whose program started near 664: its last character at frame 678).
FRAMES = 1180

DISCS = ("sci_out.cue", "sci_out_control.cue", "sci_rate.cue")

# The expected values, from the SH7604 hardware manual, never from the emulator.
# Asynchronous mode: cycles per bit is f/B, from the BRR formula N = f / (256 x 2^(2n-1) x B) x 10^6 - 1,
# section 13.2.8, p. 349.
def cycles_per_char(n, brr, bits):
	return 128 * (4 ** n) * (brr + 1) * bits

# 1 start + 8 data + 1 stop, table 13.11, p. 355.
BITS_8N1 = 10

# These must match main.c.
TEXT = b"SCI #149 ok\r\n"
SLAVE_TEXT = b"slave\r\n"
RATE_9600 = (0, 22)	# table 13.3's 28.7 MHz column, p. 348
RATE_600 = (1, 92)	# the same column

# sci_rate's lines (rate.c): what each CPU sends, with the clock its characters are timed by; None is a line the clock
# changed under. The clocks are NTSC's, by the width (cpu/frt.h, #189's measurement).
CLOCK_320, CLOCK_352 = 26874100, 28636400
LOG_RATE = 9600
LOG_RATE_ERROR = 0.015
RATE_LINES = {
	"master": [("error: master at 320 dots\n", CLOCK_320), ("error: over the change to 352 %s\n" % ("." * 40), None),
		("error: master at 352 dots\n", CLOCK_352), ("error: over the change to 320 %s\n" % ("." * 40), None),
		("error: master at 320 again\n", CLOCK_320), ("error: end\n", CLOCK_320)],
	"slave": [("error: slave at 320 dots\n", CLOCK_320), ("error: slave at 352 dots\n", CLOCK_352),
		("error: slave at 320 again\n", CLOCK_320)],
}

assert cycles_per_char(0, 22, BITS_8N1) == 29440
assert cycles_per_char(1, 92, BITS_8N1) == 476160


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def parse_sci_out(path):
	"""The lines of a --sci-out file as (frame, cpu, cycle, byte); raises ValueError on a bad line."""
	lines = []
	for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
		if not line:
			continue
		parts = line.split(" ")
		if len(parts) != 4:
			raise ValueError(f"{path.name}: bad line: {line!r}")
		try:
			frame = int(parts[0])
			cpu = parts[1]
			cycle = int(parts[2])
			byte = int(parts[3], 16)
		except ValueError:
			raise ValueError(f"{path.name}: bad line: {line!r}")
		if cpu not in ("master", "slave"):
			raise ValueError(f"{path.name}: bad cpu {cpu!r}: {line!r}")
		lines.append((frame, cpu, cycle, byte))
	return lines


def check_master(lines):
	"""The master's lines: bytes, timing, and the rate change between the two texts. True when one failed."""
	master = [(f, c, b) for (f, cpu, c, b) in lines if cpu == "master"]
	if not master:
		print("FAIL master: no master lines")
		return True

	# 1. bytes
	bytes_master = bytes(b for (_, _, b) in master)
	if bytes_master != TEXT + TEXT:
		print(f"FAIL master: bytes: expected {TEXT + TEXT!r}, got {bytes_master!r}")
		return True
	print("ok master: bytes")

	# 2. frames never decrease, cycles strictly increase
	for i in range(1, len(master)):
		if master[i][0] < master[i - 1][0]:
			print(f"FAIL master: frame decreased at index {i}: {master[i - 1][0]} to {master[i][0]}")
			return True
		if master[i][1] <= master[i - 1][1]:
			print(f"FAIL master: cycle not increasing at index {i}: {master[i - 1][1]} to {master[i][1]}")
			return True
	print("ok master: frames and cycles")

	# 3. timing
	C9600 = cycles_per_char(*RATE_9600, BITS_8N1)
	C600 = cycles_per_char(*RATE_600, BITS_8N1)
	len_text = len(TEXT)
	cycles = [c for (_, c, _) in master]

	# first TEXT
	for i in range(1, len_text):
		diff = cycles[i] - cycles[i - 1]
		if diff != C9600:
			print(f"FAIL master: first TEXT, char {i}: expected diff {C9600}, got {diff} (cycles {cycles[i - 1]} to {cycles[i]})")
			return True
	print("ok master: first TEXT timing")

	# last of first TEXT to first of second TEXT
	diff_change = cycles[len_text] - cycles[len_text - 1]
	if diff_change < C600:
		print(f"FAIL master: rate change: expected diff >= {C600}, got {diff_change} (cycles {cycles[len_text - 1]} to {cycles[len_text]})")
		return True
	print("ok master: rate change")

	# second TEXT
	for i in range(len_text + 1, 2 * len_text):
		diff = cycles[i] - cycles[i - 1]
		if diff != C600:
			print(f"FAIL master: second TEXT, char {i - len_text}: expected diff {C600}, got {diff} (cycles {cycles[i - 1]} to {cycles[i]})")
			return True
	print("ok master: second TEXT timing")

	return False


def check_slave(lines):
	"""The slave's lines: bytes and timing. True when one failed."""
	slave = [(f, c, b) for (f, cpu, c, b) in lines if cpu == "slave"]
	if not slave:
		print("FAIL slave: no slave lines")
		return True

	# 1. bytes
	bytes_slave = bytes(b for (_, _, b) in slave)
	if bytes_slave != SLAVE_TEXT:
		print(f"FAIL slave: bytes: expected {SLAVE_TEXT!r}, got {bytes_slave!r}")
		return True
	print("ok slave: bytes")

	# 2. frames never decrease, cycles strictly increase
	for i in range(1, len(slave)):
		if slave[i][0] < slave[i - 1][0]:
			print(f"FAIL slave: frame decreased at index {i}: {slave[i - 1][0]} to {slave[i][0]}")
			return True
		if slave[i][1] <= slave[i - 1][1]:
			print(f"FAIL slave: cycle not increasing at index {i}: {slave[i - 1][1]} to {slave[i][1]}")
			return True
	print("ok slave: frames and cycles")

	# 3. timing
	C9600 = cycles_per_char(*RATE_9600, BITS_8N1)
	cycles = [c for (_, c, _) in slave]
	for i in range(1, len(slave)):
		diff = cycles[i] - cycles[i - 1]
		if diff != C9600:
			print(f"FAIL slave: char {i}: expected diff {C9600}, got {diff} (cycles {cycles[i - 1]} to {cycles[i]})")
			return True
	print("ok slave: timing")

	return False


def rate_error(cycles, clock):
	"""How far a character of that many cycles is from LOG_RATE, as a part of it."""
	return clock * BITS_8N1 / cycles / LOG_RATE - 1


def check_rate(lines):
	"""sci_rate's lines: each CPU's text whole and the rate of each. True when one failed."""
	failed = False
	for cpu, expected in RATE_LINES.items():
		sent = [(c, b) for (_, which, c, b) in lines if which == cpu]
		text = "".join(line for line, _ in expected)
		got = bytes(b for _, b in sent).decode("latin-1")
		if got != text:
			print(f"FAIL rate {cpu}: expected {text!r}, got {got!r}")
			failed = True
			continue
		at = 0
		for line, clock in expected:
			cycles = [c for c, _ in sent[at:at + len(line)]]
			at += len(line)
			if clock is None:
				continue
			gaps = {b - a for a, b in zip(cycles, cycles[1:])}
			errors = [rate_error(gap, clock) for gap in gaps]
			ok = len(gaps) == 1 and abs(errors[0]) < LOG_RATE_ERROR
			failed = failed or not ok
			print(f"{'ok' if ok else 'FAIL'} rate {cpu}: {line.strip()!r}: {sorted(gaps)} cycles a character, "
				+ ", ".join(f"{e * 100:+.2f}%" for e in errors) + f" from {LOG_RATE}")
	# One N for both clocks is what this must catch.
	other = rate_error(cycles_per_char(*RATE_9600, BITS_8N1), CLOCK_320)
	if abs(other) < LOG_RATE_ERROR:
		print(f"FAIL rate control: 352's N at 320 dots is {other * 100:+.2f}%, inside the limit")
		failed = True
	else:
		print(f"ok rate control: 352's N at 320 dots would be {other * 100:+.2f}%")
	return failed


def main():
	parser = argparse.ArgumentParser(description="The SCI test (#149) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take sci_out.cue, sci_out_control.cue and sci_rate.cue from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("sci_out.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sci_out.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("sci_out.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sci-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs = {}
		if args.discs:
			dirs = Path(args.discs).resolve()
			for name in DISCS:
				p = dirs / name
				if not p.is_file():
					print(f"FAIL: {p} not found")
					return 1
				discs[name] = p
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
			project = Path(__file__).resolve().parent / "sci"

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

			for name in DISCS:
				p = base / "build" / name
				if not p.is_file():
					print(f"FAIL: {p} was not built")
					return 1
				discs[name] = p

		failed = False
		for name, cue in discs.items():
			out_file = base / f"{Path(name).stem}-sci-out.txt"
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {name}: exit {r.returncode}\n{r.stderr[-2000:]}")
				failed = True
				continue
			if not out_file.is_file():
				print(f"FAIL: {name}: {out_file} was not written")
				failed = True
				continue

			if name == "sci_out_control.cue":
				lines = out_file.read_text(encoding="utf-8", errors="replace").splitlines()
				lines = [l for l in lines if l]
				if lines:
					print(f"FAIL control: expected no lines, got {len(lines)}")
					failed = True
				else:
					print("ok control: nothing sent with TE off")
			else:
				try:
					lines = parse_sci_out(out_file)
				except ValueError as e:
					print(f"FAIL {name}: {e}")
					failed = True
					continue
				if name == "sci_rate.cue":
					failed = check_rate(lines) or failed
				else:
					failed = check_master(lines) or failed
					failed = check_slave(lines) or failed

		if failed:
			return 1
		print("sci_out: the SCI sends the expected characters at the expected rates")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
