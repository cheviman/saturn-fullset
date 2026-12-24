"""
    Name:         satasset_module_cases.py
    Description:  The modules satasset_module.py converts (#707): one of each effect the song format carries in each of the
                  four formats, on one channel and a sine, so that what an effect does is the tone's pitch and level at
                  each tick; and the ones it refuses.
    Version:      0.1.0
    Created:      24-12-2026
    Modified:     24-12-2026
    Author:       Sebastian Toyos

    The modules are made here with sdk/tests/tracker/make_module.py's writers, from the cells below: no music of anyone
    else's.
"""

import importlib.util
import math
import os

_REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
_spec = importlib.util.spec_from_file_location("make_module", os.path.join(_REPO, "sdk", "tests", "tracker", "make_module.py"))
make_module = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(make_module)

# The sample: a sine of 16 points a turn, looped, so note 72 is 1045 Hz.
TURN = 16
TONE16 = make_module.sine(TURN * 8, 8, 30000)
TONE8 = make_module.sine(TURN * 8, 8, 120)


def tones(turns, points, full):
	"""A stretch of that many points for each number of turns."""
	return [x for t in turns for x in make_module.sine(points, t, full)]


# One whose tone changes every 1024 points, more than a row of note 60's: a sample offset is heard as the tone it starts in.
STEPS = (32, 64, 128, 96)
STEPS16, STEPS8 = tones(STEPS, 1024, 30000), tones(STEPS, 1024, 120)
# One whose tone changes at every tick of note 81's: which tick a note was keyed on again at is heard.
RUN = (20, 26, 34, 44, 57, 74, 90, 110)
RUN16, RUN8 = tones(RUN, 562, 30000), tones(RUN, 562, 120)
# Half a turn of a cosine, which a loop there and back makes whole.
HALF16 = [round(30000 * math.cos(math.pi * (i + 0.5) / 16)) for i in range(16)]
HALF8 = [round(120 * math.cos(math.pi * (i + 0.5) / 16)) for i in range(16)]
N = 72


def c(note=None, ins=None, vol=None, fx=None, par=None):
	"""A cell: only what is given."""
	cell = {}
	if note is not None:
		cell["note"] = note
	if ins is not None:
		cell["ins"] = ins
	if vol is not None:
		cell["vol"] = vol
	if fx is not None:
		cell["fx"] = fx
		cell["par"] = par or 0
	return cell


def one(cells):
	"""A pattern of one channel's cells."""
	return [{0: cell} if cell else {} for cell in cells]


def mod(cells, orders=(0,), samples=None, patterns=None, **more):
	"""A MOD's patterns have 64 rows: the last cell breaks to the next order, so the song ends there."""
	made = []
	for p in patterns or [cells]:
		p = list(p) + [c(fx="D", par=0)] if len(p) < 64 else p
		made.append(one(p))
	return make_module.mod_bytes(samples or [{"name": "tone", "data": TONE8, "loop": (0, len(TONE8))}], made, orders, **more)


def xm(cells, orders=(0,), instrument=None, patterns=None, samples=None, **more):
	ins = {"name": "tone", "samples": samples or [{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, len(TONE16))}]}
	ins.update(instrument or {})
	return make_module.xm_bytes([ins], [one(p) for p in patterns or [cells]], orders, channels=2, **more)


def s3m(cells, orders=(0,), samples=None, patterns=None, **more):
	made = [one(list(p) + ([c(fx="C", par=0)] if len(p) < 64 else [])) for p in patterns or [cells]]
	return make_module.s3m_bytes(samples or [{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, len(TONE16)),
		"rate": 8363}], made, orders, **more)


def it(cells, orders=(0,), samples=None, instrument=None, patterns=None, **more):
	samples = samples or [{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, len(TONE16))}]
	instruments = [dict({"name": "tone", "sample": 1}, **instrument)] if instrument is not None else None
	return make_module.it_bytes(samples, [one(p) for p in patterns or [cells]], orders, instruments, **more)


R = {}		# the rest of a pattern: an empty row
START = c(N, 1)


def both(fx_mod, par, before=(), after=(R, R)):
	"""The cells of an effect after a note, twice, then empty rows."""
	return [START, *before, c(fx=fx_mod, par=par), c(fx=fx_mod, par=par), *after]


CASES = {}


def case(name, data):
	assert name not in CASES, name
	CASES[name] = data


# The MOD's and the XM's: the same letters. note: the note the effect is on.
for kind, make in (("mod", mod), ("xm", xm)):
	def add(name, cells, **more):
		case(f"{kind} {name}", make(cells, **more))
	add("notes", [c(60, 1), c(64), c(67, 1), R, c(81, 1), R])
	add("arpeggio", both("0", 0x47))
	add("arpeggio after a slide", [START, c(fx="1", par=3), c(fx="0", par=0x47), R, c(fx="1", par=6), c(fx="0", par=0x47), R])
	add("vibrato over notes", [START, c(fx="4", par=0x46), c(74, 1, None, "4", 0), c(76, None, None, "4", 0), c(77, 1), c(fx="4", par=0), R])
	add("tremolo ramp after a vibrato", [c(N, 1, None, "C", 0x20), c(fx="4", par=0x86), c(fx="E", par=0x71), c(fx="7", par=0x46), c(fx="7", par=0x46), R])
	add("porta up", both("1", 0x08))
	add("porta up, then none given", [START, c(fx="1", par=8), c(fx="1", par=0), R])
	add("porta down", both("2", 0x08))
	add("tone porta", [START, c(76, None, None, "3", 6), c(fx="3", par=0), c(fx="3", par=0), c(fx="3", par=0), c(69, 1, None, "3", 0x20), R])
	add("vibrato", both("4", 0x48, after=(c(fx="4", par=0), R, R)))
	add("tone porta and volume", [START, c(79, None, None, "3", 4), c(fx="5", par=0x03), c(fx="5", par=0x20), R])
	add("vibrato and volume", [START, c(fx="4", par=0x46), c(fx="6", par=0x04), c(fx="6", par=0x20), R])
	add("tremolo", [c(N, 1, None, "C", 0x28)] + both("7", 0x48)[1:])
	add("pan", [START, c(fx="8", par=0), c(fx="8", par=0x40), c(fx="8", par=0xC0), c(fx="8", par=0xFF)])
	add("volume slide", [START, c(fx="A", par=0x03), c(fx="A", par=0x03), c(fx="A", par=0x20), c(fx="A", par=0), R])
	add("volume", [START, c(fx="C", par=0x20), c(fx="C", par=0x10), c(N, 1), c(N), R])
	add("fine porta", [START, c(fx="E", par=0x14), c(fx="E", par=0x24), c(fx="E", par=0x2F), R])
	add("vibrato waves", [START, c(fx="E", par=0x41), c(fx="4", par=0x46), c(fx="4", par=0x46), c(fx="E", par=0x42), c(fx="4", par=0x46), c(fx="4", par=0x46), R])
	add("pattern loop", [START, c(fx="E", par=0x60), c(76), c(79, None, None, "E", 0x62), c(N), R])
	add("tremolo waves", [c(N, 1, None, "C", 0x20), c(fx="E", par=0x71), c(fx="7", par=0x46), c(fx="7", par=0x46), c(fx="E", par=0x72), c(fx="7", par=0x46), c(fx="7", par=0x46), R])
	add("pan 16", [START, c(fx="E", par=0x80), c(fx="E", par=0x84), c(fx="E", par=0x8F), R])
	add("fine volume", [START, c(fx="E", par=0xB8), c(fx="E", par=0xA4), R])
	add("note cut", [c(N, 1, None, "E", 0xC3), R, START, c(fx="E", par=0xC0), R])
	add("note delay", [START, c(76, 1, None, "E", 0xD3), R, c(79, 1, None, "E", 0xD7), R])
	add("pattern delay", [START, c(fx="E", par=0xE2), c(76), c(fx="A", par=2), R])
	add("speed and tempo", [START, c(76, 1, None, "F", 3), c(77), c(79, None, None, "F", 0x80), c(N, None, None, "F", 6), R])
	add("jump", None, patterns=[[START, c(76, 1, None, "B", 2)], [c(60, 1)], [c(79, 1), R]], orders=(0, 1, 2))
	add("break", None, patterns=[[START, c(76, 1, None, "D", 0x02)], [c(60, 1), c(62), c(64), c(65), R]], orders=(0, 1))
	steps = {"samples": [{"name": "steps", "data": STEPS8, "loop": (0, len(STEPS8))}]} if kind == "mod" else \
		{"samples": [{"name": "steps", "data": STEPS16, "bits": 16, "loop": (0, len(STEPS16))}]}
	add("offset", [c(60, 1), c(60, 1, None, "9", 4), c(60, 1, None, "9", 8), R], **steps)

for kind, make, body, bits in (("mod", mod, RUN8, 8), ("xm", xm, RUN16, 16)):
	case(f"{kind} retrig plain", make([c(81, 1), c(fx="E", par=0x92), c(81, 1), c(81, 1, None, "E", 0x93), R],
		samples=[{"name": "run", "data": body, "bits": bits}]))
case("mod finetune", mod([START, R], samples=[{"name": "tone", "data": TONE8, "loop": (0, len(TONE8)), "finetune": 5}]))
case("mod slide to the top", mod([c(81, 1), c(fx="1", par=0x10), c(fx="1", par=0x10), c(fx="1", par=0x10), R]))
# Ones that end at another tempo or volume than they start with: the second time round isn't the first.
for name, make, letter in (("mod", mod, "F"), ("xm", xm, "F"), ("s3m", s3m, "T"), ("it", it, "T")):
	case(f"{name} another tempo the second time", make([START, c(76), c(fx=letter, par=0x90), R]))
case("it back to another tempo", it([START, c(76), c(79), c(fx="T", par=0x90), c(fx="B", par=1)], patterns=[[START, R],
	[c(76, 1), c(79), c(fx="T", par=0x90), c(fx="B", par=1)]], orders=(0, 1)))
# One whose later times round have no event of their own: only the marks of its loop and of a single play's end are there.
case("it silent and never the same", it([c("cut"), c(fx="W", par=0x02), R], global_volume=64))
case("it quieter each time", it([START, c(fx="W", par=0x02), R], global_volume=64))
case("mod slide to the bottom", mod([c(50, 1), c(fx="2", par=0x10), c(fx="2", par=0x10), c(fx="2", par=0x10), R]))
case("xm global volume", xm([START, c(fx="G", par=0x20), c(fx="H", par=0x03), c(fx="H", par=0x20), c(fx="H", par=0), R]))
case("xm key off", xm([START, c("off"), R, START, c(fx="K", par=3), R]))
ENVELOPE = {"volume_env": {"points": [(0, 64), (6, 16), (12, 48), (20, 0)], "sustain": 2}, "fadeout": 1000}
case("xm envelope", xm([START, R, R, R, c("off"), R, R, R, R], instrument=ENVELOPE))
case("xm envelope, instrument alone", xm([START, R, R, c("off"), c(None, 1), R, R], instrument=ENVELOPE))
case("xm envelope position", xm([START, R, R, c(fx="L", par=3), R, R], instrument=ENVELOPE))
case("xm envelope loop", xm([START, R, R, R, R, c("off"), R, R, R], instrument={"volume_env": {"points": [(0, 64), (4, 20), (10, 50)], "loop": (1, 2)}, "fadeout": 1500}))
case("xm fadeout", xm([START, R, c("off"), R, R, R], instrument={"volume_env": {"points": [(0, 64), (100, 64)]}, "fadeout": 2000}))
case("xm pan envelope", xm([START, R, R, c(fx="8", par=0x30), R, R], instrument={"pan_env": {"points": [(0, 32), (8, 64), (16, 0), (24, 32)], "loop": (0, 3)}}))
case("xm instrument vibrato", xm([START, R, R, R, R, R], instrument={"vibrato": (0, 0, 8, 16)}))
case("xm instrument vibrato, swept", xm([START, R, R, R, R, R], instrument={"vibrato": (0, 16, 15, 16)}))
for wave, name in ((1, "square"), (2, "ramp down"), (3, "ramp up")):
	case(f"xm instrument vibrato, {name}", xm([START] + [R] * 5, instrument={"vibrato": (wave, 0, 8, 16)}))
case("xm instrument vibrato, amiga", xm([START] + [R] * 5, instrument={"vibrato": (0, 0, 15, 16)}, linear=False))
case("xm instrument vibrato, released", xm([START, R, c("off"), R, R, R], instrument={"vibrato": (0, 40, 15, 16), "volume_env": {"points": [(0, 64), (100, 64)]}, "fadeout": 100}))
case("xm amiga notes, tuned", xm([c(62 + i, 1) for i in range(12)], linear=False, samples=[{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128), "finetune": 24}]))
case("xm pan slide", xm([START, c(fx="P", par=0x08), c(fx="P", par=0x30), c(fx="P", par=0), R]))
case("xm retrig", xm([c(N, 1, 0x50), c(fx="R", par=0x22), c(fx="R", par=0), R, c(N, 1, None, "R", 0x03), R]))
case("xm retrig, the ticks", xm([c(81, 1), c(fx="R", par=0x02), c(fx="R", par=0x03), c(81, 1), c(81, 1, None, "R", 0x04), c(fx="R", par=0), R], samples=[{"name": "run", "data": RUN16, "bits": 16}]))
case("xm tremor", xm([START, c(fx="T", par=0x12), c(fx="T", par=0x12), c(fx="T", par=0), R, c(74), R, c(fx="T", par=0x12), R, c(vol=0x40), R, c(fx="T", par=0x12), R, c(76, 1), R]))
case("xm extra fine porta", xm([START, c(fx="X", par=0x1F), c(fx="X", par=0x2F), c(fx="X", par=0x20), R]))
case("xm volume column", xm([c(N, 1, 0x30), c(vol=0x62), c(vol=0x74), c(vol=0x88), c(vol=0x94), R]))
case("xm volume column pan", xm([c(N, 1, 0xC3), c(vol=0xD4), c(vol=0xE8), R]))
case("xm volume column vibrato", xm([START, c(vol=0xA4), c(vol=0xB6), c(vol=0xB0), R]))
case("xm volume column tone porta", xm([START, c(79, None, 0xF1), c(vol=0xF0), R]))
case("xm amiga periods", xm([c(60, 1), c(64), c(fx="1", par=8), c(fx="2", par=6), c(fx="0", par=0x37), c(fx="4", par=0x48), R], linear=False))
case("xm tuned", xm([c(60, 1), R], samples=[{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128), "relative": 7, "finetune": 40, "pan": 0x40}]))
case("xm 8 bits, there and back", xm([c(60, 1), R], samples=[{"name": "half", "data": HALF8, "loop": (0, 16), "pingpong": True}]))
case("xm restart", xm([START, c(76, 1)], patterns=[[START, c(76, 1)], [c(60, 1), c(64, 1)]], orders=(0, 1), restart=1))

# The S3M's and the IT's.
for kind, make in (("s3m", s3m), ("it", it)):
	def add(name, cells, **more):
		case(f"{kind} {name}", make(cells, **more))
	add("notes", [c(60, 1), c(64), c(67, 1), c(vol=32), c(81, 1), c("cut"), R])
	add("volume slide", [START, c(fx="D", par=0x03), c(fx="D", par=0), c(fx="D", par=0x20), c(fx="D", par=0xF8), c(fx="D", par=0x4F), c(fx="D", par=0x0F), R])
	add("volume slide both ways", [c(N, 1, 40), c(fx="D", par=0x23), R])
	add("volume slide F0", [c(N, 1, 0), c(fx="D", par=0xF0), R])
	add("porta", [START, c(fx="E", par=0x08), c(fx="F", par=0x10), c(fx="F", par=0), R])
	add("fine porta", [START, c(fx="E", par=0xF8), c(fx="F", par=0xF4), c(fx="E", par=0xEF), c(fx="F", par=0xEA), R])
	add("tone porta", [START, c(76, None, None, "G", 6), c(fx="G", par=0), c(fx="G", par=0), c(69, 1, None, "G", 0x20), R])
	add("vibrato", both("H", 0x48, after=(c(fx="H", par=0), R, R)))
	add("fine vibrato", both("U", 0x4F))
	add("tremor", [START, c(fx="I", par=0x12), c(fx="I", par=0x12), c(fx="I", par=0), R])
	add("arpeggio", both("J", 0x47, after=(c(fx="J", par=0), R)))
	add("arpeggio after a slide", [START, c(fx="F", par=3), c(fx="J", par=0x47), R, c(fx="F", par=6), c(fx="J", par=0x47), R])
	add("arpeggio after a tone porta", [START, c(76, None, None, "G", 0x10), c(fx="J", par=0x47), R])
	add("vibrato over notes", [START, c(fx="H", par=0x46), c(74, 1, None, "H", 0), c(76, None, None, "H", 0), c(77, 1), c(fx="H", par=0), R])
	add("vibrato and volume", [START, c(fx="H", par=0x46), c(fx="K", par=0x04), c(fx="K", par=0x20), R])
	add("tone porta and volume", [START, c(79, None, None, "G", 4), c(fx="L", par=0x03), c(fx="L", par=0x20), R])
	add("offset", [c(60, 1), c(60, 1, None, "O", 4), c(60, 1, None, "O", 8), c(60, 1, None, "O", 0), R], samples=[{"name": "steps", "data": STEPS16, "bits": 16, "loop": (0, len(STEPS16))}])
	add("retrig", [c(N, 1, 32), c(fx="Q", par=0x92), c(fx="Q", par=0), R, c(N, 1, None, "Q", 0x03), R])
	add("retrig, the ticks", [c(81, 1), c(fx="Q", par=0x02), c(fx="Q", par=0x03), c(81, 1), c(81, 1, None, "Q", 0x04), c(fx="Q", par=0), R], samples=[{"name": "run", "data": RUN16, "bits": 16}])
	add("tremolo", [c(N, 1, 32)] + both("R", 0x48)[1:])
	add("vibrato waves", [START, c(fx="S", par=0x31), c(fx="H", par=0x46), c(fx="H", par=0x46), c(fx="S", par=0x32), c(fx="H", par=0x46), c(fx="H", par=0x46), R])
	add("tremolo waves", [c(N, 1, 32), c(fx="S", par=0x41), c(fx="R", par=0x46), c(fx="S", par=0x42), c(fx="R", par=0x46), R])
	add("pan", [START, c(fx="S", par=0x80), c(fx="S", par=0x84), c(fx="S", par=0x8F), c(fx="X", par=0x20), R])
	add("pattern loop", [START, c(fx="S", par=0xB0), c(76), c(79, None, None, "S", 0xB2), c(N), R])
	add("note cut", [c(N, 1, None, "S", 0xC3), R, START, c(fx="S", par=0xC0), R])
	add("note delay", [START, c(76, 1, None, "S", 0xD3), R, c(79, 1, None, "S", 0xD7), c(77, 1, None, "S", 0xD0), R])
	add("pattern delay", [START, c(fx="S", par=0xE2), c(76), c(fx="D", par=2), R])
	add("speed and tempo", [START, c(76, 1, None, "A", 3), c(77), c(79, None, None, "T", 0x80), c(N, None, None, "A", 6), R])
	add("global volume", [START, c(fx="V", par=0x20), c(fx="V", par=0x40), R])
	add("jump", None, patterns=[[START, c(76, 1, None, "B", 2)], [c(60, 1)], [c(79, 1), R]], orders=(0, 1, 2))
	add("break", None, patterns=[[START, c(76, 1, None, "C", 0x02)], [c(60, 1), c(62), c(64), c(65), R]], orders=(0, 1))
	add("one memory", [START, c(fx="D", par=0x02), c(fx="E", par=0), c(fx="J", par=0x37), c(fx="D", par=0), R])

case("s3m tuned, 8 bits", s3m([c(60, 1), R], samples=[{"name": "tone", "data": TONE8, "loop": (0, 128), "rate": 11025}]))
case("s3m fast volume slides", s3m([START, c(fx="D", par=0x03), c(fx="D", par=0x03), R], flags=64))
case("s3m delayed fine slide", s3m([START, c(fx="S", par=0xE2), c(fx="D", par=0xF4), R]))

case("it linear off", it([c(60, 1), c(64), c(fx="F", par=8), c(fx="E", par=6), c(fx="J", par=0x37), c(fx="H", par=0x48), R], linear=False))
case("it old effects", it([START, c(fx="H", par=0x46), c(fx="H", par=0x46), c(fx="R", par=0x46), c(fx="I", par=0x12), R], old_effects=True))
case("it compatible porta", it([START, c(fx="E", par=0x08), c(79, None, None, "G", 0), c(79, None, None, "G", 5), c(fx="F", par=0), R], compatible=True))
case("it shared porta", it([START, c(fx="E", par=0x08), c(79, None, None, "G", 0), c(79, None, None, "G", 5), c(fx="F", par=0), R]))
case("it channel volume", it([START, c(fx="M", par=0x20), c(fx="N", par=0x04), c(fx="N", par=0x20), c(fx="N", par=0xF8), c(fx="N", par=0x0F), R]))
case("it pan slide", it([START, c(fx="P", par=0x20), c(fx="P", par=0x08), c(fx="P", par=0xF8), c(fx="X", par=0xFF), R]))
case("it global slide", it([START, c(fx="V", par=0x80), c(fx="W", par=0x04), c(fx="W", par=0x20), c(fx="W", par=0xF8), c(fx="W", par=0x0F), R]))
case("it panbrello", it([START, c(fx="Y", par=0x48), c(fx="Y", par=0x48), R, c(N), c(N, 1), c(fx="S", par=0x51), c(fx="Y", par=0x88), c(fx="S", par=0x52), c(fx="Y", par=0xF8), c(fx="X", par=0x40), R]))
case("it tempo slides", it([START, c(76, None, None, "T", 0x14), c(77, None, None, "T", 0x08), c(79, None, None, "T", 0), c(N), R]))
case("it tick delay", it([START, c(76, None, None, "S", 0x63), c(77), R]))
case("it volume column", it([c(N, 1, 40), c(vol=65 + 8), c(vol=75 + 4), c(vol=85 + 3), c(vol=95 + 2), c(vol=95), R]))
case("it volume column pitch", it([START, c(vol=105 + 2), c(vol=115 + 4), c(79, None, 193 + 4), c(vol=193), R]))
case("it volume column vibrato and pan", it([START, c(fx="H", par=0x44), c(vol=203 + 6), c(vol=128), c(vol=192), c(vol=140), R]))
case("it high offset", it([c(60, 1), c(60, 1, None, "S", 0xA0), c(60, 1, None, "O", 0x20), R], samples=[{"name": "steps", "data": STEPS16, "bits": 16, "loop": (0, len(STEPS16))}]))
case("it sample settings", it([c(60, 1), R, c(64), R], samples=[{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128), "volume": 48, "global_volume": 32, "rate": 11025, "pan": 16}]))
case("it there and back", it([c(60, 1), R], samples=[{"name": "half", "data": HALF16, "bits": 16, "loop": (0, 16), "pingpong": True}]))
case("it sample vibrato", it([START] + [R] * 7, samples=[{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128), "vibrato": (24, 16, 255, 0)}]))
case("it sample vibrato, swept", it([START] + [R] * 7, samples=[{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128), "vibrato": (24, 32, 60, 0)}]))
for packed in (1, 2):
	case(f"it packed 8 bits, 2.1{3 + packed}", it([c(60, 1), R], samples=[{"name": "tone", "data": TONE8, "bits": 8, "loop": (0, 128), "packed": packed}]))
	case(f"it packed 16 bits, 2.1{3 + packed}", it([c(60, 1), R], samples=[{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128), "packed": packed}]))
IT_ENVELOPE = {"volume_env": {"points": [(0, 64), (6, 16), (12, 48), (20, 0)], "sustain": (1, 2)}, "fadeout": 40}
case("it envelope", it([START, R, R, R, R, c("off"), R, R, R], instrument=IT_ENVELOPE))
case("it envelope, note fade", it([START, R, c("fade"), R, R, R], instrument={"fadeout": 64}))
case("it envelope, note off", it([START, R, c("off"), R, R, R], instrument={"fadeout": 64}))
case("it envelope loop", it([START, R, R, R, R, c("off"), R, R, R], instrument={"volume_env": {"points": [(0, 64), (4, 20), (10, 50)], "loop": (1, 2)}, "fadeout": 60}))
case("it envelope over", it([START, R, R, R, R, R], instrument={"volume_env": {"points": [(0, 64), (10, 32)]}, "fadeout": 100}))
case("it pan envelope", it([START, R, R, c(fx="X", par=0x30), R, R], instrument={"pan_env": {"points": [(0, 0), (8, 32), (16, -32), (24, 0)], "loop": (0, 3)}}))
case("it pitch envelope", it([START, R, R, R], instrument={"pitch_env": {"points": [(0, 0), (8, 8), (16, -8), (24, 0)]}}))
case("it instrument settings", it([START, R, c(60, 1), R], instrument={"volume": 64, "pan": 48, "pps": 16, "ppc": 60}))
case("it envelopes off and on", it([START, R, c(fx="S", par=0x77), R, c(fx="S", par=0x78), R, R], instrument=IT_ENVELOPE))
case("it pan envelope off and on", it([START, R, c(fx="S", par=0x79), R, c(fx="S", par=0x7A), R, R], instrument={"pan_env": {"points": [(0, 0), (8, 32), (16, -32), (24, 0)], "loop": (0, 3)}}))
case("it pitch envelope off and on", it([START, R, c(fx="S", par=0x7B), R, c(fx="S", par=0x7C), R, R], instrument={"pitch_env": {"points": [(0, 0), (8, 8), (16, -8), (24, 0)], "loop": (0, 3)}}))
case("it sample vibrato, its ramp", it([START] + [R] * 7, samples=[{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128), "vibrato": (24, 32, 255, 1)}]))
case("it sample vibrato, its square", it([START] + [R] * 7, samples=[{"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128), "vibrato": (24, 32, 255, 2)}]))
case("it sample mode note off", it([START, R, c("off"), R, START, R, c("fade"), R]))

# Notes that sound together: the ones a case has, whose levels are looked at apart.
CHORDS = {}


def chord(name, notes, data):
	case(name, data)
	CHORDS[name] = notes


_FADE = {"fadeout": 48}
for nna, name in enumerate(("cut", "continue", "note off", "fade")):
	chord(f"it new note action: {name}", (60, 67, 74), it([c(60, 1), R, c(67, 1), R, c(74, 1), R, R, R], instrument=dict(_FADE, nna=nna)))
	if nna:
		chord(f"it new note action by S7{2 + nna}", (60, 67), it([c(60, 1, None, "S", 0x72 + nna), R, c(67, 1), R, R], instrument=dict(_FADE, nna=0)))
for x, name in enumerate(("cut", "off", "fade")):
	chord(f"it past notes {name}", (60, 67), it([c(60, 1), R, c(67, 1), R, c(fx="S", par=0x70 + x), R, R], instrument=dict(_FADE, nna=1)))
	chord(f"it duplicate note, {name}", (60, 67), it([c(60, 1), R, c(67, 1), R, c(60, 1), R, R], instrument=dict(_FADE, nna=1, dct=1, dca=x)))
	chord(f"it duplicate sample, {name}", (60, 67, 74), it([c(60, 1), R, c(67, 1), R, c(74, 1), R, R], instrument=dict(_FADE, nna=1, dct=2, dca=x)))
	chord(f"it duplicate instrument, {name}", (60, 67, 74), it([c(60, 1), R, c(67, 1), R, c(74, 1), R, R], instrument=dict(_FADE, nna=1, dct=3, dca=x)))
_TONE = {"name": "tone", "data": TONE16, "bits": 16, "loop": (0, 128)}
_HIGH = {"name": "high", "data": make_module.sine(128, 16, 20000), "bits": 16, "loop": (0, 128), "volume": 40}
case("xm samples by note", xm([c(60, 1), R, c(72, 1), R, c(59, 1), R], samples=[_TONE, _HIGH], instrument={"map": [0] * 60 + [1] * 36}))
case("it samples by note", it([c(60, 1), R, c(72, 1), R, c(59, 1), R], samples=[_TONE, _HIGH],
	instrument={"map": [(n, 1) if n < 72 else (n - 5, 2) for n in range(120)]}))
# An instrument alone, twice, each with another sample: the note goes on in the new one.
for name, instruments in (("instruments", [{"name": "tone", "sample": 1}, {"name": "high", "sample": 2, "pps": 16, "ppc": 60}]), ("samples", None)):
	case(f"it {name} alone, one after another", make_module.it_bytes([_TONE, _HIGH],
		[one([c(60, 1), R, c(None, 2), R, c(None, 1), R, c(None, 2), R])], (0,), instruments))
for kind, make in (("mod", mod), ("xm", xm), ("s3m", s3m), ("it", it)):
	tone = {"name": "tone", "data": TONE8 if kind == "mod" else TONE16, "bits": 8 if kind == "mod" else 16, "loop": (0, 128)}
	four = make_module.mod_bytes if kind == "mod" else getattr(make_module, f"{kind}_bytes")
	first = [{"name": "tone", "samples": [tone]}] if kind == "xm" else [tone]
	cells = {(0, 0): c(60, 1), (1, 1): c(67, 1), (2, 2): c(74, 1), (3, 3): c(81, 1), (4, 1): c(vol=0x20) if kind != "mod" else c(fx="C", par=0x10),
		(5, 0): c(fx="D" if kind in ("mod", "xm") else "C", par=0)}
	chord(f"{kind} four channels", (60, 67, 74, 81), four(first, [make_module.rows(64, cells)], (0,)))
# Three notes a time round on two slots by turns: it is the same at every other one.
chord("it slots by turns", (60, 67), it([c(60, 1), R, c(67, 1), R, c(60, 1), R], instrument={"nna": 3, "fadeout": 64}))
