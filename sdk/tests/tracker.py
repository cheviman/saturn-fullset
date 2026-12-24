#!/usr/bin/env python3
"""
Name:         tracker.py
Description:  Builds sdk/tests/tracker, plays its discs in the native emulator and compares their audio with libopenmpt's
              render of the same modules (#707): when each note starts, and the pitch and the level of each channel at
              each tick, song.it's second time round included. A module with one note a row late must fail at that row,
              and one with an effect the format doesn't carry must fail the build naming its row.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

Usage: python3 sdk/tests/tracker.py <build of the sdk> [--keep <folder>] [--live]
       python3 sdk/tests/tracker.py --write-reference

The reference is tracker.json: libopenmpt's render of song.xm and song.it, measured here, with the library's version and
each module's hash. --live measures it now and --write-reference makes the file again; both need the library (Ubuntu's
libopenmpt0). The emulator's audio (--audio) and the render go through the same measures. make_module.py gives each
channel a band of its own, so a channel is read out of the whole song's sound.

The tolerances, and why:
- a note's start, 256 samples (5.8 ms) from the others' plus 32: the driver plays the song on timer A's ticks, 256 samples
  apart (scsp/song.h), so a note starts up to one late, and the measure finds a start to its step and its window's noise.
- a pitch, 2 cents: a slot's FNS is a 1/1024 of its octave, 1.7 cents at the octave's foot, half of it off at the most,
  plus the measure's own.
- a level, 0.5 dB: TL steps 0.376 dB, half of it off at the most; the SCSP goes between two points in a line, which at 32
  points a turn takes 0.03 dB from a sine (sinc squared of 1/32); the rest is the measure's.
- the two sides, 2 dB: DIPAN steps 3 dB, half of it off at the most.
Both play 44,100 samples a second, so nothing is resampled. One gain and one delay go over a whole song: the emulator's
scale and the program's start aren't the module's.
"""

import argparse
import hashlib
import importlib.util
import json
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from operator import mul
from pathlib import Path

import buildlog
import buildtree
import framecheck
import tracker_reference

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("make_module", HERE / "tracker" / "make_module.py")
make_module = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(make_module)

REFERENCE = HERE / "tracker.json"
RATE = 44100
THREADS = 8

# A disc, the module it plays, the reference it is held to, and the times the song is played over.
SONGS = {"tracker_xm": ("song.xm", "song.xm", 0), "tracker_it": ("song.it", "song.it", 1), "tracker_moved": ("moved.xm", "song.xm", 0)}
# The program starts near frame 855 and the longest song, song.it twice, lasts 4.6 s; the BIOS's own sound is over long
# before BOOT.
FRAMES, BOOT = 1500, 700
FRAME_SAMPLES = 735
RESULTS_OFFSET = 0x40000	# VDP2_VRAM_ADDR(2, 0) in vdp2-vram.bin
MAGIC = 0x54524B31

DRIVER_TICK = 256
ONSET_TOLERANCE = DRIVER_TICK + 32
CENTS, LEVEL_DB, SIDES_DB = 2.0, 0.5, 2.0
# A level this far under the song's loudest isn't compared: what the bands leak into each other is 58 dB under.
FLOOR = 0.012

# The part of a tick that is measured: past the driver's lateness, and inside the shortest tick (765 samples).
TICK_AT, TICK_LONG = 300, 440
SEGMENT = 340
ONSET_WINDOW, ONSET_STEP = 400, 8
SEARCH = 900		# samples either side of a note's place where its start is looked for


def rows_of(name, repeats):
	"""The known content: (ticks, notes). A tick is its first sample; a note is (sample, order, row, channel, name),
	of those that start one: not a slide's target, not a rest."""
	it = name.endswith(".it")
	patterns = make_module._IT if it else make_module._XM
	orders = (0, 1) + (1,) * repeats
	speed, tempo = 6, 125
	ticks, notes = [], []
	at = 0
	for order in orders:
		for row in range(16):
			cells = {c: patterns[order].get((row, c), {}) for c in range(4)}
			delay = {}
			for c, cell in cells.items():
				fx, par = cell.get("fx"), cell.get("par", 0)
				if it and fx == "A" or not it and fx == "F" and par < 0x20:
					speed = par
				elif it and fx == "T" or not it and fx == "F":
					tempo = par
				if (fx == "S" if it else fx == "E") and par >> 4 == 0xD:
					delay[c] = par & 15
			long = math.floor(RATE * 2.5 / tempo)		# a tick is whole samples in libopenmpt's render (measured)
			for c, cell in cells.items():
				if isinstance(cell.get("note"), int) and cell.get("fx") != ("G" if it else "3"):
					notes.append((at + delay.get(c, 0) * long, order, row, c, cell["note"]))
			for _ in range(speed):
				ticks.append(at)
				at += long
	return ticks, notes, at


# Windows and waves, made once: a stretch times a table is the measure's whole cost.
def _blackman(n):
	return [0.42 - 0.5 * math.cos(2 * math.pi * (i + 0.5) / n) + 0.08 * math.cos(4 * math.pi * (i + 0.5) / n) for i in range(n)]


def _hann(n):
	return [0.5 - 0.5 * math.cos(2 * math.pi * (i + 0.5) / n) for i in range(n)]


BLACKMAN, HANN = _blackman(SEGMENT), _hann(ONSET_WINDOW)


def tables(hz, window):
	w = 2 * math.pi * hz / RATE
	gain = 2 / sum(window)
	return [v * gain * math.cos(w * i) for i, v in enumerate(window)], [-v * gain * math.sin(w * i) for i, v in enumerate(window)]


def grid(band):
	return [(hz, tables(hz, BLACKMAN)) for hz in range(band[0], band[1] + 1, 50)]


GRIDS = [grid(b) for b in make_module.BANDS]


def bin_of(x, at, table):
	part = x[at:at + len(table[0])]
	return complex(sum(map(mul, part, table[0])), sum(map(mul, part, table[1])))


def tone_in(x, at, band):
	"""The band's tone in a tick: its frequency, from the phase it goes through between two places, and 0 for none."""
	best = max((abs(bin_of(x, at, t)), hz) for hz, t in GRIDS[band])
	if best[0] < 1e-4:
		return 0.0
	hz, apart = float(best[1]), TICK_LONG - SEGMENT
	for _ in range(4):
		table = tables(hz, BLACKMAN)
		turn = bin_of(x, at + apart, table) / bin_of(x, at, table)
		gone = math.atan2(turn.imag, turn.real) - 2 * math.pi * hz * apart / RATE
		gone -= 2 * math.pi * round(gone / (2 * math.pi))
		hz += gone * RATE / (2 * math.pi * apart)
	# What isn't a tone leads nowhere in particular.
	return hz if abs(hz - best[1]) < 100 else 0.0


def level_in(x, at, hz, end):
	"""A tone's level, at the tick's end when end is where it is: libopenmpt goes from a tick's level to the next one's
	in a line (measured), and a slot's TL changes at once."""
	table = tables(hz, BLACKMAN)
	a, b = abs(bin_of(x, at, table)), abs(bin_of(x, at + TICK_LONG - SEGMENT, table))
	if end is None:
		return (a + b) / 2
	return max(0.0, b + (b - a) * (end - TICK_AT - TICK_LONG + SEGMENT / 2) / (TICK_LONG - SEGMENT))


def ticks_measured(left, right, origin, ticks, length, ramps):
	"""[[hz, left, right] for each channel] for each tick."""
	both = [a + b for a, b in zip(left, right)]

	def one(k):
		at = round(origin + ticks[k]) + TICK_AT
		end = (ticks[k + 1] if k + 1 < len(ticks) else length) - ticks[k]
		out = []
		for band in range(4):
			hz = tone_in(both, at, band)
			out.append([round(hz, 2)] + [round(level_in(x, at, hz, end if ramps else None), 5) if hz else 0.0
				for x in (left, right)])
		return out

	with ThreadPoolExecutor(THREADS) as pool:
		return list(pool.map(one, range(len(ticks))))


def onset(both, near, hz):
	"""Where a tone starts near a place: the last time its level is under half of what it gets to, or None."""
	table = tables(hz, HANN)
	places = range(round(near) - SEARCH, round(near) + SEARCH + 1, ONSET_STEP)
	half = ONSET_WINDOW // 2
	levels = [abs(bin_of(both, max(0, at - half), table)) for at in places]
	# It has to go up from under a quarter to over a half of the loudest it is there.
	top = max(levels)
	if top < 1e-3:
		return None
	for i in range(1, len(levels)):
		if levels[i - 1] < top / 2 <= levels[i]:
			if min(levels[:i]) > top / 4:
				return None
			part = (top / 2 - levels[i - 1]) / (levels[i] - levels[i - 1])
			return places[i - 1] + part * ONSET_STEP
	return None


def reference_of(lib, name):
	"""libopenmpt's render of a module, measured."""
	repeats = max(r for module, _, r in SONGS.values() if module == name)
	data = (HERE / "tracker" / name).read_bytes()
	left, right, length = tracker_reference.render(lib, data, 60, repeats)
	ticks, notes, end = rows_of(name, repeats)
	if length != end:
		raise ValueError(f"{name}: libopenmpt plays {length} samples, its rows say {end}")
	measured = ticks_measured(left, right, 0, ticks, end, True)
	both = [a + b for a, b in zip(left, right)]
	starts = []
	for at, order, row, channel, _ in notes:
		hz = measured[tick_at(ticks, at)][channel][0]
		found = onset([0.0] * SEARCH * 2 + both, at + SEARCH * 2, hz)
		# The measure held to what is known: the render's note is where its row is. libopenmpt plays an XM's note in over 220
		# samples, so half of it is there at 110 (measured).
		if found is None or abs(found - SEARCH * 2 - at - (110 if name.endswith(".xm") else 0)) > 32:
			raise ValueError(f"{name}: order {order}, row {row}, channel {channel + 1}: its note isn't found where it is: "
				f"{found and found - SEARCH * 2:.0f}, {at:.0f}")
		starts.append(round(found - SEARCH * 2, 1))
	return {"module": hashlib.sha256(data).hexdigest(), "length": length, "starts": starts, "ticks": measured}


def tick_at(ticks, at):
	return max(k for k, t in enumerate(ticks) if t <= at + 1)


def middle(values):
	return sorted(values)[len(values) // 2]


def decibels(v, top):
	return 20 * math.log10(max(v / top, FLOOR))


def compare(name, repeats, want, left, right):
	"""What of a recording isn't its reference, as (order, row, channel, what) in the song's order, and the worst
	difference of each kind."""
	ticks, notes, end = rows_of(name, repeats)
	both = [a + b for a, b in zip(left, right)]
	first = next((i for i, v in enumerate(both) if abs(v) > 1e-3), None)
	if first is None:
		return [(0, 0, 0, "the recording is silent")], {}
	if len(both) < first + end + RATE // 2:
		return [(0, 0, 0, f"the recording ends {(first + end - len(both)) / RATE:.2f} s before the song and its silence")], {}
	# Where each note starts, from the first sound on; the song's start is the middle of what they say.
	found = [onset(both, first + at, want["ticks"][tick_at(ticks, at)][c][0]) for at, _, _, c, _ in notes]
	late = [f - w for f, w in zip(found, want["starts"]) if f is not None]
	if len(late) < len(notes) // 2:
		return [(0, 0, 0, f"only {len(late)} of the {len(notes)} notes start near their place")], {}
	origin = middle(late)
	bad, worst = [], {"start": 0.0, "pitch": 0.0, "level": 0.0, "sides": 0.0}
	for (at, order, row, c, _), f, w in zip(notes, found, want["starts"]):
		off = None if f is None else f - w - origin
		if off is None or abs(off) > ONSET_TOLERANCE:
			bad.append((order, row, c, "no note starts near its place" if off is None else
				f"its note starts {off / RATE * 1000:+.1f} ms from its place"))
		else:
			worst["start"] = max(worst["start"], abs(off))

	# The driver's ticks fall anywhere in the song's: the earliest note says where the song's first sample is.
	origin = min(late, key=lambda v: (abs(v - origin) > ONSET_TOLERANCE, v))
	got = ticks_measured(left, right, origin, ticks, end, False)
	levels = sorted(max(m[1:]) for t in want["ticks"] for m in t)
	most = levels[len(levels) * 9 // 10]
	gain = middle([max(g[1:]) / max(w[1:]) for a, b in zip(got, want["ticks"]) for g, w in zip(a, b) if max(w[1:]) > most / 2])
	top = most * gain
	speeds = row_places(name, repeats)
	for k, (a, b) in enumerate(zip(got, want["ticks"])):
		order, row = speeds[k]
		for c, (g, w) in enumerate(zip(a, b)):
			hz, *sides = w
			sides = [v * gain for v in sides]
			if max(*sides, *g[1:]) < top * FLOOR:
				continue
			off = {"pitch": abs(1200 * math.log2(g[0] / hz)) if g[0] and hz else math.inf,
				"level": abs(decibels(max(g[1:]), top) - decibels(max(sides), top)),
				"sides": max(abs(decibels(x, top) - decibels(y, top)) for x, y in zip(g[1:], sides))}
			for what, limit, text in (("pitch", CENTS, f"{g[0]:.1f} Hz, {hz:.1f} expected"),
					("level", LEVEL_DB, f"level {max(g[1:]):.4f}, {max(sides):.4f} expected"),
					("sides", SIDES_DB, "sides %.4f and %.4f, %.4f and %.4f expected" % (*g[1:], *sides))):
				if off[what] > limit:
					bad.append((order, row, c, text))
					break
				worst[what] = max(worst[what], off[what])
	if not repeats:
		# It was played once: it ends, and so does its sound.
		after = both[round(origin + end) + 4 * DRIVER_TICK:]
		if max(map(abs, after)) > top * FLOOR:
			bad.append((len(speeds), 0, 0, "it sounds after its end"))
	return sorted(bad, key=lambda b: b[:2]), worst


def row_places(name, repeats):
	"""The (order, row) of each tick."""
	ticks, _, _ = rows_of(name, repeats)
	it = name.endswith(".it")
	patterns = make_module._IT if it else make_module._XM
	out, speed = [], 6
	for order in (0, 1) + (1,) * repeats:
		for row in range(16):
			for c in range(4):
				cell = patterns[order].get((row, c), {})
				if it and cell.get("fx") == "A" or not it and cell.get("fx") == "F" and cell["par"] < 0x20:
					speed = cell["par"]
			out += [(order, row)] * speed
	assert len(out) == len(ticks)
	return out


def say(bad):
	return "; ".join(f"order {o}, row {r}, channel {c + 1}: {what}" for o, r, c, what in bad[:4]) + (
		f"; and {len(bad) - 4} more" if len(bad) > 4 else "")


def read_cache(cache):
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line[:1] not in ("#", "/") and "=" in line and ":" in line.split("=", 1)[0]:
			key, value = line.split("=", 1)
			entries[key.split(":", 1)[0]] = value
	return entries


def build_discs(args, base):
	"""Builds the three discs and the one that must fail; returns what went wrong, or None."""
	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		return f"not found: {cache}"
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			return f"{name} not in {cache}"
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	# The effect the format doesn't carry: E31, FastTracker's glissando, at pattern 0, row 5, channel 3.
	tone = {"data": make_module.sine(128, 4, 28000), "bits": 16, "loop": (0, 128)}
	cells = {(0, 2): {"note": 72, "ins": 1}, (5, 2): {"fx": "E", "par": 0x31}}
	refused = base / "refused.xm"
	refused.write_bytes(make_module.xm_bytes([{"name": "tone", "samples": [tone]}], [make_module.rows(16, cells)], (0,)))

	configure = [cmake, "-S", str(sdk / "tests" / "tracker"), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
		f"-DTRACKER_REFUSED={refused.as_posix()}", "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	# The reference tree's Janus, built once per tree, unless these options change it (#622).
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(base / "build"), "--target", *(f"{d}_disc" for d in SONGS)]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			return buildlog.command_failure(cmd, r)
	r = subprocess.run([cmake, "--build", str(base / "build"), "--target", "tracker_refused_disc"], capture_output=True, text=True)
	said = r.stdout + r.stderr
	place = "refused.xm: order 0, pattern 0, row 5, channel 3"
	if r.returncode == 0 or place not in said or "E31" not in said:
		return f"a module with E31 must fail the build with '{place}' (exit {r.returncode}):\n{said[-2000:]}"
	print("control: a module with E31 fails the build: " + next(x for x in said.splitlines() if place in x).strip())
	return None


def record(run, disc, base, parse_wav):
	"""Plays a disc: its left and its right, or what went wrong."""
	out = base / f"run-{disc}"
	out.mkdir(parents=True, exist_ok=True)
	wav = out / "audio.wav"
	wav.unlink(missing_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, base / "build" / f"{disc}.cue", FRAMES, out / "frame.png", None,
		out / "dump", extra_args=["--audio", str(wav)])
	if code not in (0, 1) or not wav.is_file():
		return None, f"{run.kind}, exit {code}: " + "\n".join(lines) + stderr[-2000:]
	magic, loaded, played, voices, _ = struct.unpack_from(">5I", (out / "dump" / "vdp2-vram.bin").read_bytes(), RESULTS_OFFSET)
	if magic != MAGIC or loaded or played:
		return None, f"the program's results: magic {magic:08X}, load {loaded}, play {played}, {voices} voices"
	data = parse_wav(wav)
	values = struct.unpack(f"<{len(data) // 4}f", data)
	at = BOOT * FRAME_SAMPLES
	return (list(values[0::2])[at:], list(values[1::2])[at:]), None


def main():
	parser = argparse.ArgumentParser(description="The tracker modules' test (issue #707) on the native emulator.")
	parser.add_argument("build", nargs="?", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--live", action="store_true", help="measure libopenmpt's render now, not tracker.json")
	parser.add_argument("--write-reference", action="store_true", help="write tracker.json from libopenmpt's render")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	for name, data in (("song.xm", make_module.song_xm()), ("song.it", make_module.song_it()), ("moved.xm", make_module.song_xm(True))):
		if (HERE / "tracker" / name).read_bytes() != data:
			print(f"tracker: {name} isn't what make_module.py writes: run it")
			return 1

	lib = tracker_reference.openmpt() if args.live or args.write_reference else None
	if (args.live or args.write_reference) and not lib:
		print("tracker: this machine has no libopenmpt")
		return 2
	references = {}
	if lib:
		references = {name: reference_of(lib, name) for name in ("song.xm", "song.it")}
	if args.write_reference:
		with open(REFERENCE, "w", encoding="utf-8", newline="\n") as f:
			f.write('{\n"library": "libopenmpt %s",\n"songs": {\n' % tracker_reference.openmpt_version(lib))
			f.write(",\n".join(json.dumps(n) + ": " + json.dumps(v, separators=(",", ":")) for n, v in references.items()))
			f.write("\n}\n}\n")
		print(f"tracker: {REFERENCE.name} written")
		return 0
	if not lib:
		kept = json.loads(REFERENCE.read_text(encoding="utf-8"))
		references = kept["songs"]
		print(f"reference: {REFERENCE.name}, {kept['library']}")
		for name, ref in references.items():
			if ref["module"] != hashlib.sha256((HERE / "tracker" / name).read_bytes()).hexdigest():
				print(f"tracker: {REFERENCE.name} is of another {name}: --write-reference")
				return 1
	if not args.build:
		parser.error("the build is required")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"tracker: {e}")
		return 2
	if run.kind != "native":
		print("tracker: --audio needs the native emulator")
		return 2
	print(f"emulator: {run}")
	# The WAV's reader is emu/tests/compare/audio_hash.py's (#105), which refuses anything but the --audio format.
	sys.path.insert(0, str(HERE.parents[1] / "emu" / "tests" / "compare"))
	from audio_hash import parse_wav  # noqa: E402

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-tracker-"))
	base.mkdir(parents=True, exist_ok=True)
	fails = 0
	try:
		error = build_discs(args, base)
		if error:
			print("FAIL " + error)
			return 1
		with ThreadPoolExecutor(3) as pool:
			sounds = dict(zip(SONGS, pool.map(lambda d: record(run, d, base, parse_wav), SONGS)))
		for disc, (module, held_to, repeats) in SONGS.items():
			sound, error = sounds[disc]
			if error:
				print(f"FAIL {disc}: {error}")
				fails += 1
				continue
			bad, worst = compare(held_to, repeats, references[held_to], *sound)
			if disc == "tracker_moved":
				# The control: the comparison must fail, first at the note's own row and only in its channel, there and in
				# the row it went to.
				order, row, channel = make_module.MOVED
				if not bad or bad[0][:3] != (order, row, channel) or any(b[0] != order or b[2] != channel for b in bad):
					print(f"FAIL control: {module} against {held_to} must fail at order {order}, row {row}, channel {channel + 1}: "
						+ (say(bad) or "it passes"))
					fails += 1
				else:
					print(f"control: {module} against {held_to} fails as it must: {say(bad)}")
			elif bad:
				print(f"FAIL {disc}: {say(bad)}")
				fails += 1
			else:
				_, notes, _ = rows_of(held_to, repeats)
				print(f"{disc}: ok: {len(notes)} notes within {worst['start'] / RATE * 1000:.1f} ms of their place, and the "
					f"channels' ticks within {worst['pitch']:.2f} cents, {worst['level']:.2f} dB and {worst['sides']:.2f} dB a side")
		print(f"FAIL ({fails})" if fails else "PASS")
		return 1 if fails else 0
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
