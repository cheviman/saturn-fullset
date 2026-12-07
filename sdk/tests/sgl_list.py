#!/usr/bin/env python3
"""
Name:         sgl_list.py
Description:  libsgl's VDP1 list, sprites and flat models against spec/sgl/records/list_*.txt (#18, #271): writes
              the records' calls as programs, runs them on the PC or on the native emulator, and compares VDP1's
              command tables word by word and what each call returned.
Version:      0.8.0
Created:      30-11-2026
Modified:     02-12-2026 (0.2.0: slDispSpriteHV's turn, list_turns.txt and list_sines.txt, #401)
              05-12-2026 (0.3.0: what is left out is a counted result, LEFT_EXPECTED; nothing written past END
              is the END table's block now, #18, #319)
              06-12-2026 (0.4.0: polygon.c is in libsgl.a with sl_def.h's Single_Plane and Dual_Plane, #386)
              06-12-2026 (0.5.0: list_corners_out.txt, the corner put first with all four outside, #386)
              07-12-2026 (0.6.0: slPerspective's scenarios, and slZdspLevel's levels from polygon.md, #506)
              07-12-2026 (0.7.0: polygon.md's faces drawn by their key across the near plane and the far limit, #507)
              07-12-2026 (0.8.0: polygon.md's lit, depth and textured quads, #508)
Author:       Sebastian Toyos

The calls, their arguments, the models, the texture table and the expected values are read from spec/ at run time and
written as C in a temporary folder, never copied into the repository (the clean room, docs/cleanroom.md). The C is
the same for the PC and the Saturn; sdk/tests/sgl_list/replay.c makes the comparison and prints, for each file of
records, how much of it was compared, which must be what this script counted when it wrote the cases.

    py sdk/tests/sgl_list.py --cc gcc [--keep FOLDER]                      on the PC
    py sdk/tests/sgl_list.py <reference> [--keep FOLDER] [emulator options]  on the native
    py sdk/tests/sgl_list.py --cc gcc --controls                            the controls, on the PC
    py sdk/tests/sgl_list.py <reference> --wrong                            the native's control

Each file is one run from slInitSystem's window and near plane, its scenarios in their order. A scenario's calls are
made in 4 frames (6 in the overflow runs), with two frames without calls before the next one; a line of
list_sprites.txt or list_corners.txt is one call in one frame. list_corners_out.txt's lines are 32 calls a frame, all
at the record's z, so their commands are in call order: the record compares CMDCTRL and the four corners. list_limits.txt's parts are programs with their work
area's sizes: on the PC one program runs every file and changes the sizes, on the native each file and each part
is a disc.

slZdspLevel's levels aren't in a record: polygon.md's "Levels" gives the near plane slSetSprite's return showed after
slZdspLevel(3) and then each value, 1 to 7 and the ones that change nothing (#386). list_z's run reads that sentence and
replays it, the z at the near plane and the next FIXED up.

Faces with corners on both sides of the near plane or the far limit aren't in a record either: polygon.md's "Near and far
are the key's" gives the key of four such quads and whether each was drawn, and of two across slWindow's far limit
(#386). list_models' run reads those sentences and replays them as scenarios of its own. So it does with the quads
polygon.md gives for slLight and slSetDepthLimit (CMDCOLR, CMDPMOD and CMDGRDA, #386), and with a textured face, whose
CMDCTRL, CMDSRCA and CMDSIZE "Options in a model" gives as the ATTR's dir and the texture table entry's (#508).

list_turns.txt's cosines and sines and list_sines.txt's sizes are read as the records' program read them (#361, #271):
one sprite whose corners are at the cosine and the sine from its position, moved by halving to the last position that
returns 1 at each coordinate limit. On the PC every angle from 0001 to FFFF is read that way too, and the SHA-256 of
the 65535 pairs must be the one list_turns.txt gives.

Nothing is left out in silence: a file, a line or a call that can't be read fails with its place, a file whose kind of
lines isn't known fails, and what isn't compared is counted by its reason, printed (left lines) and checked against
LEFT_EXPECTED, which counts it from the records by this script's rules (0.3.0, #18): a run that leaves out more or
less fails, and a control adds one:
- on the native, the SHA-256 of list_turns.txt's 65535 angles: by halving they are about seven million calls, hours of
  the emulator's frames; the PC reads them all, and the native the 167 turns and the 3039 sizes the records list;
- polygons with a point more than 512 dots from the center: SGL brings them closer by a rule spec/ doesn't have;
- one model for calls of several colors (L in list_frames.txt): when SGL reads it isn't in spec/;
- the list of a frame whose quads pass MaxVertices (what the calls return is compared), a list that SGL leaves
  from an earlier frame after SortListSize, how many bytes SGL writes in SortList and SpriteBuf, and the
  scenarios that stop SGL's program;
- in a command, the words sprite.md says can hold an earlier command's: XC, YC, XD and YD of a scaled sprite that
  slSetSprite didn't give, and SRCA and SIZE of slDispPolygon's polygons (the VDP1 doesn't read them); and XC, YC, XD
  and YD of slDispSpriteHV's without a turn whose dir asks for another type, which its type can read, but the records
  show the same old values and spec/ gives no rule for them. Also the words the records mark with "----", table 0 and
  the other system tables' CMDCTRL and CMDLINK, which slInitSystem writes (sgl_system.py), and past END only CMDCTRL of
  an old END.

--wrong turns one bit over in one expected value of each file: the run must report those and nothing else. --controls
runs this script on copies of the records and of libsgl with one thing wrong in each (a rule broken in the code, a
file, a line or a value in the records), and each one must fail for its own reason.
"""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SPEC_ROOT = ROOT / "spec"
LIBSGL = ROOT / "sdk" / "janus" / "libsgl"
PROJECT = HERE / "sgl_list"

# A model's point more than this from the center, in dots, has no rule (polygon.md, "Points very far out").
FAR_DOTS = 512
# slInitSystem's screen distance with 320 dots across (system.md, MsScreenDist), in units.
SCREEN_DIST = 160

WORDS = 15
WORD_LINK = 1
OLD_CORNERS = {10, 11, 12, 13}	# XC, YC, XD, YD
OLD_TEXTURE = {4, 5}			# SRCA, SIZE
TYPE_MASK = 0xF
TYPE_SCALED = 1
TYPE_POLYGON = 4
TABLE_FIRST = 3
FRAMES = 4
RETURNS_FRAME = 2

# The emulator's frames: the program starts near frame 690, and each program's cases take what they need.
SAFETY_FRAMES = 1500
SWEEP_FRAME = 500	# replay.c's

FILES = ("list_frames", "list_sort", "list_depth", "list_sprites", "list_corners", "list_models", "list_limits", "list_z",
	"list_turns", "list_sines", "list_corners_out")
NOT_REPLAYED = {}

# The calls whose value the records print.
RETURNING = r"(?:slSetSprite|slDispSpriteHV|slDispSprite4P|slPutPolygon|slPutPolygonS|slDispPolygon|S|H|D|P|L)"

TURNS_SHA = ("the SHA-256 of list_turns.txt's 65535 angles (millions of calls by halving: the PC run reads them all)")
FAR = f"polygons with a point more than {FAR_DOTS} dots out, whose rule isn't in spec/"
ONE_MODEL = "scenarios where one model has several colors (when SGL reads it isn't in spec/)"
VERTICES = "scenarios' lists where quads pass MaxVertices (no rule in spec/; the returns are compared)"
OLD_LIST = "frames' lists where SGL still shows an earlier frame's after SortListSize (not explained in spec/)"
STOPPED = "scenarios that stop SGL's program"
OLD_WORDS = "words that can hold an earlier command's (spec/ gives no rule for them)"
BYTES = "lines with how many bytes of SortList or SpriteBuf SGL wrote (libsgl's use of them is its own)"

# What each run must leave out, by file and reason (#18): counted from spec/'s records at 9b621fac by this script's
# own rules, not by a run. A run that leaves out more or less fails, so a record that changes, or a rule that starts
# leaving out more, shows until this follows it. The native leaves out list_turns.txt's SHA-256 too (TURNS_SHA).
LEFT_EXPECTED = {
	("list_corners", FAR): 33,
	("list_frames", ONE_MODEL): 2,
	("list_frames", OLD_WORDS): 472,
	("list_limits", OLD_LIST): 2,
	("list_limits", BYTES): 21,
	("list_limits", STOPPED): 5,
	("list_limits", VERTICES): 6,
	("list_models", FAR): 3,
	("list_models", OLD_WORDS): 480,
	("list_sprites", OLD_WORDS): 644,
}
LEFT_NATIVE = {("list_turns", TURNS_SHA): 0xFFFF}


class SpecError(Exception):
	"""Something in the records that can't be replayed: where, and what."""


class Counts:
	"""What a file's run must have compared, as replay.c counts it."""
	NAMES = ("cases", "commands", "words", "ends", "colors", "values")

	def __init__(self):
		for name in self.NAMES:
			setattr(self, name, 0)
		self.turn_cases = 0		# of the cases, the turns' readings, which take a frame at most (run_native)

	def text(self):
		return " ".join(f"{name} {getattr(self, name)}" for name in self.NAMES)


class Writer:
	"""Writes one program's cases, and counts what it will compare."""

	def __init__(self, spec, wrong):
		self.spec = spec
		self.wrong = wrong		# turn over a bit of one expected value of each file
		self.left = {}			# {file: {reason: how many}}
		self.file = None
		self.counts = {}		# {run name: Counts}
		self.top = []			# C at file scope
		self.body = []			# C of replay_cases
		self.number = 0
		self.wrong_done = True
		self.wrong_expected = []
		self.definitions = None

	def skip(self, reason, count=1):
		if count == 0:
			return
		reasons = self.left.setdefault(self.file, {})
		reasons[reason] = reasons.get(reason, 0) + count

	def open_run(self, name):
		self.run = name
		self.counts[name] = Counts()
		self.wrong_done = not self.wrong
		self.body.append(f'\treplay_file("{name}");')

	def close_run(self):
		self.body.append("\treplay_file_end();")
		if not self.wrong_done:
			raise SpecError(f"{self.run}: no value to turn over")

	@property
	def count(self):
		return self.counts[self.run]

	def maybe_wrong(self, value, case):
		"""The value with its bit 0 turned over, once in each run with --wrong."""
		if self.wrong_done:
			return value
		self.wrong_done = True
		self.wrong_expected.append((self.run, case))
		return value ^ 1


def read_lines(spec, name):
	path = Path(spec) / "sgl" / "records" / f"{name}.txt"
	if not path.exists():
		raise SpecError(f"records/{name}.txt is missing")
	return path.read_text(encoding="utf-8").split("\n")


def need(match, where, what):
	if not match:
		raise SpecError(f"{where}: can't be read: {what[:100]}")
	return match


def statements(text):
	"""What ";" parts outside parentheses and braces."""
	out, depth = [""], 0
	for char in text:
		depth += (char in "({") - (char in ")}")
		if char == ";" and depth == 0:
			out.append("")
		else:
			out[-1] += char
	return [s.strip() for s in out if s.strip()]


def fixed(text):
	"""The records' decimal values are FIXED, but DEGtoANG's degrees (replay.h)."""
	return re.sub(r"(?<![\w.])(?<!DEGtoANG\()(-?\d+\.\d+)\b", r"toFIXED(\1)", text)


def read_definitions(writer):
	"""S, H, D and P's definitions and the texture table, from the head of list_sort.txt."""
	where = "records/list_sort.txt's head"
	head = "\n".join(line[1:].strip() for line in read_lines(writer.spec, "list_sort") if line.startswith("#"))
	out = {}
	for name in "SHD":
		m = need(re.search(rf"^{name}\(c, z\)\s+(sl\w+\(.*\))$", head, re.M), where, f"{name}(c, z)")
		out[name] = fixed(m.group(1))
	m = need(re.search(r"^P\(c, z\)\s+slPushMatrix\(\); slTranslate\(0, 0, z\); slPutPolygon\(&quad\); slPopMatrix\(\), the quad"
		r" being 4 points ([^;]*?),\s*one face of normal \(([^)]*)\) and vertices ([\d ]+), (\w+_Plane), (SORT_\w+),"
		r" color c \((\w+), (\w+)\);", head, re.M), where, "P(c, z)")
	out["quad"] = {"points": points_of(m.group(1), where), "normal": triple(m.group(2)), "vertices": m.group(3).split(),
		"plane": m.group(4), "sort": m.group(5), "mode": m.group(6), "dir": m.group(7)}
	m = need(re.search(r"^The texture table given to slInitSystem: (.*)\.$", head, re.M), where, "the texture table")
	out["textures"] = m.group(1)
	return out


def triple(text):
	values = [float(v) for v in text.split(",")]
	if len(values) != 3:
		raise SpecError(f"({text}) isn't three values")
	return values


def points_of(text, where):
	points = [triple(m) for m in re.findall(r"\(([^)]*)\)", text)]
	if not points:
		raise SpecError(f"{where}: no points in {text[:60]}")
	return points


def units(values):
	return "{ " + ", ".join(f"toFIXED({float(v)})" for v in values) + " }"


def write_model(writer, name, points, faces, attributes):
	"""A model at file scope: name (an XPDATA, whose start is a PDATA) and its tables."""
	writer.top += [
		f"static POINT {name}_points[] = {{ " + ", ".join(units(p) for p in points) + " };",
		f"static VECTOR {name}_normals[] = {{ " + ", ".join(units((0, 0, -1)) for _ in points) + " };",
		f"static POLYGON {name}_faces[] = {{ " + ", ".join(
			f"{{ {units(normal)}, {{ {', '.join(vertices)} }} }}" for normal, vertices in faces) + " };",
		f"static ATTR {name}_attributes[] = {{ " + ", ".join(attributes) + " };",
		f"static XPDATA {name} = {{ {name}_points, {len(points)}, {name}_faces, {len(faces)}, {name}_attributes,"
		f" {name}_normals }};",
	]


def read_model(line, where):
	m = need(re.fullmatch(r"    (m\d+): points (.*); faces (.*); attributes (.*)", line), where, line)
	points = points_of(m.group(2), where)
	faces = [(triple(n), v.split()) for n, v in re.findall(r"\[normal \(([^)]*)\) vertices ([\d ]+)\]", m.group(3))]
	if len(faces) != m.group(3).count("[") or any(len(v) != 4 for _n, v in faces):
		raise SpecError(f"{where}: can't be read: the faces of {m.group(1)}")
	attributes = []
	found = re.findall(r"\[(\w+_Plane) (SORT_\w+(?:\|Use\w+)*) color ([0-9A-F]{4})(?: texture (\d+))?\]", m.group(4))
	if len(found) != m.group(4).count("[") or len(found) < len(faces):
		raise SpecError(f"{where}: can't be read: the attributes of {m.group(1)}")
	for plane, sort, color, texture in found:
		# A textured face is a distorted sprite (polygon.md, "Options in a model": sprNoflip, CMDCTRL 0002).
		attributes.append((plane, sort, color) if not texture else (plane, sort, color, "CL32KRGB", "sprNoflip", texture))
	return m.group(1), points, faces, attributes


def attribute(plane, sort, color, mode="CL32KRGB", direction="sprPolygon", texture="0"):
	return f"{{ {plane}, {sort}, {texture}, {mode}, 0x{color}, 0, (uint16_t){direction} }}"


def color_value(text):
	"""A color of S(c, z) and the others: decimal, but for list_frames.txt's four-digit ones that start with 0,
	which are hex (its own lists show them: S(0100, ...) gives 0100)."""
	return int(text, 16) if re.fullmatch(r"0\d{3}", text) else int(text, 0)


def call_code(text, where, models):
	"""One statement of a scenario's calls, as C."""
	m = re.fullmatch(r"([SHDPL])\((\w+), (0x[0-9A-F]{8})\)", text)
	if m:
		return f"replay_returned(CALL_{m.group(1)}(0x{color_value(m.group(2)):X}, (FIXED){m.group(3)}));", m.group(1)
	m = need(re.fullmatch(r"(\w+)\((.*)\)", text), where, text)
	name, args = m.groups()
	args = fixed(args)
	if name == "slPutPolygonX":
		args = re.sub(r"&(m\d+)", lambda k: f"&{models[k.group(1)]}", args)
		args = re.sub(r"\blight\b", "replay_light", args)
	else:
		args = re.sub(r"&(m\d+)", lambda k: f"(PDATA *)&{models[k.group(1)]}", args)
	if name == "slDispPolygon" and "," not in args.split(")")[-1]:
		# //? list_models.txt writes slDispPolygon(&m1) without the second argument. Their colors are all the
		# first ATTR's, which is what polygon.md says 0 does.
		args += ", 0"
	code = f"{name}({args});"
	if re.fullmatch(RETURNING, name):
		code = f"replay_returned({name}({args}));"
	elif name not in ("slPushMatrix", "slPopMatrix", "slTranslate", "slRotX", "slRotY", "slRotZ", "slScale", "slWindow",
			"slZdspLevel", "slPerspective", "slLight", "slSetDepthLimit", "slPutPolygonX"):
		raise SpecError(f"{where}: can't be read: the call {name}")
	return code, name


def command_words(writer, text, where, functions=(), turned=False):
	"""(mask, words) of a command's 15 words, drawn by one of these functions; a turned slDispSpriteHV writes its four
	corners (sprite.md)."""
	words = text.split()
	if len(words) != WORDS or not all(re.fullmatch(r"[0-9A-F]{4}|----", w) for w in words):
		raise SpecError(f"{where}: can't be read: {text[:100]}")
	kind = None if words[0] == "----" else int(words[0], 16) & TYPE_MASK
	old = set()
	if turned:
		pass
	elif "slDispSpriteHV" in functions or (kind == TYPE_SCALED and "slSetSprite" not in functions):
		old = OLD_CORNERS
	elif kind == TYPE_POLYGON and "slDispPolygon" in functions:
		old = OLD_TEXTURE
	writer.skip(OLD_WORDS, len(old))
	mask, values = 0, []
	for k, word in enumerate(words):
		if word != "----" and k not in old:
			mask |= 1 << k
		values.append(0 if word == "----" else int(word, 16))
	return mask, values


def write_command(writer, table, mask, values, case):
	values = list(values)
	first = next(k for k in range(WORDS) if mask >> k & 1)
	values[first] = writer.maybe_wrong(values[first], case)
	writer.count.commands += 1
	writer.count.words += bin(mask).count("1")
	return (f"replay_command({table}, &(const replay_command_t){{ 0x{mask:04X}, {{ "
		+ ", ".join(f"0x{v:04X}" for v in values) + " } });")


def split_calls(text, where, frames):
	"""The calls of each frame."""
	out = [None] * frames
	for part in text.split(" | "):
		part = part.strip()
		m = re.match(r"(?:frame (\d+)|frames (\d+) to (\d+)|(then)):\s*(.*)$", part)
		if m and m.group(4):
			chosen = [k for k in range(frames) if out[k] is None]
			calls = m.group(5)
		elif m:
			first = int(m.group(1) or m.group(2))
			chosen = range(first, int(m.group(1) or m.group(3)) + 1)
			calls = m.group(5)
		else:
			chosen, calls = range(frames), part
		calls = [] if calls == "(no calls)" else statements(calls)
		for k in chosen:
			if k >= frames or out[k] is not None:
				raise SpecError(f"{where}: can't be read: the frames of {text[:60]}")
			out[k] = calls
	if any(c is None for c in out):
		raise SpecError(f"{where}: a frame has no calls given")
	return out


def far_model(calls, models):
	"""Whether a point of a drawn model is more than FAR_DOTS out (moved and not turned, as the records' are)."""
	x = y = z = 0
	turned = False
	for call in calls:
		name, args = re.match(r"(\w+)\((.*)\)", call).groups()
		if name == "slPushMatrix":
			x = y = z = 0
			turned = False
		elif name == "slTranslate":
			x, y, z = [(int(v, 0) ^ 0x80000000) - 0x80000000 for v in args.split(", ")]
		elif name.startswith("slRot"):
			turned = True
		for model in re.findall(r"&(m\d+)\b", args):
			for point in models[model][0]:
				px, py, pz = (c + p / 1.0 for c, p in zip((x / 65536, y / 65536, z / 65536), point))
				if turned:
					continue
				scale = SCREEN_DIST / pz if pz > 0 and name != "slDispPolygon" else 1
				if max(abs(px), abs(py)) * scale > FAR_DOTS:
					return True
	return False


def scenarios(lines, name):
	"""[(first line's number, its lines)] of a file's scenarios, and the comments between them: (number, None)."""
	out = []
	for number, line in enumerate(lines, 1):
		if line.startswith("#"):
			out.append((number, None))
		elif line.startswith("["):
			out.append((number, [line]))
		elif line:
			if not out or out[-1][1] is None or not line.startswith("    "):
				raise SpecError(f"records/{name}.txt:{number}: can't be read: {line[:100]}")
			out[-1][1].append(line)
	return out


def write_scenario(writer, name, number, lines, state):
	"""One scenario of the [..] kind: its calls in each frame, what they return and the lists."""
	where = f"records/{name}.txt:{number}"
	m = need(re.fullmatch(r"\[([^\]]+)\] (.*)", lines[0]), where, lines[0])
	case, calls_text = m.groups()
	returns, models, shown = None, {}, []		# shown: [(frames, text, [table lines])]
	for k, line in enumerate(lines[1:], 1):
		at = f"records/{name}.txt:{number + k}"
		if re.match(r"    m\d+: ", line):
			model, points, faces, attributes = read_model(line, at)
			models[model] = (points, faces, attributes)
			continue
		m = re.fullmatch(r"    returned ([01](?: [01])*) \((?:in )?frame (\d+)(?:; slWindow's own are not in it)?\)", line)
		if m:
			if int(m.group(2)) != RETURNS_FRAME:
				raise SpecError(f"{at}: the values aren't frame {RETURNS_FRAME}'s")
			returns = m.group(1)
			continue
		if re.fullmatch(r"    (SortList|SpriteBuf) bytes \d+", line):
			writer.skip(BYTES)
			continue
		if line == "    the program stopped in this scenario before it printed anything":
			writer.skip(STOPPED)
			return
		m = re.fullmatch(r"    (every frame|frames? (\d+(?: \d+)*)): (.*)", line)
		if m:
			frames = None if m.group(1) == "every frame" else [int(f) for f in m.group(2).split()]
			shown.append((frames, m.group(3), [], at))
			continue
		if line.startswith("      ") and shown:
			shown[-1][2].append((at, line.strip()))
			continue
		raise SpecError(f"{at}: can't be read: {line[:100]}")
	if not shown:
		raise SpecError(f"{where}: the scenario has no list")

	last = max((f for frames, _t, _l, _a in shown for f in frames or []), default=FRAMES - 1)
	frames = last + 1
	calls = split_calls(calls_text, where, frames)
	every = {k: entry for entry in shown for k in (entry[0] if entry[0] is not None else range(frames))}
	if len(every) != frames or sum(len(e[0]) if e[0] is not None else frames for e in shown) != frames:
		raise SpecError(f"{where}: the lists aren't one for each frame")

	flat = [c for frame in calls for c in frame]
	if any(c.startswith("L(") for c in flat):
		writer.skip(ONE_MODEL)
		return
	for call in flat:
		for model in re.findall(r"&(m\d+)\b", call):
			if model not in models:
				raise SpecError(f"{where}: {call[:60]} uses {model}, which isn't given")
	if far_model(flat, models):
		writer.skip(FAR)
		return

	writer.number += 1
	names = {}
	for model, (points, faces, attributes) in models.items():
		names[model] = f"{model}_{writer.number}"
		write_model(writer, names[model], points, faces, [attribute(*a) for a in attributes])

	quads_past = state.get("vertices") and returns and "0" in returns and any(c.startswith("P(") for c in flat)
	if quads_past:
		writer.skip(VERTICES)
	code = [f"static void case{writer.number}(void)", "{", f'\treplay_case("[{case}]");']
	writer.count.cases += 1
	for frame in range(frames):
		made = [call_code(c, where, names)[0] for c in calls[frame]]
		code += [f"\t/* frame {frame} */"] + [f"\t{c}" for c in made]
		code.append("\treplay_frame();")
		compared = frame == RETURNS_FRAME and returns is not None
		if compared:
			writer.count.values += len(returns.split())
		code.append(f'\treplay_returns("{returns if compared else ""}", {"true" if compared else "false"});')
		if not quads_past:
			code += frame_code(writer, every[frame], calls[frame], models, f"[{case}]")
	code += ["\treplay_quiet();", "}", ""]
	writer.top += code
	writer.body.append(f"\tcase{writer.number}();")


def frame_code(writer, entry, calls, models, case):
	"""The comparison of one frame's list."""
	_frames, text, tables, at = entry
	out = []
	m = re.fullmatch(r"(\d+) commands?( with the system ones)?, END in table (\d+)", text)
	if not m:
		if not re.fullmatch(r"[0-9A-F]{4}(?: [0-9A-F]{4})*", text) or tables:
			raise SpecError(f"{at}: can't be read: {text[:100]}")
		colors = [int(c, 16) for c in text.split()]
		own = {color_value(m) for c in calls for m in re.findall(r"^[SHDPL]\((\w+),", c)}
		own |= {int(a[2], 16) for c in calls for k in re.findall(r"&(m\d+)\b", c) for a in models[k][2]}
		if not set(colors) <= own:
			writer.skip(OLD_LIST)
			return out
		colors[0] = writer.maybe_wrong(colors[0], case)
		writer.count.colors += len(colors)
		writer.count.ends += 1
		return [f"\treplay_colors({len(colors)}, (const uint16_t[]){{ " + ", ".join(f"0x{c:04X}" for c in colors) + " });"]
	count, system, end = int(m.group(1)), bool(m.group(2)), int(m.group(3))
	given = 0
	for where, line in tables:
		m = re.fullmatch(r"past END, table (\d+): (.*)", line)
		if m:
			if m.group(2) == "an old END (CMDCTRL 8000)":
				out.append(f"\treplay_end({m.group(1)});")
				writer.count.ends += 1
			else:
				mask, words = command_words(writer, m.group(2), where)
				out.append("\t" + write_command(writer, int(m.group(1)), mask, words, case))
			continue
		m = re.fullmatch(r"table (\d+): (.*)", line)
		if bool(m) != system:
			raise SpecError(f"{where}: can't be read: {line[:100]}")
		table = int(m.group(1)) if m else TABLE_FIRST + given
		if table != given + (0 if system else TABLE_FIRST):
			raise SpecError(f"{where}: the tables aren't in order")
		functions = {"slDispPolygon"} if any(c.startswith("slDispPolygon(") for c in calls) else ()
		mask, words = command_words(writer, m.group(2) if m else line, where, functions)
		if table < TABLE_FIRST:
			# slInitSystem writes table 0, and CMDCTRL and CMDLINK of the other two (sgl_system.py checks them):
			# it doesn't run on the PC, so only the words the list writes are compared, the window's.
			mask = mask & ~0b11 if table else 0
		given += 1
		if mask:
			out.append("\t" + write_command(writer, table, mask, words, case))
	if given != count or end != count + (0 if system else TABLE_FIRST):
		raise SpecError(f"{at}: {given} tables, where it says {text}")
	out.append(f"\treplay_end({end});")
	writer.count.ends += 1
	return out


def write_key_planes(writer, name):
	"""polygon.md's "Near and far are the key's" (#386, #507): a quad of 40 units with corners on both sides of the
	near plane, with SORT_CEN and with UseNearClip, and on both sides of slWindow's far limit, drawn or not by its
	key alone. The text gives each one's key and whether it was drawn: the key is worked out here and must be the
	text's."""
	path = Path(writer.spec) / "sgl" / "polygon.md"
	if not path.exists():
		raise SpecError("polygon.md is missing")
	text = " ".join(path.read_text(encoding="utf-8").split())
	where = "polygon.md's \"Near and far are the key's\""
	m = need(re.search(r"A quad of (\d+) units with each of its corners at \d+ or (\d+), \d+ or \2 and \d+ or \2 about the near"
		r" plane (\d+), in the 16 ways, and at (\d+) or (\d+) about the far limit (\d+) \(slWindow's fifth argument (\d+)\)",
		text), where, "the quads")
	size, far_z, near, inner, outer, limit, depth = (int(v) for v in m.groups())
	if limit != near + depth:
		raise SpecError(f"{where}: the far limit {limit} isn't the near plane {near} plus {depth}")
	m = need(re.search(r"With SORT_CEN and the near corners at (\d+), one corner near gives the key (\d+), drawn, and two"
		r" give (\d+), not drawn; with UseNearClip three near give (\d+), not drawn, and two give (\d+), drawn\.", text),
		where, "the near corners")
	near_z, key1, key2, clip3, clip2 = (int(v) for v in m.groups())
	m = need(re.search(r"a face's key exactly at the far limit \((\d+) was drawn and (\d+) wasn't\)", text), where, "the far keys")
	far_drawn, far_not = (int(v) for v in m.groups())
	# (corners at the first z, the sort, drawn, the text's key, the near z, the other z, the window)
	window = f"slWindow(0, 0, 319, 223, {depth}, 160, 112)"
	cases = [(1, "SORT_CEN", True, key1, near_z, far_z, None), (2, "SORT_CEN", False, key2, near_z, far_z, None),
		(3, "SORT_CEN|UseNearClip", False, clip3, near_z, far_z, None), (2, "SORT_CEN|UseNearClip", True, clip2, near_z, far_z, None),
		(3, "SORT_CEN", True, far_drawn, inner, outer, window), (2, "SORT_CEN", False, far_not, inner, outer, window)]
	half = size // 2
	corners = ((-half, -half), (half, -half), (half, half), (-half, half))
	for number, (first, sort, drawn, key, z1, z2, win) in enumerate(cases, 1):
		zs = [z1] * first + [z2] * (len(corners) - first)
		if sum(zs) // len(zs) != key:
			raise SpecError(f"{where}: the corners at {zs} give the key {sum(zs) // len(zs)}, where it says {key}")
		points = " ".join(f"({x}, {y}, {z})" for (x, y), z in zip(corners, zs))
		calls = (f"{win}; " if win else "") + "slPutPolygon(&m1)"
		write_scenario(writer, name, 0, [f"[polygon.md, key {key} {'drawn' if drawn else 'not drawn'}, {sort}] {calls}",
			f"    m1: points {points}; faces [normal (0, 0, -1) vertices 0 1 2 3]; attributes [Dual_Plane {sort} color 0001]",
			f"    every frame: {'0001' if drawn else '0 commands, END in table 3'}"], {})


def write_options(writer, name):
	"""polygon.md's quads with an option in their ATTR (#386, #508): slLight's colors and slSetDepthLimit's levels for
	the round-2 quad, and a textured face by "Options in a model"'s words. Each light and limit holds until the next
	call, so the ones before any call come first, and slSetDepthLimit's starting values are put back at the end."""
	path = Path(writer.spec) / "sgl" / "polygon.md"
	if not path.exists():
		raise SpecError("polygon.md is missing")
	text = " ".join(path.read_text(encoding="utf-8").split())
	where = "polygon.md's slLight, slSetDepthLimit and \"Options in a model\""
	m = need(re.search(r"on the round-1 red quad \((\d+) units square, color ([0-9A-F]{4}), at x (\d+), y (\d+), z (\d+) unless said\)",
		text), where, "the round-2 quad")
	size, color, qx, qy, qz = int(m.group(1)), m.group(2), m.group(3), m.group(4), int(m.group(5))
	m = need(re.search(r"without any slLight call the quad's CMDCOLR is ([0-9A-F]{4}) \(" + color + r" without UseLight\);"
		r" slLight\(\(([^)]*)\)\) left \1 \(the same as without the call\), slLight\(\(([^)]*)\)\) gave ([0-9A-F]{4}), and"
		r" slLight\(\(([^)]*)\)\) gave ([0-9A-F]{4})\. The quad's normal is \(([^)]*)\)\.", text), where, "slLight's colors")
	start_lit, light1, light2, lit2, light3, lit3, normal = m.groups()
	m = need(re.search(r"With UseDepth in the quad's sort byte the polygon is drawn in Gouraud mode: CMDPMOD ([0-9A-F]{4}) and"
		r" CMDGRDA ([0-9A-F]{4}) where the plain quad has ([0-9A-F]{4]) and ([0-9A-F]{4})\. slSetDepthLimit\((\d+), (\d+), (\d+)\)"
		r" changed CMDGRDA from \2 to ([0-9A-F]{4})\.".replace("{4]", "{4}"), text), where, "slSetDepthLimit's quad")
	depth_pmod, depth_grda, plain_pmod, _plain_grda, n1, d1, s1, grda1 = m.groups()
	m = need(re.search(r"Before any call the levels are those of slSetDepthLimit\((\d+), (\d+), (\d+)\)", text), where,
		"slSetDepthLimit's starting values")
	start_limit = ", ".join(m.groups())
	m = need(re.search(r"near is in whole units, not 16\.16: with (\d+) a face at z (\d+) got (\d+) and one at (\d+) got (\d+)",
		text), where, "the levels in whole units")
	near2, z_one, level_one, z_zero, level_zero = m.groups()
	m = need(re.search(r"\(" + near2 + r", (\d+), (\d+)\)", text), where, f"the call with near {near2}")
	limit2 = f"{near2}, {m.group(1)}, {m.group(2)}"
	m = need(re.search(r"With UseTexture, CMDCTRL is the ATTR's dir as it is \(([0-9A-F]{4}) with sprNoflip, a distorted sprite\),"
		r" CMDSRCA and CMDSIZE are the texture table entry's CGadr and HVsize, and CMDPMOD, CMDCOLR and CMDGRDA are the"
		r" ATTR's atrb, color and gstb as they are\.", text), where, "UseTexture's words")
	textured_ctrl = m.group(1)
	textures = re.findall(r"\{ (\d+), (\d+), 0x([0-9A-F]{4}), 0x([0-9A-F]{4}) \}", writer.definitions["textures"])
	if len(textures) < 2:
		raise SpecError("records/list_sort.txt's head: the texture table has fewer than 2 entries")

	half = size // 2
	points = f"(-{half}, -{half}, 0) ({half}, -{half}, 0) ({half}, {half}, 0) (-{half}, {half}, 0)"
	# The scenarios before these leave slWindow's second window: polygon.md's quads were drawn without one.
	writer.body.append(f"	{RESET}")

	def light(vector):
		# Decimals: call_code makes them FIXED, as it does every call's.
		return "slLight((FIXED[3]){ " + ", ".join(v.strip() if "." in v else v.strip() + ".0"
			for v in vector.split(",")) + " })"

	def word(value):
		return f"{value:04X}" if isinstance(value, int) else value

	def hexfixed(units):
		# The records' slTranslate takes 16.16 in hex (far_model reads it so).
		return f"0x{int(units) << 16:08X}"

	def quad(label, sort, calls, z, pmod="----", colr="----", grda="----", ctrl="----", srca="----", size_word="----",
			texture=None):
		words = [ctrl, "----", pmod, colr, srca, size_word] + ["----"] * 8 + [grda]
		attribute_text = f"Single_Plane {sort} color {color}" + (f" texture {texture}" if texture is not None else "")
		write_scenario(writer, name, 0, [f"[polygon.md, {label}] " + "".join(f"{c}; " for c in calls)
			+ f"slPushMatrix(); slTranslate({hexfixed(qx)}, {hexfixed(qy)}, {hexfixed(z)}); slPutPolygon(&m1); slPopMatrix()",
			f"    m1: points {points}; faces [normal ({normal}) vertices 0 1 2 3]; attributes [{attribute_text}]",
			"    every frame: 1 command, END in table 4", "      " + " ".join(word(w) for w in words)], {})

	quad("UseLight before any slLight", "SORT_CEN|UseLight", [], qz, plain_pmod, start_lit)
	quad("UseDepth before any slSetDepthLimit", "SORT_CEN|UseDepth", [], qz, depth_pmod, grda=depth_grda)
	quad(f"slLight(({light1}))", "SORT_CEN|UseLight", [light(light1)], qz, plain_pmod, start_lit)
	quad(f"slLight(({light2}))", "SORT_CEN|UseLight", [light(light2)], qz, plain_pmod, lit2)
	quad(f"slLight(({light3}))", "SORT_CEN|UseLight", [light(light3)], qz, plain_pmod, lit3)
	# The light the first call gave, the same as none (polygon.md), put back for the cases after these.
	quad(f"slLight(({light1})) back", "SORT_CEN|UseLight", [light(light1)], qz, plain_pmod, start_lit)
	quad(f"slSetDepthLimit({n1}, {d1}, {s1})", "SORT_CEN|UseDepth", [f"slSetDepthLimit({n1}, {d1}, {s1})"], qz, depth_pmod,
		grda=grda1)
	quad(f"slSetDepthLimit({limit2}), z {z_one}", "SORT_CEN|UseDepth", [f"slSetDepthLimit({limit2})"], int(z_one), depth_pmod,
		grda=int(level_one))
	quad(f"slSetDepthLimit({limit2}), z {z_zero}", "SORT_CEN|UseDepth", [f"slSetDepthLimit({limit2})"], int(z_zero),
		depth_pmod, grda=int(level_zero))
	quad(f"slSetDepthLimit({start_limit}) back", "SORT_CEN|UseDepth", [f"slSetDepthLimit({start_limit})"], qz, depth_pmod,
		grda=depth_grda)
	_w, _h, cgadr, hvsize = textures[1]
	quad("UseTexture, texture 1", "SORT_CEN|UseTexture", [], qz, plain_pmod, color, "0000", textured_ctrl, cgadr, hvsize,
		texture=1)


def write_sort(writer, name):
	"""list_sort.txt: calls -> colors."""
	for number, line in enumerate(read_lines(writer.spec, name), 1):
		if not line or line.startswith("#"):
			continue
		where = f"records/{name}.txt:{number}"
		m = need(re.fullmatch(r"(.*) -> ([0-9A-F]{4}(?: [0-9A-F]{4})*)", line), where, line)
		write_scenario(writer, name, number, [f"[line {number}] {m.group(1)}", f"    every frame: {m.group(2)}"], {})


def write_calls(writer, name):
	"""list_sprites.txt and list_corners.txt: one call -> what it returned; its command."""
	head = " ".join(line[1:].strip() for line in read_lines(writer.spec, name) if line.startswith("#"))
	quad = None
	if name == "list_corners":
		quad = need(re.search(r"has the four points given at z 0, one face \(normal \(([^)]*)\), vertices ([\d ]+), (\w+_Plane),"
			r" (SORT_\w+), color (\d+)\) and is drawn at z (\d+),", head), "records/list_corners.txt's head", "the quad")
	for number, line in enumerate(read_lines(writer.spec, name), 1):
		if not line or line.startswith("#"):
			continue
		write_call_line(writer, name, number, line, quad)

# list_corners_out.txt's calls in each frame: the record had 512 or 256, all at one z, so their commands are in call
# order (sprite.md); fewer here keep each frame's DIFF lines short. A frame never mixes the two windows.
CORNERS_OUT_GROUP = 32
# The words the record gives of each command: CMDCTRL and the four corners (bits 0 and 6 to 13).
CORNERS_OUT_MASK = 0x3FC1


def write_corners_out(writer, name):
	"""list_corners_out.txt (#386 item 8): slDispSprite4P with all four corners outside the window -> the command's
	CMDCTRL, whose direction bits say which of the call's corners it starts at. Written as a table and a loop, since
	8191 cases of their own don't fit in work RAM."""
	lines = read_lines(writer.spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#") and not line.startswith("# from here"))
	where = f"records/{name}.txt's head"
	texno, atrb, dir_, z = need(re.search(r"Every call: texno (\d+), atrb ([0-9A-F]{4}), colno its number, dir ([0-9A-F]{4}),"
		r" z (\d+\.\d+)", head), where, "the call").groups()
	orders = dict(re.findall(r"([0-9A-F]{4}): ([A-D](?: [A-D]){3})", head))
	if "0002: as given" not in head or len(orders) != 3:
		raise SpecError(f"{where}: the corners' order for each CMDCTRL isn't given")
	orders["0002"] = "A B C D"
	orders = {int(ctrl, 16): ["ABCD".index(c) for c in order.split()] for ctrl, order in orders.items()}
	places = {p: (int(x), int(y)) for p, x, y in
		re.findall(r"\b(LT|LB|RT|RB|L|R|T|B) \((-?\d+), (-?\d+)\)", need(re.search(r"in all \d+ ways: (.*?)\. The second part",
		head), where, "the 8 places").group(1))}
	if len(places) != 8:
		raise SpecError(f"{where}: {len(places)} places, not 8")
	order_rows = sorted({tuple(o) for o in orders.values()})
	entries, groups, window = [], [], None
	for number, line in enumerate(lines, 1):
		m = re.fullmatch(r"# from here: (slWindow\([-\d, x0-9A-F]*\)) at the head of each frame", line)
		if m:
			window = m.group(1)
			continue
		if not line or line.startswith("#"):
			continue
		at = f"records/{name}.txt:{number}"
		m = need(re.fullmatch(r"(.*) -> ([0-9A-F]{4})", line), at, line)
		text, ctrl = m.group(1), int(m.group(2), 16)
		if text.startswith("("):
			corners = [(int(x), int(y)) for x, y in re.findall(r"\((-?\d+), (-?\d+)\)", text)]
		else:
			corners = [places.get(p) for p in text.split()]
		if len(corners) != 4 or None in corners or ctrl not in orders:
			raise SpecError(f"{at}: can't be read: {line[:100]}")
		if not groups or len(groups[-1]["entries"]) == CORNERS_OUT_GROUP or groups[-1]["window"] != window:
			groups.append({"name": f"line {number}", "window": window, "entries": []})
		row = order_rows.index(tuple(orders[ctrl]))
		ctrl = writer.maybe_wrong(ctrl, groups[-1]["name"])
		groups[-1]["entries"].append(len(entries))
		entries.append((corners, ctrl, row))
	if window is None:
		raise SpecError(f"records/{name}.txt: the part in another window isn't marked")
	windows = sorted({g["window"] for g in groups if g["window"]})
	out = ["typedef struct {", "\tint16_t corners[8];\t/* the call's, A to D, x and y */",
		"\tuint16_t ctrl;\t\t/* the command's CMDCTRL, as the record has it */",
		"\tuint8_t order;\t\t/* corners_out_orders' row: the call's corner each of the command's A to D is */",
		"} corners_out_t;", "",
		"typedef struct {", "\tconst char *name;", "\tconst char *returns;", "\tuint16_t first;", "\tuint16_t count;",
		"\tuint8_t window;\t\t/* 0, or 1 + corners_out_window's case */", "} corners_out_group_t;", "",
		"static const uint8_t corners_out_orders[][4] = { "
		+ ", ".join("{ " + ", ".join(str(c) for c in row) + " }" for row in order_rows) + " };", "",
		"static const corners_out_t corners_out[] = {"]
	for corners, ctrl, row in entries:
		out.append("\t{ { " + ", ".join(f"{v}" for c in corners for v in c) + f" }}, 0x{ctrl:04X}, {row} }},")
	out += ["};", "", "static const corners_out_group_t corners_out_groups[] = {"]
	for g in groups:
		returns = " ".join("1" for _e in g["entries"])
		out.append(f'\t{{ "{g["name"]}", "{returns}", {g["entries"][0]}, {len(g["entries"])}, '
			f'{windows.index(g["window"]) + 1 if g["window"] else 0} }},')
	out += ["};", "", "static void", "corners_out_window(uint32_t window)", "{", "\tswitch (window) {"]
	for k, w in enumerate(windows, 1):
		out += [f"\tcase {k}:", f"\t\t{w};", "\t\tbreak;"]
	out += ["\tdefault:", "\t\tbreak;", "\t}", "}", "",
		"static void", "corners_out_run(void)", "{",
		"\tfor (uint32_t g = 0; g < sizeof(corners_out_groups) / sizeof(corners_out_groups[0]); g++) {",
		"\t\tconst corners_out_group_t * const group = &corners_out_groups[g];", "",
		"\t\treplay_case(group->name);", "\t\tcorners_out_window(group->window);",
		"\t\tfor (uint32_t k = 0; k < group->count; k++) {",
		"\t\t\tconst corners_out_t * const call = &corners_out[group->first + k];",
		"\t\t\tFIXED points[8];", "",
		"\t\t\tfor (uint32_t j = 0; j < 8; j++) {", "\t\t\t\tpoints[j] = (FIXED)call->corners[j] * 65536;", "\t\t\t}",
		f"\t\t\treplay_returned(slDispSprite4P(points, toFIXED({z}), &(SPR_ATTR){{ {texno}, 0x{atrb},"
		f" (uint16_t)(group->first + k), 0, 0x{dir_} }}));",
		"\t\t}", "\t\treplay_frame();", "\t\treplay_returns(group->returns, true);",
		"\t\tfor (uint32_t k = 0; k < group->count; k++) {",
		"\t\t\tconst corners_out_t * const call = &corners_out[group->first + k];",
		f"\t\t\treplay_command_t expected = {{ 0x{CORNERS_OUT_MASK:04X}, {{ 0 }} }};", "",
		"\t\t\texpected.words[0] = call->ctrl;",
		"\t\t\tfor (uint32_t j = 0; j < 4; j++) {",
		"\t\t\t\tconst uint32_t corner = corners_out_orders[call->order][j];", "",
		"\t\t\t\texpected.words[6 + j * 2] = (uint16_t)call->corners[corner * 2];",
		"\t\t\t\texpected.words[7 + j * 2] = (uint16_t)call->corners[corner * 2 + 1];", "\t\t\t}",
		f"\t\t\treplay_command({TABLE_FIRST} + k, &expected);", "\t\t}",
		f"\t\treplay_end({TABLE_FIRST} + group->count);", "\t}", "}", ""]
	writer.top += out
	writer.body.append("\tcorners_out_run();")
	writer.count.cases += len(groups)
	writer.count.ends += len(groups)
	writer.count.values += len(entries)
	writer.count.commands += len(entries)
	writer.count.words += len(entries) * bin(CORNERS_OUT_MASK).count("1")


def write_call_line(writer, name, number, line, quad=None):
	"""One line of list_sprites.txt, list_corners.txt or list_turns.txt: one call -> what it returned; its command."""
	where = f"records/{name}.txt:{number}"
	m = need(re.fullmatch(r"(.*) -> returned ([01]); (.*)", line), where, line)
	text, returned, result = m.groups()
	m = re.fullmatch(r"((?:slWindow\([^)]*\); )?)slPutPolygon, points (.*)", text)
	models = {}
	if m:
		points = [tuple(int(v) for v in p.split(",")) + (0,) for p in re.findall(r"\(([^)]*)\)", m.group(2))]
		if len(points) != 4 or any(len(p) != 3 for p in points) or not quad:
			raise SpecError(f"{where}: can't be read: {text[:100]}")
		if any(abs(v) > FAR_DOTS for p in points for v in p):
			writer.skip(FAR)
			return
		normal, vertices, plane, sort, color, z = quad.groups()
		writer.number += 1
		models["m1"] = f"m1_{writer.number}"
		write_model(writer, models["m1"], points, [(triple(normal), vertices.split())],
			[attribute(plane, sort, f"{int(color):04X}")])
		text = (f"{m.group(1)}slPushMatrix(); slTranslate(0, 0, {z}.0); slPutPolygon(&m1); slPopMatrix()")
	else:
		writer.number += 1
	calls = statements(text)
	turned = re.fullmatch(r"slDispSpriteHV\(.*, (0x[0-9A-F]+)\)", calls[-1])
	turned = bool(turned) and int(turned.group(1), 16) != 0
	made = [call_code(c, where, models) for c in calls]
	case = f"line {number}"
	code = [f"static void case{writer.number}(void)", "{", f'\treplay_case("{case}");']
	writer.count.cases += 1
	code += [f"\t{c}" for c, _n in made] + ["\treplay_frame();", f'\treplay_returns("{returned}", true);']
	writer.count.values += 1
	writer.count.ends += 1
	if result == "no command":
		code.append(f"\treplay_end({TABLE_FIRST});")
	else:
		mask, words = command_words(writer, result, where, {n for _c, n in made}, turned)
		code += ["\t" + write_command(writer, TABLE_FIRST, mask, words, case), f"\treplay_end({TABLE_FIRST + 1});"]
	writer.top += code + ["}", ""]
	writer.body.append(f"\tcase{writer.number}();")


def write_z(writer, name):
	"""list_z.txt: what the calls return for each z, and for each coordinate."""
	lines = read_lines(writer.spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	sweeps = need(re.search(r"its z swept: (\d+) values from (-?\d+)\.0 in steps of (\d+)\.0, (\d+) from 0 in steps of (\d+)\.0,",
		head), "records/list_z.txt's head", "the z swept").groups()
	count1, first1, step1, count2, step2 = (int(v) for v in sweeps)
	m = need(re.search(r"the coordinates, at z (\d+\.\d+), .*over (\d+) values from (-?\d+\.\d+) in steps of (\d+\.\d+) that"
		r" show one run of 1", head), "records/list_z.txt's head", "the coordinates")
	coordinate_z, any_count, any_first, any_step = m.groups()
	definitions = writer.definitions
	box = need(re.search(r"\(FIXED\[8\]\)\{ (.*?) \}", definitions["D"]), "records/list_sort.txt's head", "D's points").group(1)
	box = re.findall(r"toFIXED\([^)]*\)", box)
	z = f"toFIXED({coordinate_z})"

	def points(xs, ys):
		return ", ".join(("v" if k // 2 in (ys if k % 2 else xs) else b) for k, b in enumerate(box))

	def sprite4p(p):
		return definitions["D"].replace(", ".join(box), p).replace("z,", f"{z},").replace("c,", "1,")

	hv = need(re.search(r"^slDispSpriteHV\(\(FIXED\[5\]\)\{ (.*?) \}(.*)$", definitions["H"]), "records/list_sort.txt's head", "H")
	tail = hv.group(2).replace("c,", "1,")
	if not tail.endswith(", 0)"):
		raise SpecError(f"records/list_sort.txt's head: H's angle isn't 0: {tail}")
	turned_tail = tail[:-len(", 0)")] + ", 0x2000)"
	xa = need(re.search(r"^(slSetSprite\(&\(SPRITE\)\{ )(.*)( \}, )z\)$", definitions["S"]), "records/list_sort.txt's head", "S")
	words = xa.group(2).replace("c", "1").split(", ")
	words[6] = "(int16_t)(v >> 16)"		# XA
	calls = {
		"slDispSpriteHV, x": f"slDispSpriteHV((FIXED[5]){{ v, 0, {z}, toFIXED(1.0), toFIXED(1.0) }}{tail}",
		"slDispSpriteHV, y": f"slDispSpriteHV((FIXED[5]){{ 0, v, {z}, toFIXED(1.0), toFIXED(1.0) }}{tail}",
		"slDispSpriteHV, x, scales 4": f"slDispSpriteHV((FIXED[5]){{ v, 0, {z}, toFIXED(4.0), toFIXED(4.0) }}{tail}",
		"slDispSpriteHV, y, scales 4": f"slDispSpriteHV((FIXED[5]){{ 0, v, {z}, toFIXED(4.0), toFIXED(4.0) }}{tail}",
		"slDispSpriteHV, the horizontal scale": f"slDispSpriteHV((FIXED[5]){{ 0, 0, {z}, v, toFIXED(1.0) }}{tail}",
		"slDispSpriteHV, x, angle 2000H": f"slDispSpriteHV((FIXED[5]){{ v, 0, {z}, toFIXED(1.0), toFIXED(1.0) }}{turned_tail}",
		"slDispSprite4P, the first point's x": sprite4p(points({0}, set())),
		"slDispSprite4P, the first point's y": sprite4p(points(set(), {0})),
		"slDispSprite4P, every x": sprite4p(points({0, 1, 2, 3}, set())),
		"slDispSprite4P, every y": sprite4p(points(set(), {0, 1, 2, 3})),
		"slSetSprite, XA (a whole number)": f"{xa.group(1)}{', '.join(words)}{xa.group(3)}{z})",
	}
	z_calls = {"slSetSprite": "CALL_S(1, v)", "slDispSpriteHV": "CALL_H(1, v)", "slDispSprite4P": "CALL_D(1, v)",
		"slPutPolygon": "CALL_P(1, v)"}
	functions = {}
	for label, code in {**calls, **z_calls}.items():
		functions[label] = f"z_call{len(functions)}"
		writer.top += [f"static int {functions[label]}(FIXED v)", "{", f"\treturn {code};", "}", ""]

	def values(function, expected):
		for value, result in expected:
			if not -0x80000000 <= value <= 0x7FFFFFFF:
				continue
			writer.count.values += 1
			writer.body.append(f"\treplay_value({function}, (FIXED)0x{value & 0xFFFFFFFF:08X}, {result});")

	def signed(text):
		return (int(text, 16) ^ 0x80000000) - 0x80000000

	for number, line in enumerate(lines, 1):
		if not line or line.startswith("#"):
			continue
		where = f"records/{name}.txt:{number}"
		m = re.fullmatch(r"(.*): (sl\w+) returns 1 for (.*)", line)
		if m:
			state, function, result = m.groups()
			if function not in z_calls:
				raise SpecError(f"{where}: can't be read: {function}")
			r = need(re.fullmatch(rf"(-?\d+) to (-?\d+) \(steps of {step1}\), (-?\d+) to (-?\d+) \(steps of {step2}\)"
				r"(?:, every value of both sweeps|; first ([0-9A-F]{8}), last ([0-9A-F]{8}))", result), where, result)
			runs = [[int(v) * 65536 for v in r.groups()[:2]], [int(v) * 65536 for v in r.groups()[2:4]]]
			writer.count.cases += 1
			case = f"line {number}"
			writer.body.append(f'\treplay_case("{case}");')
			if state != "the state slInitSystem leaves":
				writer.body.append(f"\t{call_code(state, where, {})[0]}")
			for (first, step, count), run in zip(((first1, step1, count1), (0, step2, count2)), runs):
				last = run[1]
				if not writer.wrong_done:
					last = writer.maybe_wrong(1, case) and last or last - step * 65536
				writer.count.values += count
				writer.body.append(f"\treplay_sweep({functions[function]}, (FIXED)({first} * 65536), {step} * 65536, {count}, 1,"
					f" (const FIXED[][2]){{ {{ (FIXED)0x{run[0] & 0xFFFFFFFF:08X}, (FIXED)0x{last & 0xFFFFFFFF:08X} }} }});")
			if r.group(5):
				first, last = signed(r.group(5)), signed(r.group(6))
				values(functions[function], [(first - 1, 0), (first, 1), (last, 1), (last + 1, 0)])
			writer.body.append(f"\t{RESET}")
			continue
		m = need(re.fullmatch(r"(?:\(no window call\)|(slWindow\([^)]*\));) (sl.*): (?:([0-9A-F]{8}) to ([0-9A-F]{8}) \(.*\)|(any))",
			line), where, line)
		window, label, first, last, any_value = m.groups()
		if label not in functions:
			raise SpecError(f"{where}: can't be read: {label}")
		writer.count.cases += 1
		writer.body.append(f'\treplay_case("line {number}");')
		if window:
			writer.body.append(f"\t{call_code(window, where, {})[0]}")
		if any_value:
			writer.count.values += int(any_count)
			writer.body.append(f"\treplay_sweep({functions[label]}, toFIXED({any_first}), toFIXED({any_step}), {any_count}, 1,"
				" (const FIXED[][2]){ { INT32_MIN, INT32_MAX } });")
		else:
			first, last = signed(first), signed(last)
			values(functions[label], [(first - 1, 0), (first, 1), (last, 1), (last + 1, 0)])
		writer.body.append(f"\t{RESET}")

	# slZdspLevel's levels (polygon.md, "Levels", #386, #506): slSetSprite returns 0 at the near plane and 1 at the
	# next FIXED up (sprite.md), after slZdspLevel(base) and then each level.
	base, planes, unchanged = zdsp_levels(writer.spec)
	for level in sorted(planes) + unchanged:
		near = planes.get(level, planes[base])
		writer.count.cases += 1
		writer.body.append(f'\treplay_case("slZdspLevel({base}) then slZdspLevel(0x{level:X})");')
		writer.body.append(f"\tslZdspLevel({base}); slZdspLevel(0x{level:X});")
		values(functions["slSetSprite"], [(near, 0), (near + 1, 1)])
		writer.body.append(f"\t{RESET}")


def zdsp_levels(spec):
	"""polygon.md's slZdspLevel levels: the level set first, the near plane of each level from 1 to 7, and the values
	that change nothing (0 and the ones above 7 measured)."""
	path = Path(spec) / "sgl" / "polygon.md"
	if not path.exists():
		raise SpecError("polygon.md is missing")
	text = " ".join(path.read_text(encoding="utf-8").split())
	where = "polygon.md's slZdspLevel \"Levels\""
	m = need(re.search(r"Only (\d) to (\d) are taken: slZdspLevel\((\d)\), and every value above \d measured \(([^)]*)\),"
		r" changed nothing, and the level set before stayed\. \(The near plane read through slSetSprite's return,"
		r" halving over the FIXED values, after slZdspLevel\((\d)\) and then each value: \1 to \2 gave ([0-9A-F]{8}) to"
		r" ([0-9A-F]{8}), each half the one before, and the rest ([0-9A-F]{8}), level \5's\.\)", text), where, "the levels")
	low, high, zero, measured, base, first, last, rest = m.groups()
	low, high, base = int(low), int(high), int(base)
	planes = {level: int(first, 16) >> (level - low) for level in range(low, high + 1)}
	if planes[high] != int(last, 16) or planes[base] != int(rest, 16):
		raise SpecError(f"{where}: the planes don't halve from {first} to {last} with level {base}'s {rest}")
	unchanged = [int(zero)]
	for item in re.split(r", | and ", measured):
		r = need(re.fullmatch(r"(\d+) to (\d+)|(\d+)|([0-9A-F]+)H", item), where, item)
		if r.group(1):
			unchanged += range(int(r.group(1)), int(r.group(2)) + 1)
		else:
			unchanged.append(int(r.group(3)) if r.group(3) else int(r.group(4), 16))
	return base, planes, unchanged


def write_turns(writer, name):
	"""list_turns.txt (#361): each angle's cosine and sine with their sign, then calls as list_sprites.txt's; and
	list_sines.txt (#271): each angle's two sizes. Both read through the coordinate limits as their heads say."""
	lines = read_lines(writer.spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	limits = need(re.search(r"(\d+\.\d+) and (\d+\.\d+) on both sides" if name == "list_turns" else
		r"each size is (\d+\.\d+) less the last x that returns 1 \(the cosine\), and (\d+\.\d+) less the last y", head),
		f"records/{name}.txt's head", "the coordinate limits").groups()
	if name == "list_turns":
		m = need(re.search(r"read with texture (\d+) \(\d+ dots across\), the scale across 1/(\d+), the scale down (\d+), the zoom"
			r" point at the top left \(dir ([0-9A-F]{4})\) and z (\d+\.\d+)", head), "records/list_turns.txt's head", "the reading")
		texno, divisor, down, dir_, z = m.groups()
		scale_x = f"(FIXED)(65536 / {divisor})"
		writer.turns_sha = need(re.search(r"from angle 0001 on, is ([0-9a-f]{64})", head), "records/list_turns.txt's head",
			"the SHA-256").group(1)
	else:
		m = need(re.search(r"read with texture (\d+) \(\d+ dots across\), the scale across (\d+\.\d+) and the scale down"
			r" (\d+), at z (\d+\.\d+)", head), "records/list_sines.txt's head", "the reading")
		texno, across, down, z = m.groups()
		scale_x = f"toFIXED({across})"
		# //? The head doesn't name dir: its corners at the cosine and the sine "plus and minus" from the position are the
		# zoom point at the center's, which list_sort.txt's H has (dir 2, sprite.md: 0 is the center).
		dir_ = need(re.search(r"&\(SPR_ATTR\)\{ \d+, \w+, c, \d+, (\d+) \}", writer.definitions["H"]),
			"records/list_sort.txt's head", "H's dir").group(1)
	writer.body.append(f"\treplay_turns_setup({texno}, {scale_x}, {down}, 0x{int(dir_, 16):04X}, toFIXED({z}),"
		f" toFIXED({limits[0]}), toFIXED({limits[1]}));")
	reading = False
	for number, line in enumerate(lines, 1):
		if not line or line.startswith("#"):
			continue
		where = f"records/{name}.txt:{number}"
		pattern = r"turn ([0-9A-F]{4}) (-?\d+) (-?\d+)" if name == "list_turns" else r"([0-9A-F]{4}) (\d+) (\d+)"
		m = re.fullmatch(pattern, line)
		if not m:
			if name == "list_sines":
				raise SpecError(f"{where}: can't be read: {line[:100]}")
			if reading:
				# The readings' last calls are still in the frame's list.
				writer.body.append(f"\t{RESET}")
				reading = False
			write_call_line(writer, name, number, line)
			continue
		reading = True
		writer.count.turn_cases += 1
		angle, cosine, sine = m.group(1), int(m.group(2)), int(m.group(3))
		case = f"line {number}"
		cosine = writer.maybe_wrong(cosine, case)
		writer.count.cases += 1
		writer.count.values += 2
		function = "replay_turn" if name == "list_turns" else "replay_turn_sizes"
		writer.body += [f'\treplay_case("{case}");', f"\t{function}(0x{angle}, {cosine}, {sine});"]
	if name == "list_turns":
		if writer.pc:
			writer.body.append("\treplay_turns_all();")
		else:
			writer.skip(TURNS_SHA, 0xFFFF)
	writer.body.append(f"\t{RESET}")


# Between two states: the calls' list out, and slInitSystem's window, near plane and screen distance back.
RESET = "replay_quiet(); replay_reset();"

# list_limits.txt's parts: a regular expression of the comment each one starts with, and its name here.
LIMIT_PARTS = (
	("polygons", r"# MaxPolygons (?P<polygons>\d+), SortListSize (?P<sort>\d+), SpriteBufSize (?P<sprite>\d+),"
		r" MaxVertices (?P<vertices>\d+): one program"),
	("vertices", r"# MaxVertices (?P<vertices>\d+) \(MaxPolygons (?P<polygons>\d+)\): one program"),
	("usual", r"# MaxPolygons (?P<polygons>\d+) and the usual sizes: one program.*"),
	("sort_list", r"# SortListSize (?P<sort>\d+) \(\d+ entries of \d+ bytes\).*each scenario is its own program.*"),
	("sprite_buf", r"# SpriteBufSize (?P<sprite>\d+) \(\d+ times \d+ bytes\).*each scenario is its own program.*"),
)
USUAL = {"polygons": 1700, "vertices": 2500, "sort": 20472, "sprite": 122832}	# work.c's USUAL_ sizes


def limit_parts(spec):
	"""[(name, sizes, [(number, lines)])] of list_limits.txt."""
	parts = []
	lines = read_lines(spec, "list_limits")
	found = scenarios(lines, "list_limits")
	for number, scenario in found:
		if scenario is None:
			for name, pattern in LIMIT_PARTS:
				m = re.fullmatch(pattern, lines[number - 1])
				if m:
					sizes = dict(USUAL)
					sizes.update({k: int(v) for k, v in m.groupdict().items()})
					parts.append((name, sizes, []))
		elif not parts:
			raise SpecError(f"records/list_limits.txt:{number}: a scenario before the first part")
		else:
			parts[-1][2].append((number, scenario))
	if [p[0] for p in parts] != [name for name, _p in LIMIT_PARTS] or not all(p[2] for p in parts):
		raise SpecError(f"records/list_limits.txt: its parts are {[p[0] for p in parts]}")
	return parts


def write_run(writer, name, only_part=None):
	"""One run of a file (or of one part of list_limits.txt)."""
	writer.file = name
	if name == "list_limits":
		for part, sizes, found in limit_parts(writer.spec):
			if only_part and part != only_part:
				continue
			writer.open_run(f"{name}:{part}")
			writer.body.append(f"\tREPLAY_SIZES({sizes['polygons']}, {sizes['vertices']}, {sizes['sort']}, {sizes['sprite']});")
			for number, scenario in found:
				write_scenario(writer, name, number, scenario, {"vertices": part == "vertices"})
			writer.close_run()
			writer.body.append("\tREPLAY_SIZES(" + ", ".join(str(USUAL[k]) for k in ("polygons", "vertices", "sort", "sprite")) + ");")
		return
	writer.open_run(name)
	if name == "list_sort":
		write_sort(writer, name)
	elif name in ("list_sprites", "list_corners"):
		write_calls(writer, name)
	elif name == "list_z":
		write_z(writer, name)
	elif name == "list_corners_out":
		write_corners_out(writer, name)
	elif name in ("list_turns", "list_sines"):
		write_turns(writer, name)
	else:
		state = {}
		for number, scenario in scenarios(read_lines(writer.spec, name), name):
			if scenario is not None:
				write_scenario(writer, name, number, scenario, state)
		if name == "list_models":
			write_key_planes(writer, name)
			write_options(writer, name)
	if writer.count.cases == 0:
		raise SpecError(f"records/{name}.txt has no case")
	writer.close_run()


def program(writer):
	d = writer.definitions
	quad = d["quad"]
	out = ["/* Written by sgl_list.py from spec/sgl/records/: not to be kept or edited. */", "",
		'#include "replay.h"', '#include "list_internal.h"', "",
		"#ifdef SGL_HOST_TEST",
		"void replay_sizes(uint32_t polygons, uint32_t vertices, uint32_t sort_list, uint32_t sprite_buf);",
		"#define REPLAY_SIZES(p, v, l, s)\treplay_sizes(p, v, l, s)", "#else",
		"#define REPLAY_SIZES(p, v, l, s)\tdo { } while (0)\t/* the disc's own (work.c) */", "#endif", "",
		f"TEXTURE replay_textures[] __attribute__((aligned(4))) = {{ {d['textures']} }};",
		"static FIXED replay_light[] __attribute__((unused)) = { 0, 0, toFIXED(1.0) };", "",
		f"#define CALL_S(c, z)\t{d['S']}", f"#define CALL_H(c, z)\t{d['H']}", f"#define CALL_D(c, z)\t{d['D']}", "",
		f"static POINT quad_points[] = {{ {', '.join(units(p) for p in quad['points'])} }};",
		f"static POLYGON quad_faces[] = {{ {{ {units(quad['normal'])}, {{ {', '.join(quad['vertices'])} }} }} }};",
		"#define QUADS\t256", "static ATTR quad_attributes[QUADS];", "static PDATA quads[QUADS];", "",
		"static __attribute__((unused)) int", "CALL_P(uint32_t color, FIXED z)", "{",
		"\tPDATA * const quad = &quads[color % QUADS];", "\tint returned;", "",
		"\tquad_attributes[color % QUADS] = (ATTR)"
		f"{{ {quad['plane']}, {quad['sort']}, 0, {quad['mode']}, (uint16_t)color, 0, (uint16_t){quad['dir']} }};",
		"\t*quad = (PDATA){ quad_points, sizeof(quad_points) / sizeof(quad_points[0]), quad_faces, 1,",
		"\t    &quad_attributes[color % QUADS] };",
		"\tslPushMatrix();", "\tslTranslate(0, 0, z);", "\treturned = slPutPolygon(quad);", "\tslPopMatrix();", "",
		"\treturn returned;", "}", ""]
	out += writer.top
	out += ["void", "replay_cases(void)", "{"] + writer.body + ["}"]
	return "\n".join(out) + "\n"


def check_files(spec):
	"""Every list_*.txt of the records is replayed or in NOT_REPLAYED."""
	names = sorted(p.stem for p in (Path(spec) / "sgl" / "records").glob("list_*.txt"))
	for name in FILES + tuple(NOT_REPLAYED):
		if name not in names:
			raise SpecError(f"records/{name}.txt is missing")
	for name in names:
		if name not in FILES and name not in NOT_REPLAYED:
			raise SpecError(f"records/{name}.txt: nothing replays it")


def new_writer(args):
	writer = Writer(args.spec, args.wrong)
	writer.pc = bool(args.cc)
	writer.turns_sha = None
	writer.definitions = read_definitions(writer)
	return writer


def check_output(text, writers, wrong):
	"""Compares a program's output with what was written: how many problems there are."""
	bad = 0
	done = dict(re.findall(r"^FILE (\S+) (.*) diffs \d+\r?$", text, re.M))
	diffs = {name: int(n) for name, n in re.findall(r"^FILE (\S+) .* diffs (\d+)\r?$", text, re.M)}
	for writer in writers:
		for run, counts in writer.counts.items():
			expected = [case for name, case in writer.wrong_expected if name == run]
			problems = []
			if done.get(run) != counts.text():
				problems.append(f"it compared {done.get(run, 'nothing')}, where its records have {counts.text()}")
			found = set(re.findall(rf"^DIFF {re.escape(run)} (\[[^\]]+\]|line \d+),", text, re.M))
			if wrong:
				if found != set(expected) or not diffs.get(run):
					problems.append(f"it differs in {sorted(found)}, and the wrong value is in {expected}")
			elif diffs.get(run, 1):
				problems.append(f"{diffs.get(run, 'unknown')} differences")
			note = f", and the wrong value in {expected[0]} is found ({diffs.get(run)} differences)" if wrong and not problems else ""
			print(f"{'FAIL' if problems else 'ok  '} {run}: {counts.text()}{'' if wrong else f', {diffs.get(run)} differences'}{note}")
			for problem in problems:
				print(f"     {problem}")
			bad += bool(problems)
	if not re.search(r"^done\r?$", text, re.M):
		print("FAIL the program didn't reach its end")
		bad += 1
	return bad


def check_turns(text, sha):
	"""The 65535 angles replay_turns_all printed: each a cosine and a sine with one side of each axis at 0, and their
	SHA-256 as list_turns.txt computes it (two big-endian 32-bit words an angle, from 0001 on)."""
	if sha is None:
		return 0
	found = re.findall(r"^TURN ([0-9A-F]{4}) (-?\d+) (-?\d+)( both)?\r?$", text, re.M)
	angles = [int(a, 16) for a, _c, _s, _b in found]
	both = [a for a, _c, _s, b in found if b]
	data = b"".join(int(c).to_bytes(4, "big", signed=True) + int(s).to_bytes(4, "big", signed=True) for _a, c, s, _b in found)
	got = hashlib.sha256(data).hexdigest()
	problems = []
	if angles != list(range(1, 0x10000)):
		problems.append(f"{len(angles)} angles printed, not 0001 to FFFF in order")
	if both:
		problems.append(f"{len(both)} angles show a value on both sides of an axis, the first {both[0]}")
	if got != sha:
		problems.append(f"their SHA-256 is {got}, where the record has {sha}")
	print(f"{'FAIL' if problems else 'ok  '} list_turns: the {len(angles)} angles from 0001 to FFFF"
		+ ("" if problems else f", SHA-256 {got[:16]}..., the record's"))
	for problem in problems:
		print(f"     {problem}")
	return 1 if problems else 0


def left_totals(writers):
	"""What the writers left out, {(file, reason): how many}, summed over the programs (the native's are several)."""
	totals = {}
	for writer in writers:
		for file, reasons in writer.left.items():
			for reason, count in reasons.items():
				totals[(file, reason)] = totals.get((file, reason), 0) + count
	return totals


def check_left(totals, native, quiet=False):
	"""What was left out against LEFT_EXPECTED (and LEFT_NATIVE on the native), pair by pair (#18): how many
	problems there are. Each is printed as a left line, so the count stays in the output."""
	expected = {**LEFT_EXPECTED, **(LEFT_NATIVE if native else {})}
	problems = []
	for key in sorted(set(totals) | set(expected)):
		file, reason = key
		got, want = totals.get(key, 0), expected.get(key, 0)
		if not quiet:
			print(f"left {file}: {got} {reason}" + ("" if got == want else f" (LEFT_EXPECTED: {want})"))
		if got != want:
			problems.append(f"{file}: {got} {reason}, where LEFT_EXPECTED has {want}")
	for name, reason in NOT_REPLAYED.items():
		if not quiet:
			print(f"left {name}: all of it, {reason}")
		problems.append(f"{name}: not replayed, which LEFT_EXPECTED has no place for")
	if not quiet:
		print(f"{'FAIL' if problems else 'ok  '} left: {sum(totals.values())} things in {len(totals)} (file, reason) "
			f"pairs" + ("" if problems else ", each LEFT_EXPECTED's"))
		for problem in problems:
			print(f"     {problem}")
	return len(problems)


def run_pc(args, folder):
	writer = new_writer(args)
	for name in FILES:
		write_run(writer, name)
	cases = folder / "cases.c"
	cases.write_text(program(writer), encoding="utf-8", newline="\n")
	# sgl_internal.h includes the register offsets sgl_registers.py writes: none is used here.
	(folder / "sgl_host_map.h").write_text("/* none */\n", encoding="utf-8")
	libsgl = Path(args.libsgl)
	exe = folder / ("t.exe" if os.name == "nt" else "t")
	includes = [x for path in (PROJECT, folder, libsgl, libsgl / "include") for x in ("-I", str(path))]
	cmd = [args.cc, "-std=c11", "-O1", "-DSGL_HOST_TEST", "-Wall", "-Wno-int-to-pointer-cast",
		"-o", str(exe), *includes, str(cases),
		str(PROJECT / "replay.c"), str(PROJECT / "work.c"),
		*[str(libsgl / f"{name}.c") for name in ("list", "sprite", "polygon", "perspective", "math")]]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		print("FAIL it doesn't build:\n" + (r.stdout + r.stderr)[-4000:])
		return 1
	if r.stderr.strip():
		print("warnings:\n" + r.stderr[-2000:])
	r = subprocess.run([str(exe)], capture_output=True, text=True)
	for line in [line for line in r.stdout.splitlines() if line.startswith("DIFF")][:args.errors]:
		print(line)
	bad = check_left(left_totals([writer]), native=False)
	bad += check_output(r.stdout, [writer], args.wrong)
	bad += check_turns(r.stdout, writer.turns_sha)
	if r.returncode:
		print(f"FAIL the program ended with code {r.returncode}")
		bad += 1
	return bad


def run_native(args, folder):
	import buildlog
	import framecheck
	from sci_out import parse_sci_out, read_cache

	run = framecheck.resolve_run(args)
	print(f"emulator: {run}")
	if run.kind != "native":
		print("sgl_list.py: --sci-out is the native emulator's (chevoz_headless, #149)")
		return 1
	cases = folder / "cases"
	cases.mkdir(exist_ok=True)
	# A disc for each file, since all their cases together don't fit in work RAM, and for each part of the limits.
	programs = [(name[len("list_"):], USUAL, [(name, None)]) for name in FILES if name != "list_limits"]
	programs += [(f"limits_{part}", sizes, [("list_limits", part)]) for part, sizes, _f in limit_parts(args.spec)]
	writers = {}
	for name, _sizes, runs in programs:
		writer = writers[name] = new_writer(args)
		for file, part in runs:
			write_run(writer, file, part)
		(cases / f"cases_{name}.c").write_text(program(writer), encoding="utf-8", newline="\n")
	(cases / "programs.cmake").write_text("set(SGL_LIST_PROGRAMS\n" + "".join(
		f"\t{name}:{s['polygons']}:{s['vertices']}:{s['sort']}:{s['sprite']}\n" for name, s, _r in programs)
		+ ")\n", encoding="utf-8", newline="\n")

	entries = read_cache(Path(args.reference).resolve() / "CMakeCache.txt")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	configure = [cmake, "-S", str(PROJECT), "-B", str(folder / "build"), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={Path(entries['CMAKE_HOME_DIRECTORY']).as_posix()}",
		f"-DSGL_LIST_CASES={cases.as_posix()}", "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	for cmd in (configure, [cmake, "--build", str(folder / "build")]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

	bad = check_left(left_totals(writers.values()), native=True)
	for name, writer in writers.items():
		# A frame for each case and value the program tries, with its own, plus the boot and the serial output.
		frames = SAFETY_FRAMES + sum((c.cases - c.turn_cases) * (FRAMES + 4) + c.turn_cases + c.values // SWEEP_FRAME * 2
			for c in writer.counts.values())
		out = folder / f"sci-{name}.txt"
		r = subprocess.run([str(run.path), str(folder / "build" / f"sgl_list_{name}.cue"), str(frames), run.bios,
			"--sci-out", str(out)], capture_output=True, text=True)
		if r.returncode or not out.is_file():
			print(f"FAIL {name}: the emulator ended with code {r.returncode}\n{r.stderr[-1000:]}")
			bad += 1
			continue
		text = bytes(byte for (_f, cpu, _c, byte) in parse_sci_out(out) if cpu == "master").decode("ascii", "replace")
		print(f"-- {name}, {frames} frames")
		for line in [line for line in text.splitlines() if line.startswith("DIFF")][:args.errors]:
			print(line)
		bad += check_output(text, [writer], args.wrong)
	return bad


# A rule broken in the code, in one place each: (the rule, the file, the text, what it becomes, the run that must
# report it first among the ones that do).
BROKEN = (
	("equal keys in call order", "list.c", "for (uint32_t k = 0; k < _sgl_list.slot_count; k++) {\n\t\tsgl_slot_t * const slot = &_sgl_list.slots[k];",
		"for (uint32_t k = 0; k < _sgl_list.slot_count; k++) {\n\t\tsgl_slot_t * const slot = &_sgl_list.slots[_sgl_list.slot_count - 1 - k];",
		"list_sort"),
	("the greatest key first", "list.c", "for (uint32_t k = SGL_SORT_BUCKETS; k > 0; k--) {\n\t\t\tif (_sgl_sort_tails[k - 1]",
		"for (uint32_t j = SGL_SORT_BUCKETS, k = 1; j > 0; j--, k++) {\n\t\t\tif (_sgl_sort_tails[k - 1]", "list_sort"),
	("the key less the near plane", "sprite.c", "slot->key = _sgl_dot(z - near);", "slot->key = _sgl_dot(z);", "list_depth"),
	("z greater than the near plane", "sprite.c", "if ((z <= near) ||", "if ((z < near) ||", "list_z"),
	("slWindow's depth", "list.c", "near + (int64_t)window->depth", "(int64_t)window->depth", "list_z"),
	("the limit across", "sprite.c", "#define SGL_LIMIT_X\t320", "#define SGL_LIMIT_X\t321", "list_z"),
	("slDispSpriteHV's x by its whole part", "sprite.c", "_sgl_x_allowed(whole_x, window)",
		"_sgl_x_allowed(pos[SGL_POS_X], window)", "list_z"),
	("the corner inside the window", "list.c", "(x <= right) && (y >= top)", "(x < right) && (y >= top)", "list_corners"),
	("CMDCTRL turned over across", "list.c", "command[SGL_CMD_CTRL] ^= SGL_CTRL_FLIP_ACROSS;", "", "list_corners"),
	("CMDCTRL turned over down", "list.c", "command[SGL_CMD_CTRL] ^= SGL_CTRL_FLIP_DOWN;", "", "list_corners"),
	("the four outside: -v - 1 below 0", "list.c", "return (v >= 0) ? v : (-v - 1);", "return (v >= 0) ? v : -v;",
		"list_corners_out"),
	("the four outside: the earliest on a tie", "list.c", "if (weight < least) {", "if (weight <= least) {",
		"list_corners_out"),
	("the four outside: A by its signs", "list.c", "if ((xa < 0) != (ya < 0)) {", "if (false) {", "list_corners_out"),
	("a scaled size less 1", "sprite.c", "(uint16_t)(dots - 1) : 0", "(uint16_t)dots : 0", "list_sprites"),
	("slSetSprite's own LINK", "sprite.c", "command[SGL_CMD_LINK] = sprite->LINK;", "", "list_sprites"),
	("a second window's tables", "list.c", "\t\t\t_sgl_list_second_window_add();", "\t\t\t;", "list_frames"),
	("the first window holds", "list.c", "_sgl_list.first_window = _sgl_list.windows[0];",
		"_sgl_list.first_window = _sgl_list.windows[0] = _sgl_list.windows[_sgl_list.window];", "list_frames"),
	("nothing written past END", "list.c", "_sgl_list_end_write(SGL_TABLE_FIRST + _sgl_list.transfer_count);",
		"_sgl_list_end_write(SGL_TABLE_FIRST + _sgl_list.transfer_count);\n"
		"\t_sgl_list_word_write(SGL_TABLE_FIRST + _sgl_list.transfer_count + 1, SGL_CMD_COLR, 0);", "list_frames"),
	("MaxPolygons", "list.c", "(slots > (MaxPolygons - _sgl_list.slot_count))", "(slots > (MaxPolygons + 1 - _sgl_list.slot_count))",
		"list_limits:polygons"),
	("MaxVertices", "list.c", "(points > (MaxVertices - _sgl_list.point_count))",
		"(points >= (MaxVertices - _sgl_list.point_count))", "list_limits:vertices"),
	("SortListSize", "list.c", "if (count >= (SortListSize / SGL_TRANSFER_BYTES))",
		"if (count > (SortListSize / SGL_TRANSFER_BYTES))", "list_limits:sort_list"),
	("the perspective's scale cut to 16.16", "polygon.c", "point->x = (int16_t)(((int64_t)point->view[SGL_X] * scale) >> 32);",
		"point->x = (int16_t)((int64_t)point->view[SGL_X] * dist / point->view[SGL_Z] >> SGL_FIXED_SHIFT);",
		"list_models"),
	# Near and far by the key alone (#507, polygon.md): the rule before it left out a face with any corner at the near
	# plane or nearer, or past the far limit; and UseNearClip's half of the near plane.
	("near and far by the key", "polygon.c", "if (!_sgl_key_drawn(face_key,",
		"if ((depths[0] <= model.near) || (depths[1] <= model.near) || (depths[2] <= model.near) || (depths[3] <= model.near)"
		" || (depths[0] > far) || (depths[1] > far) || (depths[2] > far) || (depths[3] > far) || !_sgl_key_drawn(face_key,",
		"list_models"),
	("UseNearClip above half the near plane", "polygon.c", "(attr->sort & UseNearClip) != 0", "false", "list_models"),
	("the far limit by the key", "polygon.c", "return (depth <= far);", "return true;", "list_models"),
	# A face's options (#508, polygon.md): the light's index from the front and from the back, each channel moved by
	# it, the depth's level, Gouraud's bit with UseDepth, and the texture's words.
	("the light's index from the front", "polygon.c", "(away ? d : -(int64_t)d)", "(away ? -(int64_t)d : d)", "list_models"),
	("each channel moved by the light", "polygon.c", "+ index - SGL_LIGHT_INDEX_MIDDLE;", "+ index;", "list_models"),
	("the depth's level by the shift", "polygon.c", "(over >> shift)", "over", "list_models"),
	("Gouraud's bit with UseDepth", "polygon.c", "command[SGL_CMD_PMOD] |= CL_Gouraud;", "", "list_models"),
	("the texture's words", "polygon.c", "command[SGL_CMD_SRCA] = texture->CGadr;", "", "list_models"),
	("the normal against the first point", "polygon.c", "return (dot >= 0);", "return (normal[SGL_Z] >= 0);", "list_models"),
	("slDispPolygon without perspective", "polygon.c", "return _sgl_model_add(model, false,", "return _sgl_model_add(model, true,",
		"list_models"),
	("SORT_CEN, the mean of the four", "polygon.c", "return (FIXED)(sum >> 2);", "return (FIXED)(((int64_t)least + greatest) >> 1);",
		"list_depth"),
	# A SORT_BFR face with no drawn face before it has key 0, which the near plane leaves out too since #507: the
	# control draws it with a key just past the near plane instead, as if it had one.
	("SORT_BFR without a face before", "polygon.c", "if ((sort == SORT_BFR) && !drawn) {\n\t\t\tcontinue;",
		"if ((sort == SORT_BFR) && !drawn) {\n\t\t\tkey = (uint16_t)((model.near >> SGL_FIXED_SHIFT) + 1);", "list_depth"),
	# slPerspective and slZdspLevel (#506, polygon.md): the half angle (a + 4) / 8, the true tangent up to 45 degrees
	# and the record's above, and the levels 1 to 7 only (the rule before #506 took any level, up to 31).
	("slPerspective's half angle from a + 4", "perspective.c", "#define SGL_PERSPECTIVE_HALF_ROUND\t4",
		"#define SGL_PERSPECTIVE_HALF_ROUND\t0", "list_z"),
	("the true tangent up to 45 degrees", "perspective.c", "const FIXED t = _sgl_tan_table[j];",
		"const FIXED t = _sgl_tan_table[j] + (j < 2048);", "list_z"),
	("the record's tangent above 45 degrees", "perspective.c", "const FIXED t = _sgl_tan_table[j];",
		"const FIXED t = _sgl_tan_table[j] + (j > 2048);", "list_z"),
	("slZdspLevel takes 1 to 7 only", "list.c",
		"if ((level >= SGL_ZDSP_LEVEL_MIN) && (level <= SGL_ZDSP_LEVEL_MAX)) {\n\t\t_sgl_list.zdsp_level = level;",
		"{\n\t\t_sgl_list.zdsp_level = (level > 31) ? 31 : level;", "list_z"),
	# slDispSpriteHV's turn (#401, sprite.md): #271's rule, a corner's two products rounded together; the second quarter
	# from 8192 - k; a negative value only the opposite; v plus 1 everywhere; and the zoom point on the right not turning.
	("each product rounded on its own", "sprite.c",
		"corner[0][0] = pos[SGL_POS_X] + _sgl_hv_product(py, sine) - _sgl_hv_product(px, cosine);\n"
		"\tcorner[0][1] = pos[SGL_POS_Y] - _sgl_hv_product(px, sine) - _sgl_hv_product(py, cosine);",
		"corner[0][0] = pos[SGL_POS_X] + ((py * sine - px * cosine) >> SGL_FIXED_SHIFT);\n"
		"\tcorner[0][1] = pos[SGL_POS_Y] + ((-px * sine - py * cosine) >> SGL_FIXED_SHIFT);", "list_turns"),
	("the second quarter from 8191 - k", "sprite.c", "(SGL_HV_QUARTER_STEPS - 1 - k)", "(SGL_HV_QUARTER_STEPS - k)", "list_turns"),
	("a negative value the NOT of the positive one", "sprite.c", "return (quarter < 2) ? v : ~v;", "return (quarter < 2) ? v : -v;",
		"list_turns"),
	("v plus 2 below 4096", "sprite.c", "#define SGL_HV_LOW_ADD\t\t2", "#define SGL_HV_LOW_ADD\t\t1", "list_sines"),
	("the zoom point on the right turns across", "sprite.c", "if (column == SGL_HV_ZOOM_FAR) {", "if (false) {", "list_turns"),
)


def controls(args):
	bad = 0

	def run_on(name, expect, spec=None, libsgl=None, code=1):
		nonlocal bad
		r = subprocess.run([sys.executable, str(Path(__file__).resolve()), "--cc", args.cc, "--errors", "1000000",
			"--spec", str(spec or args.spec), "--libsgl", str(libsgl or args.libsgl)], capture_output=True, text=True)
		out = r.stdout + r.stderr
		problems = [f"nothing says {e}" for e in expect if not re.search(e, out, re.M)]
		if r.returncode != code:
			problems.append(f"it ended with code {r.returncode}, not {code}")
		if "doesn't build" in out:
			problems.append("it doesn't build: " + out[:300])
		found = re.findall(r"^FAIL (\S+): ", out, re.M)
		print(f"{'FAIL' if problems else 'ok  '} control {name}: " + ("; ".join(problems) or
			f"it fails as it must{', in ' + ', '.join(found) if found else ''}"))
		bad += bool(problems)

	for rule, file, old, new, where in BROKEN:
		folder = Path(tempfile.mkdtemp(prefix="sgl-list-control-"))
		try:
			shutil.copytree(args.libsgl, folder / "libsgl")
			source = folder / "libsgl" / file
			text = source.read_text(encoding="utf-8")
			if text.count(old) != 1:
				print(f"FAIL control {rule}: {file} has its text {text.count(old)} times")
				bad += 1
				continue
			source.write_text(text.replace(old, new), encoding="utf-8", newline="\n")
			run_on(f"the code without {rule}", [rf"^DIFF {re.escape(where)} ", rf"^FAIL {re.escape(where)}: "],
				libsgl=folder / "libsgl")
		finally:
			shutil.rmtree(folder, ignore_errors=True)

	def on_records(name, change, expect):
		folder = Path(tempfile.mkdtemp(prefix="sgl-list-control-"))
		try:
			shutil.copytree(args.spec, folder / "spec")
			change(folder / "spec" / "sgl" / "records")
			run_on(name, expect, spec=folder / "spec", code=2)
		finally:
			shutil.rmtree(folder, ignore_errors=True)

	def replace_line(records, name, find, new):
		path = records / f"{name}.txt"
		lines = path.read_text(encoding="utf-8").split("\n")
		k = next(k for k, line in enumerate(lines) if find in line and not line.startswith("#"))
		lines[k:k + 1] = [] if new is None else [new(lines[k])]
		path.write_text("\n".join(lines), encoding="utf-8", newline="\n")

	for name in FILES + tuple(NOT_REPLAYED):
		on_records(f"records/{name}.txt left out", lambda records, n=name: (records / f"{n}.txt").unlink(),
			[rf"^FAIL records/{name}\.txt is missing$"])
	on_records("a file of the list's that nothing replays",
		lambda records: shutil.copy(records / "list_z.txt", records / "list_more.txt"),
		[r"^FAIL records/list_more\.txt: nothing replays it$"])
	for name, find in (("list_frames", "every frame"), ("list_depth", "every frame"), ("list_models", "every frame"),
			("list_limits", "every frame")):
		on_records(f"a line that can't be read in records/{name}.txt",
			lambda records, n=name, f=find: replace_line(records, n, f, lambda line: line.replace("every frame", "each frame")),
			[rf"^FAIL records/{name}\.txt:\d+: can't be read"])
	for name in ("list_sort", "list_sprites", "list_corners"):
		on_records(f"a line that can't be read in records/{name}.txt",
			lambda records, n=name: replace_line(records, n, " -> ", lambda line: line.replace(" -> ", " => ")),
			[rf"^FAIL records/{name}\.txt:\d+: can't be read"])
	on_records("a line that can't be read in records/list_z.txt",
		lambda records: replace_line(records, "list_z", "returns 1 for", lambda line: line.replace("returns 1", "gives 1")),
		[r"^FAIL records/list_z\.txt:\d+: can't be read"])
	on_records("a command without its last word in records/list_frames.txt",
		lambda records: replace_line(records, "list_frames", "      0000 0000 00A8", lambda line: line[:-5]),
		[r"^FAIL records/list_frames\.txt:\d+: can't be read"])
	on_records("a frame's list without a command in records/list_frames.txt",
		lambda records: replace_line(records, "list_frames", "      0000 0000 00A8", None),
		[r"^FAIL records/list_frames\.txt:\d+: 0 tables, where it says 1 command"])
	on_records("a scenario that ends before its lists in records/list_models.txt",
		lambda records: replace_line(records, "list_models", "    every frame: 0 commands", None),
		[r"^FAIL records/list_models\.txt:\d+: the scenario has no list"])
	on_records("a model left out of records/list_models.txt",
		lambda records: replace_line(records, "list_models", "    m1: points", None),
		[r"^FAIL records/list_models\.txt:\d+: .* uses m1, which isn't given"])

	# What is left out, one more of one pair than LEFT_EXPECTED has (#18): the check must report it.
	writer = new_writer(args)
	for name in FILES:
		write_run(writer, name)
	totals = left_totals([writer])
	first = sorted(totals)[0]
	totals[first] += 1
	found = check_left(totals, native=False, quiet=True)
	print(f"{'ok  ' if found == 1 else 'FAIL'} control one more {first[0]} left out than LEFT_EXPECTED says: "
		f"{found} problems, where it must be 1")
	bad += found != 1

	r = subprocess.run([sys.executable, str(Path(__file__).resolve()), "--cc", args.cc, "--wrong", "--spec", str(args.spec),
		"--libsgl", str(args.libsgl)], capture_output=True, text=True)
	print(f"{'FAIL' if r.returncode else 'ok  '} control a wrong value in each file:")
	print("\n".join("     " + line for line in r.stdout.splitlines() if line.startswith(("ok", "FAIL", "     "))))
	bad += r.returncode != 0
	print("ok" if bad == 0 else f"FAIL {bad} controls")
	return 1 if bad else 0


def main():
	parser = argparse.ArgumentParser(description="libsgl's VDP1 list against spec/'s records")
	parser.add_argument("reference", nargs="?", help="on the native: the reference build of the sdk")
	parser.add_argument("--cc", help="on the PC, with this C compiler (gcc or clang)")
	parser.add_argument("--spec", default=str(SPEC_ROOT), help="read this copy of spec/ (the controls')")
	parser.add_argument("--libsgl", default=str(LIBSGL), help="on the PC, build this copy of libsgl (the controls')")
	parser.add_argument("--keep", help="work in this folder and keep it")
	parser.add_argument("--errors", type=int, default=40, help="how many differences to print")
	parser.add_argument("--wrong", action="store_true", help="a wrong value in each file: only those must differ")
	parser.add_argument("--controls", action="store_true", help="run the controls, on the PC")
	if "--cc" not in sys.argv:
		import framecheck
		framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if bool(args.cc) == bool(args.reference):
		parser.error("either --cc (on the PC) or the reference build (on the native)")
	if args.controls:
		if not args.cc:
			parser.error("--controls needs --cc")
		return controls(args)

	folder = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="sgl-list-"))
	folder.mkdir(parents=True, exist_ok=True)
	try:
		check_files(args.spec)
		bad = run_pc(args, folder) if args.cc else run_native(args, folder)
	except SpecError as error:
		print(f"FAIL {error}")
		return 2
	finally:
		if not args.keep:
			shutil.rmtree(folder, ignore_errors=True)
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
