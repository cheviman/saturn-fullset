"""
    Name:         satasset_module.py
    Description:  The test of satasset's song format from a tracker's module (#707), which satasset_test.py runs: a MOD,
                  an XM, an S3M or an IT of one effect each (satasset_module_cases.py) must sound, tick by tick, at the
                  pitch and the level libopenmpt plays it at; and what the format refuses must name its row.
    Version:      0.1.0
    Created:      24-12-2026
    Modified:     24-12-2026
    Author:       Sebastian Toyos

    Usage: python3 satasset_module.py <satasset> [--live] [--write] [<part of a case's name>]
           --live measures libopenmpt's render now instead of reading satasset_module.json, and --write makes that file
           again: both need the library (Ubuntu's libopenmpt0).

    The reference is satasset_module.json: libopenmpt's render, measured, with the library's version in it and each
    module's hash. The song's side is its image's events, played as the SCSP's registers say (tracker_reference.py's
    Slots), so what is compared is what the conversion asks of the chip, not how the driver plays it: that is
    sdk/tests/tracker.py's.

    The tolerances: a pitch 2 cents (a slot's FNS steps 1.7 at the most, half of it off, and the measure's own), a level 0.5
    dB (TL steps 0.38), the two sides 2 dB (DIPAN steps 3). One gain goes over a whole song: the two scales aren't one.
"""

import concurrent.futures
import hashlib
import json
import math
import os
import random
import re
import struct
import subprocess
import sys
import tempfile

_HERE = os.path.dirname(os.path.abspath(__file__))
_REPO = os.path.dirname(os.path.dirname(_HERE))
sys.path[:0] = [os.path.join(_REPO, "sdk", "tests"), _HERE]

import satasset_module_cases as cases		# noqa: E402
import tracker_reference as reference		# noqa: E402

REFERENCE = os.path.join(_HERE, "satasset_module.json")
THREADS = 8
# A tick at tempo 125, and the part of it that is measured: past an effect's change and libopenmpt's ramp into it.
TICK = 882
WINDOW_AT, WINDOW = 340, 500
CENTS = 2.0
# A note keyed on again is heard over the end of the one before: its tone is only told from its neighbours'.
CENTS_COARSE = 17.0
LEVEL_DB, SIDES_DB, FLOOR = 0.5, 2.0, 0.012
CHORD = 0.06
LENGTH = 32		# samples: the ticks of a tempo aren't whole, and each side rounds them its own way
MIDDLE_RATE, AMIGA_CLOCK = 8363.0, 3546894.6


def notes_hz(name):
	"""The tones of a chord's notes: 16 points a turn at each format's rate for them."""
	out = []
	for n in cases.CHORDS[name]:
		if name.startswith("mod"):
			rate = AMIGA_CLOCK / cases.make_module.MOD_PERIODS[n - cases.make_module.MOD_FIRST]
		elif name.startswith("s3m"):
			# Scream Tracker 3's periods of C, D, G and A.
			rate = MIDDLE_RATE * 1712 / ({0: 1712, 2: 1524, 7: 1140, 9: 1016}[n % 12] * 2 ** (5 - n // 12))
		else:
			rate = MIDDLE_RATE * 2 ** ((n - 60) / 12)
		out.append(rate / cases.TURN)
	return out


def settled(x, hz):
	"""A tone's level at a window's end, from its two halves: libopenmpt goes from a tick's level to the next in a line."""
	if not hz:
		return 0.0
	half = len(x) // 2
	a, b = reference.amplitude(x[:half], hz), reference.amplitude(x[half:], hz)
	return max(0.0, b + (b - a) * (TICK - WINDOW_AT - 1.5 * half) / half)


def turn_of(x):
	"""The samples of a tone's turn, over the whole stretch: for the loops there and back, whose turns aren't sines."""
	up = [i - x[i] / (x[i + 1] - x[i]) for i in range(len(x) - 1) if x[i] < 0 <= x[i + 1]]
	return (up[-1] - up[0]) / (len(up) - 1)


def measured(name, window, length, clear, level):
	"""A case's measures, [ticks alike, a measure's numbers...] in a list: window(at, count) gives the two sides."""
	if "there and back" in name:
		left, right = window(4 * TICK, 6 * TICK)
		return [[1, round(turn_of([a + b for a, b in zip(left, right)]), 2)]]
	tones = notes_hz(name) if name in cases.CHORDS else None
	out = []
	for tick in range(length // TICK):
		at = tick * TICK + WINDOW_AT
		if not clear(at, WINDOW):
			row = [None]
		else:
			left, right = window(at, WINDOW)
			both = [a + b for a, b in zip(left, right)]
			if tones:
				row = [round(v, 4) for v in reference.amplitudes(both, tones)]
			else:
				hz = reference.tone(both)[0]
				row = [round(hz, 1), round(level(left, hz), 4), round(level(right, hz), 4)]
		if out and out[-1][1:] == row:
			out[-1][0] += 1
		else:
			out.append([1] + row)
	return out


def reference_of(lib, name):
	"""libopenmpt's measures of a case."""
	data = cases.CASES[name]
	left, right, length = reference.render(lib, data, 40)
	return {"module": hashlib.sha256(data).hexdigest()[:16], "length": length,
		"ticks": measured(name, lambda at, n: (left[at:at + n], right[at:at + n]), length, lambda at, n: True, settled)}


def song_of(name, image):
	"""The measures of a case's song."""
	slots = reference.Slots(image)
	times = sorted({e["time"] for e in image.events})

	def window(at, count):
		slots.to(at)
		return slots.window(count)

	return measured(name, window, image.length, lambda at, n: not any(at < t < at + n for t in times),
		lambda x, hz: reference.amplitude(x, hz) if hz else 0.0)


def spread(ticks):
	return [row[1:] for row in ticks for _ in range(row[0])]


def middle(values):
	return sorted(values)[len(values) // 2] if values else 1.0


def decibels(v, top):
	return 20 * math.log10(max(v / top, FLOOR))


def differences(name, want, got):
	"""The ticks where a song isn't its reference, and why."""
	want, got = spread(want), spread(got)
	if "there and back" in name:
		cents = 1200 * math.log2(got[0][0] / want[0][0])
		return [] if abs(cents) < CENTS else [f"a turn of {got[0][0]} samples, {want[0][0]} expected"]
	pairs = [(k, w, g) for k, (w, g) in enumerate(zip(want, got)) if g[0] is not None]
	bad = []
	if name in cases.CHORDS:
		most = max(max(w) for _, w, _ in pairs)
		gain = middle([a / b for _, w, g in pairs for a, b in zip(g, w) if b > most * 0.7])
		for k, w, g in pairs:
			if any(abs(a - b * gain) > CHORD * most * gain for a, b in zip(g, w)):
				bad.append(f"tick {k}: levels {g}, {[round(b * gain, 4) for b in w]} expected")
		return bad
	most = max((max(w[1:]) for _, w, _ in pairs), default=0.0)
	gain = middle([max(g[1:]) / max(w[1:]) for _, w, g in pairs if max(w[1:]) > most * 0.7])
	top = most * gain or 1.0
	coarse = "retrig" in name or "offset" in name
	for k, w, g in pairs:
		left, right = w[1] * gain, w[2] * gain
		if max(left, right, g[1], g[2]) < top * FLOOR:
			continue
		if not w[0] or not g[0] or abs(1200 * math.log2(g[0] / w[0])) > (CENTS_COARSE if coarse else CENTS):
			bad.append(f"tick {k}: {g[0]} Hz, {w[0]} expected")
		elif abs(decibels(max(g[1:]), top) - decibels(max(left, right), top)) > LEVEL_DB \
				and abs(max(g[1:]) - max(left, right)) > 0.004 * top:
			bad.append(f"tick {k}: level {max(g[1:])}, {max(left, right):.4f} expected")
		elif abs(decibels(g[1], top) - decibels(left, top)) > SIDES_DB or abs(decibels(g[2], top) - decibels(right, top)) > SIDES_DB:
			bad.append(f"tick {k}: sides {g[1]} and {g[2]}, {left:.4f} and {right:.4f} expected")
	return bad


def image_of(run, folder, data, *options):
	"""A module through satasset: the run and the song's image, or None."""
	with tempfile.TemporaryDirectory(dir=folder) as d:
		path = os.path.join(d, "module.bin")
		with open(path, "wb") as f:
			f.write(data)
		r = run("song", path, os.path.join(d, "o.c"), os.path.join(d, "o.h"), "song_data", *options)
		if r.returncode != 0:
			return r, None
		with open(os.path.join(d, "o.c"), encoding="utf-8") as f:
			text = f.read()
	try:
		return r, reference.Image(bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})\b", text[text.index("{") + 1:])))
	except (struct.error, KeyError) as e:
		r.stderr += f"its image can't be read: {e}"
		return r, None


# A case's reference against a module that isn't its own: each must fail, or the comparison sees nothing.
CONTROLS = (
	("xm porta up", cases.xm([cases.START, cases.c(fx="1", par=9), cases.c(fx="1", par=8), {}, {}]), "Hz"),
	("mod volume", cases.mod([cases.START, cases.c(fx="C", par=0x20), cases.c(fx="C", par=0x12), cases.c(72, 1), cases.c(72), {}]), "level"),
	("xm pan 16", cases.xm([cases.START, cases.c(fx="E", par=0x81), cases.c(fx="E", par=0x84), cases.c(fx="E", par=0x8F), {}]), "sides"),
	("it note delay", cases.it([cases.START, cases.c(76, 1, None, "S", 0xD4), {}, cases.c(79, 1, None, "S", 0xD7),
		cases.c(77, 1, None, "S", 0xD0), {}]), "Hz"),
	("it past notes cut", cases.it([cases.c(60, 1), {}, cases.c(67, 1), {}, {}, cases.c(fx="S", par=0x70), {}],
		instrument={"fadeout": 48, "nna": 1}), "levels"),
)

# Where the song goes back to at its end, in samples: the row its orders say, or the one after it when a note that still
# sounded at the end goes on over that row's start.
LOOPS = {"xm restart": 18 * TICK, "xm jump": 6 * TICK, "it notes": 0}
# Those whose second time round isn't the first, worked out from their rows by hand: where a play without the loop ends, the
# place a play with it goes back to, the start of the first row that is as it was the time before, and its end; in ticks at
# tempo 125 and in ticks at 90H. The ones whose volume goes down 10 a time are never as they were: they have four
# times round.
AGAIN = {
	"xm another tempo the second time": ((12, 12), (12, 6), (12, 30)),
	"it another tempo the second time": ((12, 12), (12, 6), (12, 30)),
	"it back to another tempo": ((24, 12), (24, 6), (24, 30)),
	"it quieter each time": ((18, 0), (54, 0), (72, 0)),
	"it silent and never the same": ((18, 0), (54, 0), (72, 0)),
}
# Those that never are: those two, and the notes that go on for ever under the new ones, more each time.
NEVER_THE_SAME = ("it quieter each time", "it silent and never the same", "it new note action: continue", "it new note action by S74")
# And some that are the same every time, whose song holds them once.
ONE_ROUND = ("s3m notes", "it notes")


def _at_row(kind, fx, par, **more):
	"""A module whose third row's second channel has an effect."""
	cells = {(0, 0): cases.c(60, 1), (3, 1): cases.c(fx=fx, par=par)}
	pattern = [cases.make_module.rows(64, {}), cases.make_module.rows(64, cells)]
	tone = {"name": "tone", "data": cases.TONE8 if kind == "mod" else cases.TONE16, "bits": 8 if kind == "mod" else 16,
		"loop": (0, 128)}
	first = [{"name": "tone", "samples": [tone]}] if kind == "xm" else [tone]
	return getattr(cases.make_module, f"{kind}_bytes")(first, pattern, (1,), **more)


REFUSED_EFFECTS = tuple((kind, fx, par, f"{fx}{par:02X}") for kind, fx, par in (
	("mod", "E", 0x02), ("mod", "E", 0x31), ("mod", "E", 0x53), ("mod", "E", 0xF1), ("mod", "F", 0x00),
	("xm", "E", 0x31), ("xm", "E", 0x53), ("xm", "X", 0x31), ("xm", "F", 0x00),
	("s3m", "S", 0x11), ("s3m", "S", 0x21), ("s3m", "S", 0x33), ("s3m", "S", 0xA1), ("s3m", "Z", 0x10), ("s3m", "X", 0xA4),
	("it", "S", 0x11), ("it", "S", 0x33), ("it", "S", 0x91), ("it", "Z", 0x10)))


def refusals():
	"""(what, module, options, code, texts the message must have)."""
	c, it, xm, s3m = cases.c, cases.it, cases.xm, cases.s3m
	for kind, fx, par, name in REFUSED_EFFECTS:
		yield f"{kind}'s {name}", _at_row(kind, fx, par), (), 1, ("module.bin", "order 0, pattern 1, row 3, channel 2", f"effect {name}")
	tone = {"name": "tone", "data": cases.TONE16, "bits": 16, "loop": (0, 128)}
	four = cases.make_module.it_bytes([tone], [cases.make_module.rows(4, {(0, i): c(60 + i, 1) for i in range(4)})], (0,))
	yield "four channels in 3 voices", four, ("--voices", "3"), 1, ("order 0, pattern 0, row 0, channel 4", "3")
	yield "four channels in 4 voices (the control)", four, ("--voices", "4"), 0, ()
	yield "33 voices", four, ("--voices", "33"), 2, ("--voices",)
	yield "a module with a SoundFont", four, ("--soundfont", "no.sf2"), 2, ("--soundfont",)
	yield "a sustain loop", it([c(60, 1)], samples=[dict(tone, sustain_loop=(0, 64))]), (), 1, ("sample 1 (tone)",)
	yield "a filter", it([c(60, 1)], instrument={"filter": True, "cutoff": 0xC0}), (), 1, ("instrument 1 (tone)", "filter")
	yield "a volume at random", it([c(60, 1)], instrument={"random": 20}), (), 1, ("instrument 1 (tone)", "random")
	two = cases.make_module.xm_bytes([{"name": "one", "samples": [tone]}, {"name": "two", "samples": [dict(tone)]}],
		[cases.make_module.rows(4, {(0, 0): c(60, 1), (2, 0): c(None, 2)})], (0,))
	yield "another instrument under a note", two, (), 1, ("order 0, pattern 0, row 2, channel 1", "instrument 2 without a note")
	yield "an AdLib voice", s3m([c(60, 1)], samples=[dict(tone, type=2)]), (), 1, ("instrument 1 (tone)", "AdLib")
	yield "text", b"this is no module" * 100, (), 2, ("no MOD, XM, S3M or IT",)


def refusal_checks(run, folder, fails):
	for what, data, options, code, texts in refusals():
		r, _ = image_of(run, folder, data, *options)
		if r.returncode != code:
			fails.append(f"module {what}: exit {r.returncode}, expected {code}: {r.stderr.strip()}")
		for text in texts:
			if text not in r.stderr:
				fails.append(f"module {what}: its message has no {text!r}: {r.stderr.strip()}")


def damage_checks(run, folder, fails):
	"""A module cut short or with bytes changed is converted or refused, and never more than that."""
	rng = random.Random(707)
	jobs = []
	for name in ("mod notes", "xm envelope", "s3m notes", "it envelope", "it packed 16 bits, 2.15", "it packed 8 bits, 2.14"):
		data = cases.CASES[name]
		for _ in range(12):
			jobs.append((f"{name} cut", data[:rng.randrange(40, len(data))]))
			spoilt = bytearray(data)
			for _ in range(8):
				spoilt[rng.randrange(len(spoilt))] = rng.randrange(256)
			jobs.append((f"{name} spoilt", bytes(spoilt)))
	with concurrent.futures.ThreadPoolExecutor(THREADS) as pool:
		for (what, _), (r, _) in zip(jobs, pool.map(lambda job: image_of(run, folder, job[1]), jobs)):
			if r.returncode not in (0, 1, 2):
				fails.append(f"module {what}: exit {r.returncode}")


def check(run, folder, live=None, only=""):
	"""Every check; run(*args) runs satasset. live: the library, to measure its render now."""
	fails = []
	with open(REFERENCE, encoding="utf-8") as f:
		kept = json.load(f)["cases"]
	names = [n for n in cases.CASES if only in n]

	def one(name):
		r, image = image_of(run, folder, cases.CASES[name])
		if image is None:
			return [f"module {name}: exit {r.returncode}: {r.stderr.strip()}"]
		want = reference_of(live, name) if live else kept.get(name)
		if not want or want["module"] != hashlib.sha256(cases.CASES[name]).hexdigest()[:16]:
			return [f"module {name}: satasset_module.json has no reference of this module: --write it"]
		if abs(image.length - want["length"]) > LENGTH:
			return [f"module {name}: it lasts {image.length} samples, {want['length']} expected"]
		if ("isn't the same" in r.stderr) != (name in NEVER_THE_SAME):
			return [f"module {name}: only one that is never the same twice must say so: {r.stderr.strip()}"]
		if name in LOOPS and image.loop != LOOPS[name]:
			return [f"module {name}: it goes back to {image.loop}, {LOOPS[name]} expected"]
		if name in AGAIN:
			due = [round(a * TICK + b * TICK * 125 / 0x90) for a, b in AGAIN[name]]
			if [image.once, image.loop, image.events[-1]["time"]] != due:
				return [f"module {name}: once, back and end are {image.once}, {image.loop} and {image.events[-1]['time']}, {due} expected"]
		elif image.once and name in ONE_ROUND:
			return [f"module {name}: it has a second time round, and none is expected"]
		bad = differences(name, want["ticks"], song_of(name, image))
		return [f"module {name}: {len(bad)} ticks: " + "; ".join(bad[:3])] if bad else []

	with concurrent.futures.ThreadPoolExecutor(THREADS) as pool:
		for bad in pool.map(one, names):
			fails += bad
	for name, data, why in CONTROLS:
		r, image = image_of(run, folder, data)
		bad = differences(name, kept[name]["ticks"], song_of(name, image)) if image else []
		if not bad or why not in bad[0]:
			fails.append(f"module control {name}: another module passes for it, or fails for something else: {bad[:1]}")
	refusal_checks(run, folder, fails)
	damage_checks(run, folder, fails)
	return fails


def write(lib):
	with concurrent.futures.ThreadPoolExecutor(THREADS) as pool:
		made = dict(zip(cases.CASES, pool.map(lambda n: reference_of(lib, n), cases.CASES)))
	with open(REFERENCE, "w", encoding="utf-8", newline="\n") as f:
		f.write('{\n"library": "libopenmpt %s",\n"cases": {\n' % reference.openmpt_version(lib))
		f.write(",\n".join(json.dumps(n) + ": " + json.dumps(v, separators=(",", ":")) for n, v in made.items()))
		f.write("\n}\n}\n")


def main():
	args = sys.argv[1:]
	live, new = "--live" in args, "--write" in args
	rest = [a for a in args if a not in ("--live", "--write")]
	if not rest:
		sys.exit(__doc__)
	lib = reference.openmpt() if live or new else None
	if (live or new) and not lib:
		sys.exit("satasset_module: this machine has no libopenmpt")
	if new:
		write(lib)
	with tempfile.TemporaryDirectory() as folder:
		fails = check(lambda *a: subprocess.run([os.path.abspath(rest[0]), *a], capture_output=True, text=True), folder, lib if live else None,
			rest[1] if len(rest) > 1 else "")
	for f in fails:
		print("FAIL " + f)
	print("satasset_module: " + (f"{len(fails)} failures" if fails else f"all checks pass ({len(cases.CASES)} modules)"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
