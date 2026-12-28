#!/usr/bin/env python3
"""
Name:         cd_level.py
Description:  Builds sdk/tests/cd_level and runs its two discs on the native emulator (#1005): sines of known level and
              frequency on the CD's audio tracks, and silence, must give their values in scsp_cd_level_get()'s whole levels
              and in its bands; and the sound must be the control disc's, which never starts the meter.
Version:      0.1.1
Created:      24-12-2026
Modified:     28-12-2026 (0.1.1: a track's last samples may be cut by the next Play a few apart, #1105)
Author:       Sebastian Toyos

What a level must be is arithmetic, and not what the emulator gives: a sine of amplitude A has a mean absolute value of
2 A / pi, and a band multiplies A by the gain its filter's formula has at the sine's frequency (gain(), from the f and q of
scsp/cd_level.h's centre and width). So each track checks its own band, whole, and every other band at the little it lets
through, and the silent track checks that all of them are 0.

The checker is tried too (controls()): each track's readings judged as another track's must fail, or the check couldn't
tell one frequency, one level or silence from another.

The control disc plays the same tracks and never calls scsp_cd_level_*. Its sound must be the test's, sample for sample,
but where the next track's Play cuts the one that sounds, which is at the cycle the program sends it (END_PAIRS):
the meter only listens. And its program must have no symbol of the meter's: one that doesn't use it doesn't carry it.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini, and
--emulator, --config, --bios and --bios-dir override it. Only the native writes the sound (--audio).

    py sdk/tests/cd_level.py <repository's build of the sdk> [--keep <folder>] [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--jobs N]

With --keep the discs stay in <folder>/build (cd_level.cue), for a console: its screen has every track's levels, to set
beside this check's table. The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt. The
cmake to run is the one that configured the reference (its CMAKE_COMMAND); CMAKE in the environment overrides it.
"""

import argparse
import cmath
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from array import array
from pathlib import Path

import buildlog
import buildtree
import framecheck
import pieces
from frt_perf import read_cache
from sh2_cache import read_header

VDP2_VRAM_SIZE = 0x80000

# The CD's rate, and its sectors' samples: a track is whole sectors.
RATE = 44100
SECTOR_SAMPLES = 588

# The program starts near frame 855; the five tracks take 160 fields each, and the screen comes after.
FRAMES = 1800

# What a level may differ from the arithmetic: its hundredths (COEF's 13 bits, and the mean's shaking), and the units the
# DSP's products drop, a third of the time in ms (scsp/cd_level.h).
TOLERANCE = 0.02
DROPPED_PER_MS = 1 / 3

# The most pairs by which the next track's Play may cut the one before at another time than in the control: the test reads
# the meter in its fields and sends it some cycles later (2 pairs seen, 1,216 cycles, #1105). 8 pairs are 0.18 ms. Once
# for each track after the first.
END_PAIRS = 8
CUTS = 4

DISC = "cd_level"
CONTROL = "cd_level_control"
SYMBOL = "scsp_cd_level"


def tracks(h):
	"""Each track's (frequency, left's amplitude, right's)."""
	return [(h[f"CLT_FREQ_{i}"], h[f"CLT_LEFT_{i}"], h[f"CLT_RIGHT_{i}"]) for i in range(h["CLT_TRACKS"])]


def write_track(path, h, freq, left, right):
	"""A CD track's samples: 16-bit stereo, little-endian, the left first."""
	count = h["CLT_TRACK_SECONDS"] * RATE // SECTOR_SAMPLES * SECTOR_SAMPLES
	data = array("h", bytes(4 * count))
	for i in range(count):
		s = math.sin(2 * math.pi * freq * i / RATE)
		data[2 * i], data[2 * i + 1] = round(left * s), round(right * s)
	if sys.byteorder == "big":
		data.byteswap()
	path.write_bytes(data.tobytes())


def gain(centre, width, freq):
	"""The band's gain at freq: low += f band, high = q in - low - q band, band += f high, in z."""
	f, q = 2 * math.sin(math.pi * centre / RATE), width / centre
	back = cmath.exp(-2j * math.pi * freq / RATE)
	return abs(f * q * (1 - back) / (1 - (2 - f * f - f * q) * back + (1 - f * q) * back * back))


def expected(h, track):
	"""The levels a track must give: the left's, the right's and each band's."""
	freq, left, right = track
	mean = 2 / math.pi
	levels = [left * mean, right * mean]
	for band in range(h["CLT_BANDS"]):
		centre = h[f"CLT_CENTRE_{band}"]
		width = centre * h["CLT_WIDTH_10000"] // 10000
		levels.append(gain(centre, width, freq) * (left + right) / 2 * mean)
	return levels


def names(h):
	return ["left", "right"] + [f"{h[f'CLT_CENTRE_{band}']} Hz" for band in range(h["CLT_BANDS"])]


def judge(h, track, means):
	"""What is wrong with a track's levels, a line each."""
	fails = []
	for name, want, got in zip(names(h), expected(h, track), means):
		allowed = TOLERANCE * want + h["CLT_TIME"] * DROPPED_PER_MS if want else 0
		if abs(got - want) > allowed:
			fails.append(f"{track[0]} Hz: {name} is {got:.1f}, not {want:.1f} (within {allowed:.1f})")
	return fails


def controls(h, means):
	"""Each track's levels judged as the next one's: every one must fail. Returns what passed."""
	order = tracks(h)
	return [f"the {order[i][0]} Hz track's levels pass as the {order[(i + 1) % len(order)][0]} Hz one's"
		for i in range(len(order)) if not judge(h, order[(i + 1) % len(order)], means[i])]


def run_disc(run, base, name, h):
	"""Runs a disc. Returns (its record, its sound), or the reason there is none, as a string."""
	cue = base / "build" / f"{name}.cue"
	if not cue.is_file():
		return f"{cue} was not built"
	out = base / f"run-{name}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
		extra_args=["--audio", str(out / "audio.wav")])
	if code not in (0, 1):
		return f"{run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}"
	vram = out / "dump" / "vdp2-vram.bin"
	if not vram.is_file() or vram.stat().st_size != VDP2_VRAM_SIZE:
		return f"no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump"
	record = struct.unpack_from(f">{h['CLT_RECORD_WORDS']}I", vram.read_bytes(), h["CLT_RECORD_OFFSET"])
	if record[h["CLT_W_DONE"]] != h["CLT_DONE"]:
		return f"the program didn't finish in {FRAMES} frames"
	return record, (out / "audio.wav").read_bytes()


def differs(sound, control):
	"""What in the test's sound isn't the control's, or None. A run of up to END_PAIRS pairs where one of the two is silent
	already is a track cut by the next one's Play, once a track at most."""
	if len(sound) != len(control):
		return f"{len(sound)} bytes, not {len(control)}"
	if sound == control:
		return None
	runs = []
	for i in range(0, len(sound) - 3, 4):
		if sound[i:i + 4] != control[i:i + 4]:
			if not runs or i != runs[-1][1]:
				runs.append([i, i])
			runs[-1][1] = i + 4
	for start, end in runs:
		if (end - start) // 4 > END_PAIRS or (any(sound[start:end]) and any(control[start:end])):
			return f"bytes {start} to {end}"
	return f"{len(runs)} cuts" if len(runs) > CUTS else None


def main():
	parser = argparse.ArgumentParser(description="The CD's sound level measured by the SCSP's DSP (#1005), and its control.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_level: {e}")
		return 2
	if run.kind != "native":
		print("cd_level: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "CMAKE_NM"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "cd_level"
	try:
		h = read_header(project / "cd_level_test.h", "CLT_")
	except (OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cd-level-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		files = []
		for i, track in enumerate(tracks(h)):
			files.append(base / f"track-{i + h['CLT_TRACK_FIRST']}.raw")
			write_track(files[-1], h, *track)
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}", "-DCD_LEVEL_TRACKS=" + ";".join(f.as_posix() for f in files),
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

		fails = []
		runs = dict(zip((DISC, CONTROL), pieces.run("cd_level discs", (DISC, CONTROL),
			lambda name: run_disc(run, base, name, h), args.jobs)))
		for name, result in runs.items():
			if isinstance(result, str):
				fails.append(f"{name}: {result}")
		if fails:
			print("\n".join(f"FAIL {line}" for line in fails))
			return 1

		record, sound = runs[DISC]
		reads, levels = h["CLT_READ_FIELDS"], h["CLT_LEVELS"]
		if record[h["CLT_W_START"]] != 0:
			fails.append(f"scsp_cd_level_start() returned {record[h['CLT_W_START']] - (1 << 32)}")
		if record[h["CLT_W_BORROWED"]] != 1:
			fails.append("the sound RAM word scsp_cd_level_start() borrows isn't as it was")
		means = []
		print("track     " + "".join(f"{name:>12}" for name in names(h)))
		for i, track in enumerate(tracks(h)):
			at = h["CLT_W_LEVELS"] + i * levels * h["CLT_LEVEL_WORDS"]
			found = [record[at + j * h["CLT_LEVEL_WORDS"]:][:h["CLT_LEVEL_WORDS"]] for j in range(levels)]
			means.append([total / reads for _, _, total in found])
			print(f"{track[0]:5} Hz  " + "".join(f"{mean:12.1f}" for mean in means[-1]))
			print("   must be" + "".join(f"{want:12.1f}" for want in expected(h, track)))
			print("   from-to" + "".join(f"{f'{least}-{most}':>12}" for least, most, _ in found))
			fails += judge(h, track, means[-1])
		passed = controls(h, means)
		fails += [f"checker: {line}" for line in passed]
		if not passed:
			print(f"controls: each track's levels fail as another's ({len(means)} of {len(means)})")

		# The FRT's count is 8 cycles of 26.8 MHz.
		print(f"start {record[h['CLT_W_START_TICKS']] * 8} cycles, get {record[h['CLT_W_GET_TICKS']] * 8} cycles")

		apart = differs(sound, runs[CONTROL][1])
		if apart:
			fails.append(f"the sound isn't the control's, sample for sample: {apart}")
		elif not any(sound[len(sound) // 2:]):
			fails.append("no sound in either disc: comparing them says nothing")
		else:
			print(f"the sound is the control's, {len(sound)} bytes")
		for name, must in ((DISC, True), (CONTROL, False)):
			elf = base / "build" / f"{name}.elf"
			r = subprocess.run([entries["CMAKE_NM"], str(elf)], capture_output=True, text=True)
			has = SYMBOL in r.stdout
			if r.returncode or has != must:
				fails.append(f"{elf.name}: {'no ' if must else ''}{SYMBOL}* in it" if not r.returncode else r.stderr)

		if fails:
			print("\n".join(f"FAIL {line}" for line in fails))
			return 1
		print("cd_level: every sine gives its value whole and in its band, silence gives 0, and the sound is untouched")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
