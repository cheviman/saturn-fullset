"""
Name:         sound_place.py
Description:  Sounds with a place (scsp/place.h, #1242), on the native emulator: builds sdk/tests/sound_place from a
              reference build of the sdk, runs it with --audio and --sci-out and checks, in the recording, left and right
              of a source round the listener and away against the SCSP's level and pan tables, the pitch of one that
              comes and one that goes, a slot taken by another sound and one that ended, and the send by distance through
              the DSP's echo. The program checks by itself the commands of a frame. The control's listener has its forward
              axis for the right one, and fails the same table. The SH-2's cycles for a source are printed.
Version:      0.1.0
Created:      30-12-2026
Modified:     30-12-2026
Author:       Sebastian Toyos

The reference is arithmetic on the positions of main.c, never an earlier output: TL's 6 dB for 16 steps (ST-077-R2 p. 72,
Table 4.18), DIPAN's 3 dB a step (p. 86, Table 4.28), the constant power law the module says it takes, and Doppler's
(c + vl) / (c + vs). The cycles are the emulator's: //? the console's aren't measured.

    py sdk/tests/sound_place.py <build> [--keep FOLDER] [emulator options]
"""

import argparse
import array
import math
import sys
from pathlib import Path

import framecheck
import sci_project

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

PROJECT = "sound_place"
DISC, CONTROL = "sound_place", "sound_place_swapped"
FRAMES = 2600

RATE = 44100
# An NTSC field at 320 dots: 263 lines of 1,708 cycles of 26,874,100 Hz (ST-169-R1, table 1.1).
FIELD = 263 * 1708 / 26874100 * RATE
# Silence before the first sound and before the send's, in samples; and the frames the program starts after (#832).
QUIET = 20000
PROGRAM = 850

# main.c's.
PERIOD = 64
STEP, DOPPLER, SEND = 10, 30, 60
NEAR, FAR, ORBIT_RADIUS, ORBIT_STEPS, AWAY_DEGREES = 4, 40, 8, 24, 30
SPEED_OF_SOUND = 340
SEND_NEAR, SEND_FAR, ECHO_GAIN = 3, 7, 1 / 2
# The send's three distances, and the send's level at each: a straight line from the near to the far distance.
SEND_AT = ((4, SEND_NEAR), (22, 5), (40, SEND_FAR))
# (source's speed along z, listener's), of each Doppler window.
WINDOWS = (("at rest", 0, 0), ("it comes", -34, 0), ("it goes", 34, 0), ("the listener goes to it", 0, 34),
	("it comes faster than sound", -1000, 0), ("it goes faster than sound", 1000, 0))

# A level may be this much of its value off, and 3 steps of 16 bits.
LEVEL_ERROR, LSB = 0.04, 3 / 32768
FREQUENCY_ERROR = 0.0015
# Against the ideal law, which the SCSP's steps round: half a DIPAN step and a TL step on the two sides' ratio, and half
# a dB on their power.
RATIO_DB, POWER_DB = 1.9, 0.5


def at(degrees, radius):
	return (radius * math.sin(math.radians(degrees)), 0.0, radius * math.cos(math.radians(degrees)))


def positions():
	"""(name, source's position, listener's, curve) of each step, in main.c's order."""
	steps = [("to the right at the near distance", at(90, NEAR), (0, 0, 0), "inverse")]
	steps += [(f"round, {k * 360 // ORBIT_STEPS} degrees", at(k * 360 // ORBIT_STEPS, ORBIT_RADIUS), (0, 0, 0),
		"inverse") for k in range(ORBIT_STEPS)]
	steps += [(f"away, {d}", at(AWAY_DEGREES, d), (0, 0, 0), "inverse") for d in (4, 6, 8, 12, 16, 24, 32, 40, 80)]
	steps += [(f"away, linear, {d}", at(AWAY_DEGREES, d), (0, 0, 0), "linear") for d in (4, 13, 22, 31, 40, 80)]
	steps += [("on the listener", (0, 0, 0), (0, 0, 0), "inverse"),
		("half the near distance to the right", at(90, NEAR / 2), (0, 0, 0), "inverse"),
		("above", (0, ORBIT_RADIUS, 0), (0, 0, 0), "inverse"),
		("at the other end of the world", (30000, 0, 0), (-30000, 0, 0), "inverse")]
	return steps


def heard(source, listener, curve):
	"""The distance, the sine off the middle plane, and left and right as the tables give them, one full side being 1."""
	to = [s - l for s, l in zip(source, listener)]
	d = math.sqrt(sum(x * x for x in to))
	p = to[0] / d if d else 0.0
	if d < NEAR:
		p *= d / NEAR
	if curve == "linear":
		gain = 1.0 if d <= NEAR else max(0.0, (FAR - d) / (FAR - NEAR))
	else:
		gain = 1.0 if d <= NEAR else NEAR / min(d, FAR)
	step = sum(abs(p) > (1 - 2 ** -(n + 0.5)) / (1 + 2 ** -(n + 0.5)) for n in range(15))
	tl = 255 if gain == 0 else round(-16 * math.log2(gain))
	tl = min(255, tl + (round(8 * math.log2(1 + 2 ** -step)) if step < 15 else 0))
	loud = 0.0 if tl == 255 else 2 ** (-tl / 16)
	quiet = loud * (0.0 if step == 15 else 2 ** (-step / 2))
	return gain, p, (quiet, loud) if p > 0 else (loud, quiet)


def channels(path):
	both = array.array("f", parse_wav(path))
	return both[0::2], both[1::2]


def onset(left, right, after):
	"""The first sample past after that sounds after QUIET samples of silence."""
	quiet = 0
	for i in range(int(after) - QUIET, len(left)):
		if left[i] == 0 and right[i] == 0:
			quiet += 1
		elif quiet >= QUIET and i >= after:
			return i
		else:
			quiet = 0
	raise ValueError("no sound after the silence")


def window(samples, start, first, last):
	return samples[int(start + first * FIELD):int(start + last * FIELD)]


def peak(samples):
	return max((abs(s) for s in samples), default=0.0)


def frequency(samples):
	found = [i + samples[i] / (samples[i] - samples[i + 1]) for i in range(len(samples) - 1)
		if samples[i] < 0 <= samples[i + 1]]
	return (len(found) - 1) / (found[-1] - found[0]) * RATE if len(found) > 1 else 0.0


def near_to(got, want):
	return abs(got - want) <= LEVEL_ERROR * want + LSB


def table(left, right, start, full):
	"""The steps: [(name, problem or None)] against the tables, and against the ideal law."""
	results = []
	for i, (name, source, listener, curve) in enumerate(positions()):
		got = [peak(window(c, start, i * STEP + 3, i * STEP + 8)) / full for c in (left, right)]
		gain, p, want = heard(source, listener, curve)
		problem = None
		if not all(near_to(g, w) for g, w in zip(got, want)):
			problem = "not the table's"
		elif abs(p) <= 0.9 and min(want) * full > 100 / 32768:
			power = 10 * math.log10((got[0] ** 2 + got[1] ** 2) / gain ** 2)
			ratio = 10 * math.log10((got[1] / got[0]) ** 2 * (1 - p) / (1 + p))
			if abs(power) > POWER_DB or abs(ratio) > RATIO_DB:
				problem = f"off the constant power law: {power:+.2f} dB of power, {ratio:+.2f} dB of ratio"
		results.append((f"{name}: left {got[0]:.4f} right {got[1]:.4f}, of {want[0]:.4f} {want[1]:.4f}", problem))
	return results


def check(wav):
	left, right = channels(wav)
	start = onset(left, right, PROGRAM * FIELD)
	# The first step is one side full at TL 0: what every other level is told against.
	full = peak(window(right, start, 3, 8))
	results = table(left, right, start, full)

	base = len(positions()) * STEP
	for i, (name, its, mine) in enumerate(WINDOWS):
		half = SPEED_OF_SOUND / 2
		vs, vl = max(-half, min(half, its)), max(-half, min(half, mine))
		# The source is ahead: vs counts away from the listener, vl towards the source.
		want = RATE / PERIOD * (SPEED_OF_SOUND + vl) / (SPEED_OF_SOUND + vs)
		got = frequency(window(right, start, base + i * DOPPLER + 3, base + i * DOPPLER + 28))
		results.append((f"Doppler, {name}: {got:.2f} Hz, of {want:.2f}",
			None if abs(got / want - 1) <= FREQUENCY_ERROR else "not its pitch"))

	base += len(WINDOWS) * DOPPLER
	got = [peak(window(c, start, base + 3, base + 8)) / full for c in (left, right)]
	results.append((f"a slot taken by another sound keeps it: left {got[0]:.4f} right {got[1]:.4f}, of 0.2500 0.2500",
		None if all(near_to(g, 0.25) for g in got) else "it was changed"))
	base += STEP
	loud = max(peak(window(c, start, base + 5, base + 28)) for c in (left, right))
	results.append((f"a sound that ended, moved on: {loud * 32768:.0f} LSB", None if loud <= LSB else "it sounds"))
	base += 3 * STEP

	start = onset(left, right, start + (base - 5) * FIELD)
	for i, (distance, send) in enumerate(SEND_AT):
		got = [peak(window(c, start, i * SEND + 30, i * SEND + 55)) / full for c in (left, right)]
		_gain, _p, (_quiet, direct) = heard(at(90, distance), (0, 0, 0), "inverse")
		want = [direct * ECHO_GAIN * 2.0 ** (send - 7), direct]
		results.append((f"the send at {distance}, {send}: left {got[0]:.4f} right {got[1]:.4f}, of {want[0]:.4f} "
			f"{want[1]:.4f}", None if all(near_to(g, w) for g, w in zip(got, want)) else "not the send's"))
	return results, full


def check_control(wav, full):
	left, right = channels(wav)
	start = onset(left, right, PROGRAM * FIELD)
	wrong = sum(problem is not None for _name, problem in table(left, right, start, full))
	count = len(positions())
	return [(f"control, the axes swapped: {wrong} of {count} positions aren't the table's",
		None if wrong > count // 2 else "the control passes")]


def main():
	parser = argparse.ArgumentParser(description="Sounds with a place (#1242).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_place: {e}")
		return 2
	if run.kind != "native":
		print("sound_place: --sci-out and --audio are the native emulator's (chevoz_headless)")
		return 2

	base = None
	results = []
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sound_place-")
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)
		full = None
		for disc in (DISC, CONTROL):
			wav = base / f"{disc}.wav"
			lines = sci_project.run_disc(run, base, disc, FRAMES, ("--audio", str(wav)), until="end")
			if disc == DISC:
				said = [line for line in lines if line.startswith("wrong")]
				results.append((f"the program's own checks: {'; '.join(said)}",
					None if said == ["wrong 0"] and "end" in lines else "it says so, or didn't end"))
				results += [(f"SH-2 cycles a source, in the emulator: {line.split()[1]} {line.split()[2]}", None)
					for line in lines if line.startswith("cycles ")]
				found, full = check(wav)
				results += found
			else:
				results += check_control(wav, full)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	for what, problem in results:
		print(f"FAIL {what}: {problem}" if problem else f"ok   {what}")
	failed = sum(problem is not None for _what, problem in results)
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
