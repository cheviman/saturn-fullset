#!/usr/bin/env python3
"""
Name:         sgl_list.py
Description:  libsgl's VDP1 list, sprites and flat models against spec/sgl/records/list_*.txt (#18, #271): writes
              the records' calls as programs, runs them on the PC or on the native emulator, and compares VDP1's
              command tables word by word and what each call returned.
Version:      0.28.0
Created:      30-11-2026
Modified:     29-12-2026 (0.28.0: list_near_key.txt replayed, #1056),
              29-12-2026 (0.27.0: list_far_calls.txt, list_least_z.txt and list_near_out.txt replayed, #1056),
              29-12-2026 (0.26.0: list_dirs.txt's 128 calls replayed in place of the ones made from list_corners.txt
              by sprite.md's sentence, #549),
              29-12-2026 (0.25.0: where each program starts and the other file's scenarios it ran are read from the
              records' "# program" lines, #548),
              25-12-2026 (0.24.1: the control on a channel moved by the light follows light_level_color's text
              since #1030),
              25-12-2026 (0.24.0: lit faces with a texture, #508, the depth's levels below its step, #626, the points far
              out and slNearClipFlag, #386, and the controls on the walk of #1044),
              24-12-2026 (0.23.0: gamemath's own sources over sdk/host on the PC, #960),
              22-12-2026 (0.22.4: four controls follow libmic3d's text since #928),
              02-12-2026 (0.2.0: slDispSpriteHV's turn, list_turns.txt and list_sines.txt, #401)
              05-12-2026 (0.3.0: what is left out is a counted result, LEFT_EXPECTED; nothing written past END
              is the END table's block now, #18, #319)
              06-12-2026 (0.4.0: polygon.c is in libsgl.a with sl_def.h's Single_Plane and Dual_Plane, #386)
              06-12-2026 (0.5.0: list_corners_out.txt, the corner put first with all four outside, #386)
              07-12-2026 (0.6.0: slPerspective's scenarios, and slZdspLevel's levels from polygon.md, #506)
              07-12-2026 (0.7.0: polygon.md's faces drawn by their key across the near plane and the far limit, #507)
              07-12-2026 (0.8.0: polygon.md's lit, depth and textured quads, #508)
              07-12-2026 (0.9.0: #386's items 10 to 14 and 16 compared: each line's frames with SpriteBuf's history,
              each file's texture table, dir 0012, 0022 and 0032 turned over, SpriteBuf's halves; the late frame on
              the native, #511, #509, #510; joined with 0.6.0 to 0.8.0)
              07-12-2026 (0.9.1: NOT_REPLAYED an expected list, as LEFT_EXPECTED: sprite.md's two records of #513,
              whose libsgl side is #526)
              07-12-2026 (0.10.0: the 16th word as sprite.md corrects it, what VDP1 VRAM held, with a case that
              marks it, #509, #511)
              07-12-2026 (0.11.0: system.md's frames with a negative frame count, negative.c on the PC and the
              native, #505)
              08-12-2026 (0.12.0: #513's two records replayed, list_corners_turned.txt and list_corners_quads.txt;
              NOT_REPLAYED empty; Janus's VDP headers on the PC, broken in the controls with --janus-vdp, #526)
              08-12-2026 (0.13.0: libmic3d's light and depth rules on the PC, broken in the controls with --mic3d,
              #580)
              08-12-2026 (0.14.0: slDispSpriteHV's corners are liblayer2d's sprite_turn_fine.c, built on the PC;
              its controls put back liblayer2d's default corners and take out its SGL exception, #577)
              08-12-2026 (0.15.0: libsgl's list is liblayer2d's draw_list_work: draw_list_work.c on the PC with
              sgl_list/draw_list_work_host.c as its bus, and the controls that broke list.c's list break it, with
              --layer2d, #579)
              08-12-2026 (0.16.0: math.c's sine and perspective.c's distance are gamemath's, built on the PC, and
              slPerspective's controls broken on its call and SGL's exceptions, #576)
              09-12-2026 (0.16.1: the tangent's 16 KB table of every 4th angle, fix16_tan_trunc_step4.c, on the PC
              and in the true-tangent control, #623)
              09-12-2026 (0.17.0: sprite.c's words, dots, scaled sizes and limits are liblayer2d's
              sprite_command.c, built on the PC; the controls on them break it, and two more take out slDispSpriteHV's
              new SGL exceptions at angle 0, #587; 0.18.0: polygon.c's models are libmic3d's model_draw:
              model_draw.c on the PC, and the controls that broke polygon.c's rules break them in libmic3d's
              model_draw.c and mic3d/model_draw.h, #586; 0.19.0: the controls in threads,
              --jobs, each a piece of pieces.py's, #612; the tree's Janus, #622)
              15-12-2026 (0.20.0: the records that draw each face as its own model, FACE_FILES: list_projection.txt
              and list_near_far.txt (#543), list_near_levels.txt (#545), list_light_start.txt (#546) and
              list_depth_tbl.txt with VDP1 VRAM's words (#544), through replay.c's replay_faces, the native's in discs
              of FACES_DISC faces; polygon.md's six quads of "Near and far are the key's" are list_near_far.txt's now,
              write_key_planes gone; list_near_state.txt (#818) and list_turned_limits.txt (#819) in NOT_REPLAYED;
              the controls on the near plane's whole part, UseNearClip's fraction and corners, the distance's
              fraction, slSetDepthTbl and slInitSystem's light)
              15-12-2026 (0.21.0: list_light_turned.txt (polygon.md 0.3.5, #820) replayed, at the end of FILES; the
              three runs of list_light_start.txt with slLight((0, 0, z)) that LIGHT_VECTORS left out replayed with
              their differing faces; the control with #386's light, which must miss polygon.md's 197 quads)
              15-12-2026 (0.22.0: list_turned_limits.txt (sprite.md 0.5.3, #539) replayed, its frames forward and
              reversed, every return and the commands' count; its lines' edges and fractions checked against sprite.md's
              corners; the controls on the turned corner's whole part and on each limit's end, #819)
              16-12-2026 (0.22.1: the control on the perspective's 16.16 cut divides only where view.z isn't 0: Apple
              clang's program took SIGFPE before its first DIFF, #509)
              16-12-2026 (0.22.2: frames counted from power on with the console drive's boot, #832),
              21-12-2026 (0.22.3: the controls on the sort and on SortListSize follow draw_list_work.c, #929)
              25-12-2026 (0.23.0: lit_texture.txt replayed, each face with its ATTR's atrb and gstb, and its five
              broken copies with the faces polygon.md says each misses, #508; depth_near.txt, #626;
              list_corners_far.txt and near_clip.txt, and the 36 lines and scenarios with a point far out, #386)
Author:       Sebastian Toyos

The calls, their arguments, the models, the texture table and the expected values are read from spec/ at run time and
written as C in a temporary folder, never copied into the repository (the clean room, docs/cleanroom.md). The C is
the same for the PC and the Saturn; sdk/tests/sgl_list/replay.c makes the comparison and prints, for each file of
records, how much of it was compared, which must be what this script counted when it wrote the cases.

    py sdk/tests/sgl_list.py --cc gcc [--keep FOLDER]                      on the PC
    py sdk/tests/sgl_list.py <reference> [--keep FOLDER] [emulator options]  on the native
    py sdk/tests/sgl_list.py --cc gcc --controls                            the controls, on the PC
    py sdk/tests/sgl_list.py --cc gcc --no-slave                            on the PC, every model drawn by slSynch
    py sdk/tests/sgl_list.py <reference> --wrong                            the native's control

Each file is one run from slInitSystem's window and near plane, SpriteBuf cleared and the file's own texture table,
its scenarios in their order. A scenario's calls are made in 4 frames (6 in the overflow runs), with two frames without
calls before the next one; a line of list_sprites.txt or list_corners.txt is one call in each of 4 frames, so a word a
command doesn't write is what the program's earlier commands left in its SpriteBuf entry (sprite.md, #386 item 12).
The records' "# program" lines say which program ran each line (#548): where a file's next program starts at its
scenario 0 the run starts one too, and where another file's scenarios ran in the middle it makes their calls. list_dirs.txt's lines are slDispSprite4P calls
with dir 0002, 0012, 0022 and 0032 and their CMDCTRL (#386 item 16, #549), 64 a frame. list_corners_out.txt's lines are 32 calls a frame, all
at the record's z, so their commands are in call order: the record compares CMDCTRL and the four corners.
list_corners_turned.txt's lines are slDispSpriteHV calls with an angle, 32 a frame the same way: the command's words
are computed here from sprite.md's sine and corners, in the order the line's CMDCTRL gives. list_corners_quads.txt's
lines are the corners the projection gave: each quad is its own model at z 160 with the unit matrix, where a unit is
a dot, so the command gets the line's corners (#526). list_turned_limits.txt's lines are slDispSpriteHV calls with an
angle whose outermost corner is on a limit plus a fraction, in the record's frames forward and then reversed, as its two
programs made them: what each call returned, and END after as many commands as returned 1 (#819). list_limits.txt's parts are programs with their work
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

list_far_calls.txt, list_least_z.txt, list_near_out.txt and list_near_key.txt draw each face as its own model (#1056): the
points far out with each function that projects and each state of slNearClipFlag, the least z at every level and both
distances, the corners past the VDP1's range with UseNearClip, and a point nearer than the least z in its face's key
and side (its own table and loop).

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
- the faces of depth_near.txt after which SGL's slSynch never returns (#626);
- one model for calls of several colors (L in list_frames.txt): which one a command gets goes by the slave's
  cache and by when it reads (sprite.md, "When SGL reads a model");
- the list of a frame whose quads pass MaxVertices (what the calls return is compared), a list that SGL leaves
  from an earlier frame after SortListSize, how many bytes SGL writes in SortList and SpriteBuf, and the
  scenarios that stop SGL's program;
- in a command, the words the records mark with "----"; table 0 and the other system tables' CMDCTRL and CMDLINK,
  which slInitSystem writes (sgl_system.py); and past END only CMDCTRL of an old END. Every other word is compared,
  the 16th (0, #386 item 14) and the ones a command doesn't write included (0.6.0).

On the native the run ends with late.c's disc (#510): a frame made late with SynchConst 2, judged by system.md's
"A slSynch that returns at once", and two controls that send the list where slSynch returns at once, which must fail.

--wrong turns one bit over in one expected value of each file: the run must report those and nothing else. --controls
runs this script on copies of the records and of libsgl with one thing wrong in each (a rule broken in the code, a
file, a line or a value in the records), and each one must fail for its own reason.
"""

import argparse
import hashlib
import importlib.util
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildtree
import host_gamemath
import pieces

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SPEC_ROOT = ROOT / "spec"
# spec/check.py's reading of the records' "# program" lines (#548), imported so the format is read in one way.
_check = importlib.util.spec_from_file_location("spec_check", SPEC_ROOT / "check.py")
spec_check = importlib.util.module_from_spec(_check)
_check.loader.exec_module(spec_check)
LIBSGL = ROOT / "sdk" / "janus" / "libsgl"
# Janus's VDP headers, which libsgl's list and sprite modules include (vdp1/corners.h, #484, #526).
JANUS_VDP = ROOT / "sdk" / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp"
# libmic3d's folder, whose mic3d/shade_rules.h polygon.c's light and depth levels call (#580).
MIC3D = ROOT / "sdk" / "janus" / "libmic3d"
# libsgl's list is liblayer2d's draw_list_work (#579): on the PC its source builds with sgl_list/draw_list_work_host.c
# as its bus, and list.c finds its header beside libsgl's folder (../liblayer2d), as in the tree.
LIBLAYER2D = ROOT / "sdk" / "janus" / "liblayer2d"
PROJECT = HERE / "sgl_list"
# math.c's stack, sine and matrices and perspective.c's distance are gamemath's (#569, #576, #585): on the PC, its own
# sources over sdk/host (host_gamemath.py, #960).
# sprite.c's turn is liblayer2d's sprite_turn_fine.c (#577), which includes <stdint.h> and vdp1/corners.h only, so
# it builds on the PC as it is. sprite.c includes "../liblayer2d/sprite_turn_fine.h": from a copy of libsgl (the
# controls') gcc finds it through this folder on the path.
SPRITE_TURN_SOURCE = str(LIBLAYER2D / "sprite_turn_fine.c")

# slInitSystem's screen distance with 320 dots across (system.md, MsScreenDist), in units.
SCREEN_DIST = 160

WORDS = 15
# The 16th word, which the records don't give: SGL doesn't write it, in any command or window table, and it keeps
# what VDP1 VRAM held there, 0 in the records (sprite.md, "Where a command is built" and slSetSprite, #505, #513;
# the 0000 #386 item 14 read was VRAM's). Compared as 0 in the records' cases, whose VRAM held 0 there, and as a
# mark in write_vram's. Not in tables 0 to 2, which keep what was there before slInitSystem (system.md, "Which of
# those words SGL writes").
WORD_LAST = 15
WORD_LAST_BIT = 1 << WORD_LAST
TYPE_MASK = 0xF
TABLE_FIRST = 3
FRAMES = 4
RETURNS_FRAME = 2

# The emulator's frames: the program starts near frame 855, and each program's cases take what they need.
SAFETY_FRAMES = 1680
SWEEP_FRAME = 500	# replay.c's

# The PC runs them all in one program, in this order: list_light_start comes before list_models, whose polygon.md
# quads call slLight, so that its faces with no slLight see slInitSystem's light (#546). list_models' quad "UseLight
# before any slLight" follows list_light_start's last slLight((0, 0, 10000H)) there, which polygon.md says gives the
# same commands; list_light_turned, which leaves its own light, comes last (#820). On the native every file is a disc
# of its own.
FILES = ("list_frames", "list_sort", "list_depth", "list_sprites", "list_corners", "list_light_start", "list_models",
	"list_limits", "list_z", "list_turns", "list_sines", "list_corners_out", "list_corners_turned", "list_corners_quads", "list_dirs",
	"list_projection", "list_near_far", "list_near_levels", "list_depth_tbl", "list_light_turned", "list_turned_limits",
	"lit_texture", "depth_near", "list_corners_far", "near_clip", "list_far_calls", "list_least_z", "list_near_out",
	"list_near_key")
# The records nothing replays yet, each with its reason: a list checked as LEFT_EXPECTED is, so a record that appears
# and isn't here fails the run (check_files), and so does one of these that is missing; --drop-not-replayed is the
# controls' way to take one out, which must fail too. Empty from #526 to round s08 (15-12-2026).
NOT_REPLAYED = {
	"list_limits_modes": "the sprites' limits and first corners in TV_320x240 to TV_704x480 (#849): its own issue",
	"list_near_state": "the program's time decides which faces nearer than the near plane an earlier frame changes,"
		" measured on the console: the same calls give different frames, so there is no list to replay (polygon.md,"
		" slNearClipFlag; records/near_state_console.txt; #818)",
}

# The calls whose value the records print.
RETURNING = r"(?:slSetSprite|slDispSpriteHV|slDispSprite4P|slPutPolygon|slPutPolygonS|slDispPolygon|S|H|D|P|L)"

TURNS_SHA = ("the SHA-256 of list_turns.txt's 65535 angles (millions of calls by halving: the PC run reads them all)")
ONE_MODEL = "scenarios where one model has several colors (which one a command gets goes by the slave's cache and time)"
VERTICES = "scenarios' lists where quads pass MaxVertices (no rule in spec/; the returns are compared)"
OLD_LIST = "frames' lists where SGL still shows an earlier frame's after SortListSize (not explained in spec/)"
STOPPED = "scenarios that stop SGL's program"
STOPPED_FACES = "faces whose slSynch never returns with SGL's (no level to compare)"
BYTES = "lines with how many bytes of SortList or SpriteBuf SGL wrote (libsgl's use of them is its own)"

# What each run must leave out, by file and reason (#18): counted from spec/'s records at 1129befd by this script's
# own rules, not by a run. A run that leaves out more or less fails, so a record that changes, or a rule that starts
# leaving out more, shows until this follows it. The native leaves out list_turns.txt's SHA-256 too (TURNS_SHA).
LEFT_EXPECTED = {
	("depth_near", STOPPED_FACES): 20,
	("list_frames", ONE_MODEL): 2,
	("list_limits", OLD_LIST): 2,
	("list_limits", BYTES): 21,
	("list_limits", STOPPED): 5,
	("list_limits", VERTICES): 6,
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
		self.starts = set()		# {(file, line)} where the run being written starts a program

	def skip(self, reason, count=1):
		if count == 0:
			return
		reasons = self.left.setdefault(self.file, {})
		reasons[reason] = reasons.get(reason, 0) + count

	def open_run(self, name):
		self.run = name
		self.counts[name] = Counts()
		self.wrong_done = not self.wrong
		table = texture_table(self.spec, name.split(":")[0])
		self.number += 1
		self.top += [f"static const TEXTURE textures{self.number}[] = {{ " +
			", ".join(f"{{ {w}, {h}, 0x{a:04X}, 0x{s:04X} }}" for w, h, a, s in table) + " };", ""]
		self.body.append(f'\treplay_file("{name}", textures{self.number}, {len(table)});')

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


# The files whose head gives no texture table, and the file whose table their program had (#386 item 13):
# list_z.txt says its other arguments are list_sort.txt's S, H and D; list_sines.txt was read as list_turns.txt
# was (texture 0, 16 dots across, checked against that table); list_corners_out.txt gives texno 0 and no table, and
# compares only CMDCTRL and the corners, which slDispSprite4P takes from the call (sprite.md), not from the table.
# list_corners_quads.txt draws no texture. list_corners_turned.txt's head gives its three textures in words of its own
# ("0 is 16 by 16 dots (CGadr 3550, HVsize 0210), ..."), read by TEXTURES_LISTED. FACE_FILES draw no texture: their
# programs' tables aren't given, list_sort.txt's stands for them.
TEXTURES_FROM = {"list_z": "list_sort", "list_sines": "list_turns", "list_corners_out": "list_sort", "list_dirs": "list_sort",
	"list_corners_quads": "list_sort", "list_projection": "list_sort", "list_near_far": "list_sort",
	"list_near_levels": "list_sort", "list_light_start": "list_sort", "list_depth_tbl": "list_sort",
	"list_light_turned": "list_sort", "lit_texture": "list_sort", "depth_near": "list_sort",
	"list_corners_far": "list_sort", "near_clip": "list_sort",
	"list_far_calls": "list_sort", "list_least_z": "list_sort", "list_near_out": "list_sort",
	"list_near_key": "list_sort"}
TEXTURES_LISTED = r"(\d+) is (\d+) by (\d+)(?: dots)? \((?:CGadr )?([0-9A-F]{4}), (?:HVsize )?([0-9A-F]{4})\)"
TEXTURES_MAX = 16	# replay_textures' entries: more than any record's table


def texture_table(spec, name):
	"""The texture table a file's program gave slInitSystem: [(width, height, CGadr, HV)], from its head."""
	source = TEXTURES_FROM.get(name, name)
	where = f"records/{source}.txt's head"
	head = " ".join(line[1:].strip() for line in read_lines(spec, source) if line.startswith("#"))
	listed = re.search(r"one of (\w+) textures: (.*?\))\.", head)
	if listed:
		found = re.findall(TEXTURES_LISTED, listed.group(2))
		if [int(f[0]) for f in found] != list(range(len(found))) or not found or len(found) > TEXTURES_MAX:
			raise SpecError(f"{where}: can't be read: {listed.group(2)[:100]}")
		return [(int(w), int(h), int(c, 16), int(s, 16)) for _n, w, h, c, s in found]
	m = re.search(r"The texture table given to slInitSystem: (\{.*?\})\.", head)
	if not m:
		# list_turns.txt: "as in list_sprites.txt, the same texture table ({ .. }, .. { .. })"
		m = need(re.search(r"the same texture table \((\{.*?\})\)", head), where, "the texture table")
	entries = re.findall(r"\{ ?(\d+), (\d+), (0x[0-9A-F]{4}), (0x[0-9A-F]{4}) ?\}", m.group(1))
	if not entries or len(entries) != m.group(1).count("{") or len(entries) > TEXTURES_MAX:
		raise SpecError(f"{where}: can't be read: {m.group(1)[:100]}")
	table = [tuple(int(v, 0) for v in e) for e in entries]
	if name == "list_sines":
		m = need(re.search(r"read with texture (\d+) \((\d+) dots across\)", " ".join(
			line[1:].strip() for line in read_lines(spec, name) if line.startswith("#"))), f"records/{name}.txt's head",
			"the texture it was read with")
		if table[int(m.group(1))][0] != int(m.group(2)):
			raise SpecError(f"records/{name}.txt's head: texture {m.group(1)} isn't {m.group(2)} dots across in {source}'s table")
	return table


def read_definitions(writer):
	"""S, H, D and P's definitions, from the head of list_sort.txt."""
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


def color_value(text, where):
	"""A color of S(c, z) and the others: hex with 0x, or decimal (#386 item 11 wrote the 0x list_frames.txt's hex
	ones lacked). A decimal one that starts with 0 could be either, so it can't be read."""
	m = need(re.fullmatch(r"0x([0-9A-F]{1,4})|([1-9]\d*|0)", text), where, f"the color {text}")
	return int(m.group(1), 16) if m.group(1) else int(m.group(2))


def call_code(text, where, models):
	"""One statement of a scenario's calls, as C."""
	m = re.fullmatch(r"([SHDPL])\((\w+), (0x[0-9A-F]{8})\)", text)
	if m:
		return f"replay_returned(CALL_{m.group(1)}(0x{color_value(m.group(2), where):X}, (FIXED){m.group(3)}));", m.group(1)
	m = need(re.fullmatch(r"(\w+)\((.*)\)", text), where, text)
	name, args = m.groups()
	args = fixed(args)
	if name == "slPutPolygonX":
		args = re.sub(r"&(m\d+)", lambda k: f"&{models[k.group(1)]}", args)
		args = re.sub(r"\blight\b", "replay_light", args)
	else:
		args = re.sub(r"&(m\d+)", lambda k: f"(PDATA *)&{models[k.group(1)]}", args)
	if name == "slDispPolygon" and not re.fullmatch(r"&m\d+, \d+", m.group(2)):
		# Its second argument, which #386 item 10 wrote in the records: a call without it can't be replayed.
		raise SpecError(f"{where}: can't be read: {text[:100]}")
	code = f"{name}({args});"
	if re.fullmatch(RETURNING, name):
		code = f"replay_returned({name}({args}));"
	elif name not in ("slPushMatrix", "slPopMatrix", "slTranslate", "slRotX", "slRotY", "slRotZ", "slScale", "slWindow",
			"slZdspLevel", "slPerspective", "slLight", "slSetDepthLimit", "slPutPolygonX"):
		raise SpecError(f"{where}: can't be read: the call {name}")
	return code, name


def command_words(text, where):
	"""(mask, words) of a command's 15 words and its 16th, 0 as the records' VRAM held it (WORD_LAST). Every word the record gives is compared,
	the ones the command's type doesn't read too: they are what the command's SpriteBuf entry held (sprite.md, "Where
	a command is built", #386 item 12), which libsgl keeps as SGL does."""
	words = text.split()
	if len(words) != WORDS or not all(re.fullmatch(r"[0-9A-F]{4}|----", w) for w in words):
		raise SpecError(f"{where}: can't be read: {text[:100]}")
	mask, values = WORD_LAST_BIT, []
	for k, word in enumerate(words):
		if word != "----":
			mask |= 1 << k
		values.append(0 if word == "----" else int(word, 16))
	return mask, values + [0]


def write_command(writer, table, mask, values, case):
	values = list(values)
	first = next(k for k in range(WORDS + 1) if mask >> k & 1)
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


def program_parts(spec, name):
	"""The "# program" lines of records/name.txt (#548, README.md "Which program ran a line"): for each, its program,
	its first and last scenario here, [(first, last, file)] of the ones it says are elsewhere, and the line of its first
	scenario."""
	parts = []
	for number, line in enumerate(read_lines(spec, name), 1):
		if line.startswith("# program "):
			m = need(spec_check.PROGRAM.match(line), f"records/{name}.txt:{number}", line)
			elsewhere = [(int(a), int(b), other.removesuffix(".txt")) for a, b, other in spec_check.ELSEWHERE.findall(m[5] or "")]
			parts.append([m[1], int(m[2]), int(m[3]), elsewhere, None])
		elif parts and parts[-1][4] is None and line and not line.startswith("#"):
			parts[-1][4] = number
	return parts


def program_starts(parts):
	"""The lines where a file's run starts another program: each part's that begins at its scenario 0, but the file's
	first, which the run starts by itself. A program starts with the work area cleared and slInitSystem's list, and
	what one leaves in SpriteBuf's words the commands don't write is what the next scenarios keep (#386 item 12)."""
	return {line for _program, first, _last, _elsewhere, line in parts[1:] if first == 0}


def program_history(spec, name, parts):
	"""{line: [(file, number, lines)]}: the scenarios of another file that ran before the one at that line, where a
	program's run in this file goes on after a gap (list_models' poly from 75 to 94). Their calls are made again for
	what they leave; their lists are compared in their own file's run. A program that only goes on here from another
	file (list_depth's) starts without them, and its lines compare so."""
	history, ran = {}, {}
	for program, first, last, elsewhere, line in parts:
		if program in ran:
			at, said = ran[program]
			for k_first, k_last, other in said:
				if not at < k_first <= k_last < first:
					continue
				found = {}
				for number, scenario in scenarios(read_lines(spec, other), other):
					m = scenario and re.match(rf"\[{program} (\d+)\]", scenario[0])
					if m:
						found[int(m.group(1))] = (other, number, scenario)
				for k in range(k_first, k_last + 1):
					if k not in found:
						raise SpecError(f"records/{other}.txt: no [{program} {k}], which records/{name}.txt needs")
					history.setdefault(line, []).append(found[k])
				at = k_last
			if at + 1 != first:
				raise SpecError(f"records/{name}.txt:{line}: [{program} {at + 1}] is said to be in no file")
		ran[program] = (last, elsewhere)
	return history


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


def write_scenario(writer, name, number, lines, state, history=False):
	"""One scenario of the [..] kind: its calls in each frame, what they return and the lists. With history, only its
	calls (program_history): nothing compared, nothing left out."""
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
			if history:
				raise SpecError(f"{at}: a scenario that stopped can't be another file's history")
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
	if history and any(c.startswith(("slPerspective", "slZdspLevel", "slWindow", "L(")) for c in flat):
		# slPerspective, slZdspLevel and slWindow hold into the scenarios after them: another file's history with
		# them would change the run's own state.
		raise SpecError(f"{where}: a scenario this script doesn't replay whole can't be another file's history")
	if any(c.startswith("L(") for c in flat):
		writer.skip(ONE_MODEL)
		return
	for call in flat:
		for model in re.findall(r"&(m\d+)\b", call):
			if model not in models:
				raise SpecError(f"{where}: {call[:60]} uses {model}, which isn't given")

	writer.number += 1
	names = {}
	for model, (points, faces, attributes) in models.items():
		names[model] = f"{model}_{writer.number}"
		write_model(writer, names[model], points, faces, [attribute(*a) for a in attributes])

	quads_past = state.get("vertices") and returns and "0" in returns and any(c.startswith("P(") for c in flat)
	if quads_past:
		writer.skip(VERTICES)
	label = f"[{case}]" + (f" (records/{name}.txt's, run before the next)" if history else "")
	code = [f"static void case{writer.number}(void)", "{", f'\treplay_case("{label}");']
	writer.count.cases += 1
	if (name, number) in writer.starts:
		code.append("\treplay_program_start();")
	for frame in range(frames):
		made = [call_code(c, where, names)[0] for c in calls[frame]]
		code += [f"\t/* frame {frame} */"] + [f"\t{c}" for c in made]
		code.append("\treplay_frame();")
		if history:
			code.append('\treplay_returns("", false);')
			continue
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
		own = {color_value(m, at) for c in calls for m in re.findall(r"^[SHDPL]\((\w+),", c)}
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
				mask, words = command_words(m.group(2), where)
				out.append("\t" + write_command(writer, int(m.group(1)), mask, words, case))
			continue
		m = re.fullmatch(r"table (\d+): (.*)", line)
		if bool(m) != system:
			raise SpecError(f"{where}: can't be read: {line[:100]}")
		table = int(m.group(1)) if m else TABLE_FIRST + given
		if table != given + (0 if system else TABLE_FIRST):
			raise SpecError(f"{where}: the tables aren't in order")
		mask, words = command_words(m.group(2) if m else line, where)
		if table < TABLE_FIRST:
			# slInitSystem writes table 0, and CMDCTRL and CMDLINK of the other two (sgl_system.py checks them):
			# it doesn't run on the PC, so only the words the list writes are compared, the window's; their 16th
			# word is what was there before slInitSystem.
			mask = mask & ~0b11 & ~WORD_LAST_BIT if table else 0
		given += 1
		if mask:
			out.append("\t" + write_command(writer, table, mask, words, case))
	if given != count or end != count + (0 if system else TABLE_FIRST):
		raise SpecError(f"{at}: {given} tables, where it says {text}")
	out.append(f"\treplay_end({end});")
	writer.count.ends += 1
	return out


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
	# The texture table is the one this run gave slInitSystem (its file's, #511): polygon.md's rule is the entry's words.
	textures = texture_table(writer.spec, name)
	if len(textures) < 2:
		raise SpecError(f"records/{TEXTURES_FROM.get(name, name)}.txt's head: the texture table has fewer than 2 entries")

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
	# After the records' lines, whose history the pattern would change.
	if name == "list_sprites":
		write_halves(writer)
		write_vram(writer)


# sprite.md's SpriteBuf (#386 item 12, #509): its probe filled SpriteBuf with a pattern that names each word right
# after the slSynch before the frame, and every word a command doesn't write came from the entry and half its rule
# gives. No record has those frames (the records' words a command doesn't write are the same in both halves), so
# list_sprites' run makes them from the rule, which must be in sprite.md as these sentences say it.
HALVES_RULE = (
	"each slSynch moves to the other half: the frame after the n-th slSynch since slInitSystem builds in half n mod 2"
	" (half 0 at the start)",
	"the faces of slPutPolygon take the entries from the first one on, one each in the order they are drawn, and the"
	" sprites (slSetSprite, slDispSpriteHV and slDispSprite4P) and slDispPolygon's faces take them from the last one down",
	"CMDLINK in every command but slSetSprite's, CMDSRCA and CMDSIZE in the polygons, and XC, YC, XD and YD in the"
	" scaled sprites",
)
ENTRY_BYTES = 36
WORD_BYTES = 2
# The words each kind keeps from its entry (HALVES_RULE's third sentence): CMDLINK, and XC to YD or SRCA and SIZE.
KEPT_SCALED = (1, 10, 11, 12, 13)
KEPT_POLYGON = (1, 4, 5)
# The frames' calls: a scaled sprite (H, from the last entry), with slDispPolygon's face (the entry above it) or
# slPutPolygon's (the first entry); the polygon at z 1000 goes first in the list, the sprite at 100 after it.
HALVES_CASES = ((), ("slDispPolygon",), ("slPutPolygon",))


def write_halves(writer):
	"""Frames of list_sprites' run where SpriteBuf holds replay_work_pattern's pattern (each word its number from
	SpriteBuf's start), so the words a command keeps say which entry of which half it was built in."""
	text = (Path(writer.spec) / "sgl" / "sprite.md").read_text(encoding="utf-8")
	for sentence in HALVES_RULE:
		if " ".join(sentence.split()) not in " ".join(text.split()):
			raise SpecError(f"sprite.md: can't be read: the sentence \"{sentence[:60]}...\"")
	half_bytes = USUAL["sprite"] // 2
	last = half_bytes // ENTRY_BYTES - 1
	quad = writer.definitions["quad"]
	writer.number += 1
	model = f"halves_{writer.number}"
	write_model(writer, model, quad["points"], [(quad["normal"], quad["vertices"])],
		[attribute("Dual_Plane", "SORT_CEN", "0002")])
	for k, kinds in enumerate(HALVES_CASES):
		writer.number += 1
		case = f"[halves {k}] (sprite.md's rule)"
		code = [f"static void case{writer.number}(void)", "{", f'\treplay_case("{case}");']
		writer.count.cases += 1
		if k == 0:
			code.append("\treplay_program_start();")
		# Each case is FRAMES frames and two quiet ones, an even number: its frame f builds in half f mod 2.
		for frame in range(FRAMES):
			half = frame % 2
			code += [f"\t/* frame {frame}, half {half} */", "\treplay_work_pattern();", "\tCALL_H(1, toFIXED(100.0));"]
			listed = []		# (entry, kept words) in the list's order
			if "slDispPolygon" in kinds:
				code += ["\tslPushMatrix();", "\tslTranslate(0, 0, toFIXED(1000.0));",
					f"\tslDispPolygon((PDATA *)&{model}, 0);", "\tslPopMatrix();"]
				listed.append((last - 1, KEPT_POLYGON))
			if "slPutPolygon" in kinds:
				code.append("\tCALL_P(2, toFIXED(1000.0));")
				listed.append((0, KEPT_POLYGON))
			listed.append((last, KEPT_SCALED))
			code += ["\treplay_frame();", '\treplay_returns("", false);']
			for table, (entry, kept) in enumerate(listed):
				start = (half * half_bytes + entry * ENTRY_BYTES) // WORD_BYTES
				words = [(start + w) & 0xFFFF if w in kept else 0 for w in range(WORDS + 1)]
				mask = sum(1 << w for w in kept) | WORD_LAST_BIT
				code.append("\t" + write_command(writer, TABLE_FIRST + table, mask, words, case))
			code.append(f"\treplay_end({TABLE_FIRST + len(listed)});")
			writer.count.ends += 1
		writer.top += code + ["\treplay_quiet();", "}", ""]
		writer.body.append(f"\tcase{writer.number}();")


# sprite.md's 16th word (#505, #513): SGL doesn't write it, so a table's 16th is what VDP1 VRAM held there. The records'
# VRAM held 0 there, so no record can tell a 0 written from one kept: this case puts a mark in VRAM's 16th words
# before its frames, which every command, window table and END must keep, and VRAM's 0 back after them.
LAST_WORD_RULE = (
	"The 16th word isn't written, in any command or window table: it keeps what VDP1 VRAM held there",
	"isn't written: it keeps what VDP1 VRAM held there, 0 in these records",
)
LAST_WORD_MARK = 0xA500		# with the table's number in the low byte (replay_vram_last)
LAST_WORD_TABLES = 8		# tables 3 to 10, more than a frame here reaches
# Each frame's calls: scaled sprites, and in the third a second window between two, its two tables in the list.
LAST_WORD_FRAMES = (("H",), ("H", "H"), ("H", "slWindow", "H"), ("H", "H", "H"))
LAST_WORD_WINDOW = "slWindow(0, 0, 319, 223, 0x7FFF, 160, 112)"


def write_vram(writer):
	"""A case of list_sprites' run where VDP1 VRAM's 16th words hold a mark before the frames (LAST_WORD_RULE)."""
	text = " ".join((Path(writer.spec) / "sgl" / "sprite.md").read_text(encoding="utf-8").split())
	for sentence in LAST_WORD_RULE:
		if sentence not in text:
			raise SpecError(f"sprite.md: can't be read: the sentence \"{sentence[:60]}...\"")
	if len(LAST_WORD_FRAMES) != FRAMES:
		raise SpecError("write_vram: a case is FRAMES frames")
	writer.number += 1
	case = "[the 16th word] (sprite.md's rule)"
	code = [f"static void case{writer.number}(void)", "{", f'\treplay_case("{case}");',
		f"\treplay_vram_last({TABLE_FIRST}, {LAST_WORD_TABLES}, 0x{LAST_WORD_MARK:04X});"]
	writer.count.cases += 1
	for frame, calls in enumerate(LAST_WORD_FRAMES):
		code.append(f"\t/* frame {frame} */")
		tables = 0
		for call in calls:
			if call == "slWindow":
				code.append(f"\t{LAST_WORD_WINDOW};")
				tables += 2
			else:
				code.append("\tCALL_H(1, toFIXED(100.0));")
				tables += 1
		code += ["\treplay_frame();", '\treplay_returns("", false);']
		# The commands, the second window's tables and END.
		for table in range(TABLE_FIRST, TABLE_FIRST + tables + 1):
			words = [0] * WORD_LAST + [LAST_WORD_MARK | table]
			code.append("\t" + write_command(writer, table, WORD_LAST_BIT, words, case))
		code.append(f"\treplay_end({TABLE_FIRST + tables});")
		writer.count.ends += 1
	code += [f"\treplay_vram_last({TABLE_FIRST}, {LAST_WORD_TABLES}, 0);", "\treplay_quiet();", "}", ""]
	writer.top += code
	writer.body.append(f"\tcase{writer.number}();")


# list_corners_out.txt's calls in each frame: the record had 512 or 256, all at one z, so their commands are in call
# order (sprite.md); fewer here keep each frame's DIFF lines short. A frame never mixes the two windows.
CORNERS_OUT_GROUP = 32
# The words the record gives of each command: CMDCTRL and the four corners (bits 0 and 6 to 13), and the 16th.
CORNERS_OUT_MASK = 0x3FC1 | WORD_LAST_BIT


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


def write_dirs(writer, name):
	"""list_dirs.txt (#386 item 16, #549): slDispSprite4P with dir 0002, 0012, 0022 and 0032 and each corner inside the
	window or outside it -> each command's CMDCTRL and corners, with the CMDPMOD, CMDCOLR, CMDLINK and CMDGRDA its head
	gives. The commands are in call order, a frame for each place the corners go out."""
	lines = read_lines(writer.spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	per_frame = int(need(re.search(r"(\d+) calls a frame, in the order of the lines", head), where, "the frames").group(1))
	z, atrb, gstb = need(re.search(r"slDispSprite4P\(\(FIXED\[8\]\)\{ A, B, C, D \}, (\d+\.\d+), &\(SPR_ATTR\)\{ 0,"
		r" 0x([0-9A-F]{4}), color, (\d+), dir \}\)", head), where, "the call").groups()
	# CMDLINK and CMDGRDA are one value in the head.
	pmod, zeros = need(re.search(r"CMDPMOD is ([0-9A-F]{4}), CMDCOLR the color, CMDLINK and CMDGRDA ([0-9A-F]{4})", head),
		where, "the command's other words").groups()
	out_at = need(re.search(r"when it is out \((-?\d+), (-?\d+)\) in the lines \"(\w+)\" and \((-?\d+), (-?\d+)\)"
		r" in the lines \"(\w+)\"", head), where, "where a corner goes out").groups()
	places = {out_at[k + 2]: (int(out_at[k]), int(out_at[k + 1])) for k in (0, 3)}
	inside = tuple(int(v) for v in need(re.search(r"A corner is \((-?\d+), (-?\d+)\) when it is in", head), where,
		"where a corner stays in").groups())
	frames = []		# [(place, its first line, [(corners, color, dir, CMDCTRL, XA to YD)])]
	for number, line in enumerate(lines, 1):
		if not line or line.startswith("#"):
			continue
		at = f"records/{name}.txt:{number}"
		m = need(re.fullmatch(r"(\w+) ([0-9A-F]{4}) ([0-9A-F]{4}) (-|A?B?C?D?) -> ([0-9A-F]{4})((?: -?\d+){8})", line), at, line)
		place, dir_, color, gone, ctrl, corners = m.groups()
		if place not in places:
			raise SpecError(f"{at}: the head doesn't say where {place} goes")
		points = [places[place] if c in gone else inside for c in "ABCD"]
		if not frames or frames[-1][0] != place:
			frames.append((place, number, []))
		frames[-1][2].append((points, int(color, 16), int(dir_, 16), int(ctrl, 16), [int(v) for v in corners.split()]))
	if not frames or any(len(calls) != per_frame for _place, _first, calls in frames):
		raise SpecError(f"records/{name}.txt: its frames aren't of {per_frame} calls")
	mask = sum(1 << k for k in (0, 1, 2, 3, *range(6, 15), WORD_LAST))
	for _place, first, calls in frames:
		case = f"line {first}"		# a name the --wrong check knows
		writer.number += 1
		code = [f"static void case{writer.number}(void)", "{", f'\treplay_case("{case}");']
		writer.count.cases += 1
		for points, color, dir_, _ctrl, _corners in calls:
			code.append("\treplay_returned(slDispSprite4P((FIXED[8]){ " + ", ".join(f"{v * 65536}" for p in points for v in p)
				+ f" }}, toFIXED({z}), &(SPR_ATTR){{ 0, 0x{atrb}, 0x{color:04X}, {gstb}, 0x{dir_:04X} }}));")
		code += ["\treplay_frame();", '\treplay_returns("' + " ".join("1" for _c in calls) + '", true);']
		writer.count.values += len(calls)
		for k, (_points, color, _dir, ctrl, corners) in enumerate(calls):
			words = [ctrl, int(zeros, 16), int(pmod, 16), color, 0, 0, *(v & 0xFFFF for v in corners), int(zeros, 16), 0]
			code.append("\t" + write_command(writer, TABLE_FIRST + k, mask, words, case))
		code += [f"\treplay_end({TABLE_FIRST + len(calls)});", "\treplay_quiet();", "}", ""]
		writer.count.ends += 1
		writer.top += code
		writer.body.append(f"\tcase{writer.number}();")


# #513's two records (#526): the corner put first with all four outside, for slDispSpriteHV with an angle and for
# slPutPolygon. Both are frames of calls at one z, so their commands are in call order, CORNERS_OUT_GROUP a frame;
# "# part N" goes back to slInitSystem's window, "# from here: slWindow(...)" sets one at the head of each frame.
# The words compared: CMDCTRL, the four corners and the 16th; for the sprites also CMDPMOD, CMDCOLR, CMDSRCA,
# CMDSIZE and CMDGRDA, which the head gives (the call's atrb, its number, the texture's, gstb).
TURNED_MASK = 0x7FFD | WORD_LAST_BIT
QUADS_Z = 160		# where a unit is a dot: the screen's distance after slInitSystem (polygon.md, "The projection")
QUADS_PER_FRAME = CORNERS_OUT_GROUP

# sprite.md's sine (#361), as its section states it: the step i = angle >> 1, its quarter i >> 13 and k = i & 8191;
# v(k) the true sine 65536 sin(2 pi k / 32768) rounded down, plus 2 below 4096 and 1 from it; the second and fourth
# quarters go down from 8191 - k, the third and fourth are the NOT of the first two's. The cosine is the sine of the
# angle plus 4000H.
HV_QUARTER_STEPS = 8192
HV_HALF_QUARTER = 4096
HV_STEPS = 32768
HV_LOW_ADD = 2
HV_HIGH_ADD = 1
HV_QUARTER_TURN = 0x4000
# dir's bits 11 to 8, the zoom point: its column (left, middle, right: 1 to 3) in the low two bits, its row (top,
# middle, bottom) in the high two; a code with either 0 is invalid and takes A, the center (sprite.md).
HV_ZOOM_CENTER = 0xA
CTRL_TURNS = 0x0030	# CMDCTRL's bits 4 (across) and 5 (down)


def hv_sine(angle):
	i = (angle & 0xFFFF) >> 1
	quarter, k = i >> 13, i & (HV_QUARTER_STEPS - 1)
	step = (HV_QUARTER_STEPS - 1 - k) if quarter & 1 else k
	v = math.floor(65536 * math.sin(2 * math.pi * step / HV_STEPS)) + (HV_LOW_ADD if step < HV_HALF_QUARTER else HV_HIGH_ADD)
	return v if quarter < 2 else ~v


def hv_corners(x, y, sx, sy, angle, code, width, height):
	"""sprite.md's four corners of slDispSpriteHV with an angle, A to D before the zoom point's turn, in FIXED."""
	s, c = hv_sine(angle), hv_sine(angle + HV_QUARTER_TURN)
	w, h = width * sx, height * sy
	half = lambda v: -(-v // 2) if v < 0 else v // 2  # noqa: E731	C's division by 2, as sprite.c's (exact: sides of 8)
	px, py = half(w * ((code & 3) - 1)), half(h * ((code >> 2) - 1))
	p = lambda a, b: (a * b) >> 16  # noqa: E731	[a b]: divided by 65536 and rounded down
	a = (x + p(py, s) - p(px, c), y - p(px, s) - p(py, c))
	b = (a[0] + p(w, c), a[1] + p(w, s))
	d = (a[0] - p(h, s), a[1] + p(h, c))
	cc = (b[0] - p(h, s), b[1] + p(h, c))
	return [a, b, cc, d]


def corner_order(turns):
	"""The call's corner each of the command's A to D is, after the turns CMDCTRL shows (sprite.md)."""
	order = [0, 1, 2, 3]
	if turns & 0x10:
		order = [order[1], order[0], order[3], order[2]]
	if turns & 0x20:
		order = [order[3], order[2], order[1], order[0]]
	return order


def corners_parts(lines, name):
	"""[(line number, window or None, text)] of a #513 record, its "# part" and "# from here" marks followed."""
	out, window, marks = [], None, 0
	for number, line in enumerate(lines, 1):
		m = re.fullmatch(r"# from here: (slWindow\([-\d, x0-9A-F]*\))", line)
		if m:
			window, marks = m.group(1), marks + 1
			continue
		if re.fullmatch(r"# part \d+", line):
			window = None
			continue
		if line and not line.startswith("#"):
			out.append((number, window, line))
	if not marks:
		raise SpecError(f"records/{name}.txt: the part in another window isn't marked")
	return out


def corners_groups(parts):
	"""The lines in frames of CORNERS_OUT_GROUP, a frame never across a window's change."""
	groups = []
	for number, window, line in parts:
		if not groups or len(groups[-1]["lines"]) == CORNERS_OUT_GROUP or groups[-1]["window"] != window:
			groups.append({"name": f"line {number}", "window": window, "lines": []})
		groups[-1]["lines"].append((number, line))
	return groups


def corners_window_code(prefix, groups):
	"""The C that sets a frame's window: slInitSystem's back (replay_reset) or the record's slWindow."""
	windows = sorted({g["window"] for g in groups if g["window"]})
	out = ["static void", f"{prefix}_window(uint32_t window)", "{", "\tswitch (window) {", "\tcase 0:",
		"\t\treplay_reset();\t/* slInitSystem's window */", "\t\tbreak;"]
	for k, w in enumerate(windows, 1):
		out += [f"\tcase {k}:", f"\t\t{w};", "\t\tbreak;"]
	return out + ["\tdefault:", "\t\tbreak;", "\t}", "}", ""], windows


def write_corners_turned(writer, name):
	"""list_corners_turned.txt (#513): slDispSpriteHV with an angle and all four corners outside -> its CMDCTRL, or
	"returned 0". The command's corners are sprite.md's, in the order CMDCTRL's turns say."""
	lines = read_lines(writer.spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#") and not line.startswith("# from here"))
	where = f"records/{name}.txt's head"
	z, atrb, gstb = need(re.search(r"Every call: z (\d+\.\d+), atrb ([0-9A-F]{4}), gstb (\d+),", head), where,
		"the call").groups()
	table = texture_table(writer.spec, name)
	groups = corners_groups(corners_parts(lines, name))
	entries = []
	for g in groups:
		g["first"], g["returns"] = len(entries), []
		for number, line in g["lines"]:
			at = f"records/{name}.txt:{number}"
			m = need(re.fullmatch(r"([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{4}) ([0-9A-F]{4})"
				r" (\d+) -> (?:([0-9A-F]{4})|returned 0)", line), at, line)
			x, y, sx, sy = (int(v, 16) - (1 << 32) * (int(v, 16) >> 31) for v in m.groups()[:4])
			angle, dir_, texno = int(m.group(5), 16), int(m.group(6), 16), int(m.group(7))
			if texno >= len(table) or angle == 0:
				raise SpecError(f"{at}: texture {texno} isn't in the head's table, or the angle is 0")
			code = (dir_ >> 8) & 0xF
			code = code if (code & 3) and (code >> 2) else HV_ZOOM_CENTER
			drawn = m.group(8) is not None
			ctrl, words = 0, [0] * 8
			if drawn:
				ctrl = int(m.group(8), 16)
				base = (dir_ & 0xFF) | (code << 8)
				if (ctrl ^ base) & ~CTRL_TURNS:
					raise SpecError(f"{at}: CMDCTRL {ctrl:04X} isn't dir's low byte and zoom point with its turns")
				corners = hv_corners(x, y, sx, sy, angle, code, table[texno][0], table[texno][1])
				order = corner_order(ctrl ^ base)
				words = [(corners[order[j]][i] >> 16) & 0xFFFF for j in range(4) for i in range(2)]
				ctrl = writer.maybe_wrong(ctrl, g["name"])
			g["returns"].append("1" if drawn else "0")
			entries.append((x, y, sx, sy, angle, dir_, texno, ctrl, words, drawn))
	window_code, windows = corners_window_code("corners_turned", groups)
	out = ["typedef struct {", "\tFIXED x, y, sx, sy;", "\tuint16_t angle, dir;", "\tuint8_t texno, drawn;",
		"\tuint16_t ctrl;\t\t/* the command's CMDCTRL, as the record has it */",
		"\tuint16_t corners[8];\t/* its corners, A to D, x and y: sprite.md's in CMDCTRL's order */",
		"} corners_turned_t;", "", "static const corners_turned_t corners_turned[] = {"]
	for x, y, sx, sy, angle, dir_, texno, ctrl, words, drawn in entries:
		out.append(f"\t{{ {x}, {y}, {sx}, {sy}, 0x{angle:04X}, 0x{dir_:04X}, {texno}, {int(drawn)}, 0x{ctrl:04X},"
			" { " + ", ".join(f"0x{v:04X}" for v in words) + " } },")
	out += ["};", "", "typedef struct {", "\tconst char *name;", "\tconst char *returns;", "\tuint16_t first;",
		"\tuint16_t count;", "\tuint8_t window;", "} corners_turned_group_t;", "",
		"static const corners_turned_group_t corners_turned_groups[] = {"]
	for g in groups:
		out.append(f'\t{{ "{g["name"]}", "{" ".join(g["returns"])}", {g["first"]}, {len(g["lines"])}, '
			f'{windows.index(g["window"]) + 1 if g["window"] else 0} }},')
	out += ["};", ""] + window_code + [
		"static void", "corners_turned_run(void)", "{",
		"\tfor (uint32_t g = 0; g < sizeof(corners_turned_groups) / sizeof(corners_turned_groups[0]); g++) {",
		"\t\tconst corners_turned_group_t * const group = &corners_turned_groups[g];",
		"\t\tuint32_t table = 0;", "",
		"\t\treplay_case(group->name);", "\t\tcorners_turned_window(group->window);",
		"\t\tfor (uint32_t k = 0; k < group->count; k++) {",
		"\t\t\tconst corners_turned_t * const call = &corners_turned[group->first + k];",
		f"\t\t\tFIXED pos[5] = {{ call->x, call->y, toFIXED({z}), call->sx, call->sy }};", "",
		f"\t\t\treplay_returned(slDispSpriteHV(pos, &(SPR_ATTR){{ call->texno, 0x{atrb}, (uint16_t)(group->first + k),"
		f" {gstb}, call->dir }}, (ANGLE)call->angle));",
		"\t\t}", "\t\treplay_frame();", "\t\treplay_returns(group->returns, true);",
		"\t\tfor (uint32_t k = 0; k < group->count; k++) {",
		"\t\t\tconst corners_turned_t * const call = &corners_turned[group->first + k];",
		f"\t\t\treplay_command_t expected = {{ 0x{TURNED_MASK:04X}, {{ 0 }} }};", "",
		"\t\t\tif (!call->drawn) {", "\t\t\t\tcontinue;", "\t\t\t}",
		"\t\t\texpected.words[0] = call->ctrl;",
		f"\t\t\texpected.words[2] = 0x{atrb};",
		"\t\t\texpected.words[3] = (uint16_t)(group->first + k);",
		"\t\t\texpected.words[4] = replay_textures[call->texno].CGadr;",
		"\t\t\texpected.words[5] = replay_textures[call->texno].HVsize;",
		"\t\t\tfor (uint32_t j = 0; j < 8; j++) {", "\t\t\t\texpected.words[6 + j] = call->corners[j];", "\t\t\t}",
		f"\t\t\texpected.words[14] = {gstb};",
		f"\t\t\treplay_command({TABLE_FIRST} + table++, &expected);", "\t\t}",
		f"\t\treplay_end({TABLE_FIRST} + table);", "\t}", "}", ""]
	drawn = sum(e[9] for e in entries)
	writer.top += out
	writer.body.append("\tcorners_turned_run();")
	writer.count.cases += len(groups)
	writer.count.ends += len(groups)
	writer.count.values += len(entries)
	writer.count.commands += drawn
	writer.count.words += drawn * bin(TURNED_MASK).count("1")


# list_turned_limits.txt (#819): its lines' edges, and the window slInitSystem's is when a frame sets none.
TURNED_LIMITS_EDGES = ("left", "right", "top", "bottom")
SGL_WINDOW = (0, 0, 319, 223, 160, 112)	# slInitSystem's: left, top, right, bottom and the center (sprite.md)
SGL_LIMIT_X = 320	# past the window's edges across and down (sprite.md, "The sprite functions also return 0")
SGL_LIMIT_Y = 512


def turned_limits(window):
	"""(first x, last x, first y, last y) in dots, both ends in, of a window (left, top, right, bottom, cx, cy)."""
	left, top, right, bottom, cx, cy = window
	return (left - cx - SGL_LIMIT_X, right + 1 - cx + SGL_LIMIT_X, top - cy - SGL_LIMIT_Y, bottom + 1 - cy + SGL_LIMIT_Y)


def write_turned_limits(writer, name):
	"""list_turned_limits.txt (#539, #819): slDispSpriteHV with an angle, its outermost turned corner on a limit plus a
	fraction -> what it returned; the frames forward, then reversed with slInitSystem's window set again at the head of
	window 0's, as the record's two programs; END after the commands of the calls that returned 1. Each line's edge and
	fraction are checked against sprite.md's corners, so the record is read as it was written."""
	lines = read_lines(writer.spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	per_frame = int(need(re.search(r"\b(\d+) calls a frame", head), where, "the calls a frame").group(1))
	z, atrb = need(re.search(r"z (\d+\.\d+), atrb ([0-9A-F]{4}), gstb 0,", head), where, "the call").groups()
	slwindow = need(re.search(r"window 1 is (slWindow\((\d+), (\d+), (\d+), (\d+), 0x7FFF, (\d+), (\d+)\))", head), where,
		"window 1")
	windows = {0: SGL_WINDOW, 1: tuple(int(slwindow.group(k)) for k in range(2, 8))}
	table = texture_table(writer.spec, name)
	entries, groups = [], []
	for number, line in enumerate(lines, 1):
		if not line or line.startswith("#"):
			continue
		at = f"records/{name}.txt:{number}"
		m = need(re.fullmatch(r"window ([01]) (left|right|top|bottom) (-?\d+): ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8})"
			r" ([0-9A-F]{8}) ([0-9A-F]{4}) ([0-9A-F]{4}) (\d+) -> returned ([01])", line), at, line)
		window, edge, fraction = int(m.group(1)), m.group(2), int(m.group(3))
		x, y, sx, sy = (int(v, 16) - (1 << 32) * (int(v, 16) >> 31) for v in m.groups()[3:7])
		angle, dir_, texno, returned = int(m.group(8), 16), int(m.group(9), 16), int(m.group(10)), int(m.group(11))
		if texno >= len(table) or angle == 0:
			raise SpecError(f"{at}: texture {texno} isn't in the head's table, or the angle is 0")
		code = (dir_ >> 8) & 0xF
		code = code if (code & 3) and (code >> 2) else HV_ZOOM_CENTER
		# The outermost corner on the line's edge: sprite.md's corners in 16.16, before they are rounded down to dots.
		corners = hv_corners(x, y, sx, sy, angle, code, table[texno][0], table[texno][1])
		limits = turned_limits(windows[window])
		k = TURNED_LIMITS_EDGES.index(edge)
		values = [c[k >> 1] for c in corners]
		outermost = min(values) if k % 2 == 0 else max(values)
		if outermost != (limits[k] << 16) + fraction:
			raise SpecError(f"{at}: the outermost corner is {outermost / 65536:.5f}, not the {edge} limit {limits[k]}"
				f" plus {fraction}/65536")
		if not groups or len(groups[-1]["calls"]) == per_frame or groups[-1]["window"] != window:
			groups.append({"name": f"line {number}", "window": window, "calls": []})
		groups[-1]["calls"].append(len(entries))
		entries.append((x, y, sx, sy, angle, dir_, texno, returned))
	if {g["window"] for g in groups} != {0, 1}:
		raise SpecError(f"records/{name}.txt: not both windows")
	frames = [(g, "forward") for g in groups] + [(g, "reversed") for g in reversed(groups)]
	out = ["typedef struct {", "\tFIXED x, y, sx, sy;", "\tuint16_t angle, dir;", "\tuint8_t texno;",
		"} turned_limits_t;", "", "static const turned_limits_t turned_limits[] = {"]
	for x, y, sx, sy, angle, dir_, texno, _returned in entries:
		out.append(f"\t{{ {x}, {y}, {sx}, {sy}, 0x{angle:04X}, 0x{dir_:04X}, {texno} }},")
	out += ["};", "", "typedef struct {", "\tconst char *name;", "\tconst char *returns;", "\tuint16_t first;",
		"\tuint16_t count;", "\tuint16_t drawn;", "\tuint8_t window;", "} turned_limits_group_t;", "",
		"static const turned_limits_group_t turned_limits_groups[] = {"]
	for g, order in frames:
		first, count = g["calls"][0], len(g["calls"])
		returns = [entries[i][7] for i in g["calls"]]
		# "[line N forward]": a case's name as the --wrong check reads it, in brackets since it has spaces.
		case = f"[{g['name']} {order}]"
		returns = [writer.maybe_wrong(r, case) if i == 0 else r for i, r in enumerate(returns)]
		out.append(f'\t{{ "{case}", "{" ".join(str(r) for r in returns)}", {first}, {count},'
			f' {sum(entries[i][7] for i in g["calls"])}, {g["window"]} }},')
	out += ["};", "", "static void", "turned_limits_window(uint32_t window)", "{", "\tif (window == 0) {",
		"\t\treplay_reset();\t/* slInitSystem's window */", "\t} else {", f"\t\t{slwindow.group(1)};", "\t}", "}", "",
		"static void", "turned_limits_run(void)", "{",
		"\tfor (uint32_t g = 0; g < sizeof(turned_limits_groups) / sizeof(turned_limits_groups[0]); g++) {",
		"\t\tconst turned_limits_group_t * const group = &turned_limits_groups[g];", "",
		"\t\treplay_case(group->name);", "\t\tturned_limits_window(group->window);",
		"\t\tfor (uint32_t k = 0; k < group->count; k++) {",
		"\t\t\tconst turned_limits_t * const call = &turned_limits[group->first + k];",
		f"\t\t\tFIXED pos[5] = {{ call->x, call->y, toFIXED({z}), call->sx, call->sy }};", "",
		f"\t\t\treplay_returned(slDispSpriteHV(pos, &(SPR_ATTR){{ call->texno, 0x{atrb}, (uint16_t)(group->first + k),"
		" 0, call->dir }, (ANGLE)call->angle));",
		"\t\t}", "\t\treplay_frame();", "\t\treplay_returns(group->returns, true);",
		f"\t\treplay_end({TABLE_FIRST} + group->drawn);", "\t}", "}", ""]
	writer.top += out
	writer.body.append("\tturned_limits_run();")
	writer.count.cases += len(frames)
	writer.count.ends += len(frames)
	writer.count.values += 2 * len(entries)


def write_corners_quads(writer, name):
	"""list_corners_quads.txt (#513): slPutPolygon quads with all four corners outside -> the command's CMDCTRL.
	The line gives the corners the projection gave, not the points, so each quad is put where a unit is a dot (z at
	the screen's distance, the unit matrix): its command gets the line's corners, which are what the rule reads."""
	lines = read_lines(writer.spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#") and not line.startswith("# from here"))
	where = f"records/{name}.txt's head"
	face = need(re.search(r"one face \(normal \(([^)]*)\), vertices ([\d ]+), (\w+_Plane), (SORT_\w+), (\w+),"
		r" its color the call's number, dir (\w+)\), the unit matrix", head), where, "the quad's face")
	normal, vertices, plane, sort, mode, direction = face.groups()
	orders = dict(re.findall(r"([0-9A-F]{4}): ([A-D](?: [A-D]){3})", head))
	ctrl_as_given = need(re.search(r"([0-9A-F]{4}): as given\)", head), where, "the CMDCTRL with the corners as given")
	if len(orders) != 3:
		raise SpecError(f"{where}: the corners' order for each CMDCTRL isn't given")
	orders[ctrl_as_given.group(1)] = "A B C D"
	orders = {int(ctrl, 16): ["ABCD".index(c) for c in order.split()] for ctrl, order in orders.items()}
	groups = corners_groups(corners_parts(lines, name))
	entries = []
	for g in groups:
		g["first"] = len(entries)
		for number, line in g["lines"]:
			at = f"records/{name}.txt:{number}"
			m = need(re.fullmatch(r"((?:\((-?\d+), (-?\d+)\) ?){4}) -> ([0-9A-F]{4})", line), at, line)
			corners = [(int(x), int(y)) for x, y in re.findall(r"\((-?\d+), (-?\d+)\)", m.group(1))]
			ctrl = int(m.group(4), 16)
			if len(corners) != 4 or ctrl not in orders:
				raise SpecError(f"{at}: can't be read: {line[:100]}")
			words = [corners[orders[ctrl][j]][i] & 0xFFFF for j in range(4) for i in range(2)]
			entries.append((corners, writer.maybe_wrong(ctrl, g["name"]), words))
	window_code, windows = corners_window_code("corners_quads", groups)
	out = ["typedef struct {", "\tint16_t points[8];\t/* the call's corners, A to D, x and y */",
		"\tuint16_t ctrl;\t\t/* the command's CMDCTRL, as the record has it */",
		"\tuint16_t corners[8];\t/* the command's corners, in CMDCTRL's order */", "} corners_quads_t;", "",
		"static const corners_quads_t corners_quads[] = {"]
	for corners, ctrl, words in entries:
		out.append("\t{ { " + ", ".join(str(v) for c in corners for v in c) + f" }}, 0x{ctrl:04X}, {{ "
			+ ", ".join(f"0x{v:04X}" for v in words) + " } },")
	out += ["};", "", "typedef struct {", "\tconst char *name;", "\tconst char *returns;", "\tuint16_t first;",
		"\tuint16_t count;", "\tuint8_t window;", "} corners_quads_group_t;", "",
		"static const corners_quads_group_t corners_quads_groups[] = {"]
	for g in groups:
		out.append(f'\t{{ "{g["name"]}", "{" ".join("1" for _l in g["lines"])}", {g["first"]}, {len(g["lines"])}, '
			f'{windows.index(g["window"]) + 1 if g["window"] else 0} }},')
	out += ["};", "",
		"/* One model a call: SGL reads it at slSynch (sprite.md, \"When SGL reads a model\"). */",
		f"static POINT corners_quads_points[{QUADS_PER_FRAME}][4];",
		f"static POLYGON corners_quads_faces[{QUADS_PER_FRAME}];",
		f"static ATTR corners_quads_attributes[{QUADS_PER_FRAME}];",
		f"static PDATA corners_quads_models[{QUADS_PER_FRAME}];", ""] + window_code + [
		"static void", "corners_quads_run(void)", "{",
		"\tfor (uint32_t g = 0; g < sizeof(corners_quads_groups) / sizeof(corners_quads_groups[0]); g++) {",
		"\t\tconst corners_quads_group_t * const group = &corners_quads_groups[g];", "",
		"\t\treplay_case(group->name);", "\t\tcorners_quads_window(group->window);",
		"\t\tslPushMatrix();", "\t\tslUnitMatrix(CURRENT);",
		"\t\tfor (uint32_t k = 0; k < group->count; k++) {",
		"\t\t\tconst corners_quads_t * const call = &corners_quads[group->first + k];", "",
		"\t\t\tfor (uint32_t j = 0; j < 4; j++) {",
		"\t\t\t\tcorners_quads_points[k][j][0] = (FIXED)call->points[j * 2] * 65536;",
		"\t\t\t\tcorners_quads_points[k][j][1] = (FIXED)call->points[j * 2 + 1] * 65536;",
		f"\t\t\t\tcorners_quads_points[k][j][2] = toFIXED({float(QUADS_Z)});", "\t\t\t}",
		f"\t\t\tcorners_quads_faces[k] = (POLYGON){{ {units(triple(normal))}, {{ {', '.join(vertices.split())} }} }};",
		f"\t\t\tcorners_quads_attributes[k] = (ATTR){{ {plane}, {sort}, 0, {mode}, (uint16_t)(group->first + k), 0,"
		f" (uint16_t){direction} }};",
		"\t\t\tcorners_quads_models[k] = (PDATA){ corners_quads_points[k], 4, &corners_quads_faces[k], 1,",
		"\t\t\t    &corners_quads_attributes[k] };",
		"\t\t\treplay_returned(slPutPolygon(&corners_quads_models[k]));",
		"\t\t}", "\t\tslPopMatrix();", "\t\treplay_frame();", "\t\treplay_returns(group->returns, true);",
		"\t\tfor (uint32_t k = 0; k < group->count; k++) {",
		"\t\t\tconst corners_quads_t * const call = &corners_quads[group->first + k];",
		f"\t\t\treplay_command_t expected = {{ 0x{CORNERS_OUT_MASK:04X}, {{ 0 }} }};", "",
		"\t\t\texpected.words[0] = call->ctrl;",
		"\t\t\tfor (uint32_t j = 0; j < 8; j++) {", "\t\t\t\texpected.words[6 + j] = call->corners[j];", "\t\t\t}",
		f"\t\t\treplay_command({TABLE_FIRST} + k, &expected);", "\t\t}",
		f"\t\treplay_end({TABLE_FIRST} + group->count);", "\t}", "}", ""]
	writer.top += out
	writer.body.append("\tcorners_quads_run();")
	writer.count.cases += len(groups)
	writer.count.ends += len(groups)
	writer.count.values += len(entries)
	writer.count.commands += len(entries)
	writer.count.words += len(entries) * bin(CORNERS_OUT_MASK).count("1")


def write_call_line(writer, name, number, line, quad=None, case=None):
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
		normal, vertices, plane, sort, color, z = quad.groups()
		writer.number += 1
		models["m1"] = f"m1_{writer.number}"
		write_model(writer, models["m1"], points, [(triple(normal), vertices.split())],
			[attribute(plane, sort, f"{int(color):04X}")])
		text = (f"{m.group(1)}slPushMatrix(); slTranslate(0, 0, {z}.0); slPutPolygon(&m1); slPopMatrix()")
	else:
		writer.number += 1
	calls = statements(text)
	made = [call_code(c, where, models) for c in calls]
	case = case or f"line {number}"
	code = [f"static void case{writer.number}(void)", "{", f'\treplay_case("{case}");']
	writer.count.cases += 1
	if (name, number) in writer.starts:
		code.append("\treplay_program_start();")
	# As the records' program: the call before each of FRAMES slSynch, its command the same after each, and two frames
	# without calls before the next line. So a word the command doesn't write is what the line before left in its
	# SpriteBuf entry, in both halves (sprite.md, "Where a command is built", #386 item 12).
	mask, words = command_words(result, where) if result != "no command" else (None, None)
	for frame in range(FRAMES):
		code += [f"\t/* frame {frame} */"] + [f"\t{c}" for c, _n in made]
		code += ["\treplay_frame();", f'\treplay_returns("{returned}", true);']
		writer.count.values += 1
		writer.count.ends += 1
		if mask is None:
			code.append(f"\treplay_end({TABLE_FIRST});")
		else:
			code += ["\t" + write_command(writer, TABLE_FIRST, mask, words, case), f"\treplay_end({TABLE_FIRST + 1});"]
	writer.top += code + ["\treplay_quiet();", "}", ""]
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


# The records that draw each face as its own model (#543, #544, #545, #546): each line a face, its points, sort and
# option, and its command or none, found in the frame by its CMDCOLR (the face's tag), or for list_light_start by the
# order the faces were drawn. replay.c's replay_faces draws FACES_FRAME of them a frame.
FACE_FILES = ("list_projection", "list_near_far", "list_near_levels", "list_light_start", "list_depth_tbl",
	"list_light_turned", "lit_texture", "depth_near", "list_corners_far", "near_clip",
	"list_far_calls", "list_least_z", "list_near_out")
FACES_FRAME = 32	# replay.c's FACES_MAX
# The native's discs: a file's frames split into discs of at most this many faces, so each disc's tables fit in work
# RAM beside libsgl (list_near_levels has 8338 faces, about 100 bytes each).
FACES_DISC = 1600
# The two screen distances the records use, and how each is set from slInitSystem's (replay_reset): polygon.md's
# slPerspective rule gives 011535DB for 60 degrees (records/list_z.txt's run checks it).
SCREEN_DISTS = {0x00A00000: [], 0x011535DB: ["slPerspective(DEGtoANG(60.0));"]}
# A face's quad in list_near_far.txt and list_depth_tbl.txt: 40 units across about its origin (their heads).
QUAD_HALF = 20
# list_light_start.txt's slots: x = -120 + 16 * s for slot s, the face's number mod 16 (its head).
LIGHT_SLOT_X0 = -120
LIGHT_SLOT_STEP = 16
LIGHT_SLOTS = 16
LIGHT_COLOR = 0x4210
LIGHT_Z = 200
NORMAL_TOWARD_EYE = (0, 0, -0x10000)
WORD_COLOR = 3
WORD_COLOR_BIT = 1 << WORD_COLOR


def s32(text):
	"""A 16.16 longword in hex, signed."""
	value = int(text, 16)
	return value - (1 << 32) if value & 0x80000000 else value


def face_command(text, where):
	"""(mask, words) of a face's command, or (0, 16 zeros) for "no command"."""
	if text.strip() == "no command":
		return 0, [0] * (WORDS + 1)
	return command_words(text.strip(), where)


def face_sort(sort, option, where):
	if not re.fullmatch(r"SORT_(?:BFR|MIN|MAX|CEN)", sort) or option not in ("No_Option", "UseNearClip", "UseLight", "UseDepth"):
		raise SpecError(f"{where}: can't be read: the sort {sort} {option}")
	return sort if option == "No_Option" else f"{sort}|{option}"


def square(half, z):
	return [(-half, -half, z), (half, -half, z), (half, half, z), (-half, half, z)]


def face_groups_projection(spec, name):
	lines = read_lines(spec, name)
	groups, faces, state = [], [], None
	k = 0
	while k < len(lines):
		line = lines[k]
		if not line.startswith("["):
			k += 1
			continue
		where = f"records/{name}.txt:{k + 1}"
		m = need(re.fullmatch(r"\[proj (\d+)\] MsScreenDist ([0-9A-F]{8}); tag ([0-9A-F]{4})", line), where, line)
		number, dist, tag = int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16)
		if dist not in SCREEN_DISTS:
			raise SpecError(f"{where}: MsScreenDist {dist:08X} isn't one this script sets")
		mm = need(re.fullmatch(r"    M: (.*)", lines[k + 1]), f"records/{name}.txt:{k + 2}", lines[k + 1])
		matrix = [s32(v) for v in mm.group(1).replace("|", " ").split()]
		if len(matrix) != 12:
			raise SpecError(f"records/{name}.txt:{k + 2}: the matrix isn't 12 longwords")
		mp = need(re.fullmatch(r"    m: points (.*)", lines[k + 2]), f"records/{name}.txt:{k + 3}", lines[k + 2])
		points = [tuple(s32(v) for v in p.split(", ")) for p in re.findall(r"\(([^)]*)\)", mp.group(1))]
		if len(points) != 4:
			raise SpecError(f"records/{name}.txt:{k + 3}: the quad hasn't four points")
		mask, words = face_command(lines[k + 3], f"records/{name}.txt:{k + 4}")
		if state != dist or len(faces) == FACES_FRAME:
			if faces:
				groups.append(group)
			faces = []
			group = {"label": f"proj {number}", "before": ["replay_reset();"] + SCREEN_DISTS[dist], "faces": faces,
				"order": False, "one": True, "after": [], "words": 0}
			state = dist
		faces.append({"points": points, "normal": NORMAL_TOWARD_EYE, "sort": "SORT_CEN", "color": tag, "matrix": matrix,
			"mask": mask, "words": words})
		k += 4
	if faces:
		groups.append(group)
	return groups


def face_groups_near_far(spec, name):
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	window = need(re.search(r"(slWindow\(\d+, \d+, \d+, \d+, \d+, \d+, \d+\)) at the head of each frame", head),
		f"records/{name}.txt's head", "the far faces' window").group(1)
	groups, faces, state = [], [], None
	for k, line in enumerate(lines):
		if not line.startswith("["):
			continue
		where = f"records/{name}.txt:{k + 1}"
		m = need(re.fullmatch(r"\[face (\d+)\] (near|far) (SORT_\w+) (\w+); z ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8})"
			r" ([0-9A-F]{8}); tag ([0-9A-F]{4})", line), where, line)
		number, kind = int(m.group(1)), m.group(2)
		zs = [s32(z) for z in m.groups()[4:8]]
		points = [(x * 0x10000, y * 0x10000, z) for (x, y, _z), z in zip(square(QUAD_HALF, 0), zs)]
		mask, words = face_command(lines[k + 1], f"records/{name}.txt:{k + 2}")
		if state != kind or len(faces) == FACES_FRAME:
			if faces:
				groups.append(group)
			faces = []
			group = {"label": f"face {number}", "before": ["replay_reset();"] + ([f"{window};"] if kind == "far" else []),
				"faces": faces, "order": False, "one": True, "after": [], "words": 0}
			state = kind
		faces.append({"points": points, "normal": NORMAL_TOWARD_EYE, "sort": face_sort(m.group(3), m.group(4), where),
			"color": int(m.group(9), 16), "matrix": None, "mask": mask, "words": words})
	if faces:
		groups.append(group)
	return groups


def face_groups_near_levels(spec, name):
	groups, faces, state = [], [], None
	for k, line in enumerate(read_lines(spec, name)):
		if not line.startswith("["):
			continue
		where = f"records/{name}.txt:{k + 1}"
		m = need(re.fullmatch(r"\[face (\d+)\] MsScreenDist ([0-9A-F]{8}) level (\d+) (SORT_\w+) (\w+); (.*); tag ([0-9A-F]{4}):"
			r" (.*)", line), where, line)
		number, dist, level = int(m.group(1)), int(m.group(2), 16), int(m.group(3))
		if dist not in SCREEN_DISTS:
			raise SpecError(f"{where}: MsScreenDist {dist:08X} isn't one this script sets")
		shape = m.group(6)
		sq = re.fullmatch(r"square ([0-9A-F]{8}) z ([0-9A-F]{8})", shape)
		if sq:
			points = square(s32(sq.group(1)), s32(sq.group(2)))
		else:
			pm = need(re.fullmatch(r"points (.*)", shape), where, shape)
			points = [tuple(s32(v) for v in p.split(", ")) for p in re.findall(r"\(([^)]*)\)", pm.group(1))]
			if len(points) != 4:
				raise SpecError(f"{where}: the quad hasn't four points")
		mask, words = face_command(m.group(8), where)
		if state != (dist, level) or len(faces) == FACES_FRAME:
			if faces:
				groups.append(group)
			faces = []
			group = {"label": f"face {number}", "before": ["replay_reset();"] + SCREEN_DISTS[dist] + [f"slZdspLevel({level});"],
				"faces": faces, "order": False, "one": True, "after": [], "words": 0}
			state = (dist, level)
		faces.append({"points": points, "normal": NORMAL_TOWARD_EYE, "sort": face_sort(m.group(4), m.group(5), where),
			"color": int(m.group(7), 16), "matrix": None, "mask": mask, "words": words})
	if faces:
		groups.append(group)
	return groups


def face_groups_light_start(spec, name):
	"""list_light_start.txt's faces with no slLight, and again after each slLight((0, 0, z)) the head names, with the
	faces it lists after the faces for that z in their own CMDCOLR (polygon.md 0.3.5, "What slLight keeps": slLight
	keeps z as it is, and the rule gives those lights' faces, #546, #820)."""
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	runs = [(int(z, 16), int(n)) for z, n in re.findall(r"z ([0-9A-F]+)H: (\d+) faces differ", head)]
	if len(runs) != 4 or (0x10000, 0) not in runs:
		raise SpecError(f"{where}: can't be read: the runs with slLight((0, 0, z))")
	listed = []
	for k, line in enumerate(lines):
		if line.startswith("    "):
			for item in line.split():
				m = need(re.fullmatch(r"(\d+)=([0-9A-F]{4})", item), f"records/{name}.txt:{k + 1}", line)
				listed.append((int(m.group(1)), int(m.group(2), 16)))
	differ = {}
	for z, count in runs:
		differ[z] = dict(listed[:count])
		if len(differ[z]) != count:
			raise SpecError(f"records/{name}.txt: the faces listed for z {z:X}H aren't {count}")
		listed = listed[count:]
	if listed:
		raise SpecError(f"records/{name}.txt: {len(listed)} faces listed past the runs the head names")
	faces = []
	for k, line in enumerate(lines):
		if not line.startswith("["):
			continue
		at = f"records/{name}.txt:{k + 1}"
		m = need(re.fullmatch(r"\[face (\d+)\] slot (\d+) normal ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8}) (front|back):"
			r" ([0-9A-F]{4})", line), at, line)
		number, slot = int(m.group(1)), int(m.group(2))
		if slot != number % LIGHT_SLOTS:
			raise SpecError(f"{at}: slot {slot} isn't face {number} mod {LIGHT_SLOTS}")
		x = LIGHT_SLOT_X0 + LIGHT_SLOT_STEP * slot
		points = [((x + px) * 0x10000, py * 0x10000, LIGHT_Z * 0x10000) for px, py, _z in square(QUAD_HALF, 0)]
		words = [0] * (WORDS + 1)
		words[WORD_COLOR] = int(m.group(7), 16)
		faces.append({"points": points, "normal": tuple(s32(m.group(g)) for g in (3, 4, 5)), "sort": "SORT_CEN|UseLight",
			"color": LIGHT_COLOR, "matrix": None, "mask": WORD_COLOR_BIT, "words": words, "number": number})
	if any(n >= len(faces) for z in differ for n in differ[z]):
		raise SpecError(f"records/{name}.txt: a face listed after the faces isn't one of them")
	groups = []
	# list_models, after it on the PC, takes the last light as slInitSystem's: (0, 0, 10000H) goes last. slLight goes
	# before every frame of a run, not only its first: a native disc can start in the middle of a run, and slLight
	# keeps the vector as it is given, so calling it again changes nothing (polygon.md, "What slLight keeps").
	for z in [None] + [z for z, _n in runs if z != 0x10000] + [0x10000]:
		light = None if z is None else f"slLight((FIXED[3]){{ 0, 0, 0x{z:08X} }});"
		changed = differ.get(z, {})
		run_faces = []
		for face in faces:
			if face["number"] in changed:
				face = dict(face, words=list(face["words"]))
				face["words"][WORD_COLOR] = changed[face["number"]]
			run_faces.append(face)
		for first in range(0, len(run_faces), LIGHT_SLOTS):
			group_faces = run_faces[first:first + LIGHT_SLOTS]
			if group_faces[0]["number"] % LIGHT_SLOTS:
				raise SpecError(f"records/{name}.txt: face {group_faces[0]['number']} doesn't start a frame")
			groups.append({"label": f"face {group_faces[0]['number']}" + (f", slLight((0, 0, {z:X}H))" if light else ""),
				"before": [light] if light else [], "faces": group_faces, "order": True, "one": False,
				"after": [], "words": 0})
	return groups, 0


# list_light_turned.txt's quads (its head): the model's four points 20 units about its origin at z 0.
LIGHT_TURNED_QUADS = 24


def face_groups_light_turned(spec, name):
	"""list_light_turned.txt (polygon.md 0.3.5, "Where the rule rounds", #546, #820): each frame of each set a group,
	slLight with the frame's light before it, then its 24 quads in the order of their commands, each its own model
	drawn under its matrix loaded with slLoadMatrix, its CMDCOLR compared."""
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	need(re.search(r"points \(-20, -20, 0\) \(20, -20, 0\) \(20, 20, 0\) \(-20, 20, 0\)", head), where, "the points")
	need(re.search(rf"CL32KRGB, {LIGHT_COLOR:04X}H", head), where, "the colour")
	need(re.search(rf"then {LIGHT_TURNED_QUADS} quads", head), where, "the quads a frame")
	if QUAD_HALF != 20:
		raise SpecError(f"{where}: its quads are 40 units across, and QUAD_HALF is {QUAD_HALF}")
	points = [(x * 0x10000, y * 0x10000, z) for x, y, z in square(QUAD_HALF, 0)]
	groups = []
	for k, line in enumerate(lines):
		at = f"records/{name}.txt:{k + 1}"
		if line.startswith("[set"):
			m = need(re.fullmatch(r"\[set ([AB]) frame (\d+)\] light ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8})", line), at,
				line)
			light = ", ".join(f"(FIXED)0x{m.group(g)}" for g in (3, 4, 5))
			groups.append({"label": f"set {m.group(1)} frame {m.group(2)}", "frame": int(m.group(2)),
				"before": [f"slLight((FIXED[3]){{ {light} }});"], "faces": [], "order": True, "one": False, "after": [],
				"words": 0})
		elif line.startswith("  [quad"):
			m = need(re.fullmatch(r"  \[quad (\d+)\.(\d+)\] matrix ((?:[0-9A-F]{8} ){12})normal ([0-9A-F]{8}) ([0-9A-F]{8})"
				r" ([0-9A-F]{8}) (front|back): ([0-9A-F]{4})", line), at, line)
			if not groups or int(m.group(1)) != groups[-1]["frame"]:
				raise SpecError(f"{at}: its frame isn't the light line's before it")
			words = [0] * (WORDS + 1)
			words[WORD_COLOR] = int(m.group(8), 16)
			groups[-1]["faces"].append({"points": points, "normal": tuple(s32(m.group(g)) for g in (4, 5, 6)),
				"sort": "SORT_CEN|UseLight", "color": LIGHT_COLOR, "matrix": [s32(v) for v in m.group(3).split()],
				"mask": WORD_COLOR_BIT, "words": words, "number": int(m.group(2))})
		elif line.strip() and not line.startswith("#"):
			raise SpecError(f"{at}: can't be read: {line[:80]}")
	for group in groups:
		if len(group["faces"]) != LIGHT_TURNED_QUADS:
			raise SpecError(f"records/{name}.txt: {group['label']} has {len(group['faces'])} quads")
		del group["frame"]
	return groups


# lit_texture.txt's texture: the record compares no word the texture gives, so any one of the table.
LIT_TEXTURE = 0
WORD_PMOD = 2
WORD_GRDA = 14


def face_groups_lit_texture(spec, name):
	"""lit_texture.txt (polygon.md, "A lit face with a texture", #934, #508): each face a frame, its slLight before it,
	its CMDPMOD, CMDCOLR and CMDGRDA compared."""
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	need(re.search(r"\(-20,-20,0\), \(20,-20,0\), \(20,20,0\), \(-20,20,0\)\) with SORT_CEN, UseTexture, UseLight and the"
		r" options named", head), where, "the quad and its options")
	need(re.search(r"depth levels slSetDepthLimit's start ones", head), where, "the depth levels")
	points = [(x * 0x10000, y * 0x10000, z) for x, y, z in square(QUAD_HALF, 0)]
	groups = []
	for k, line in enumerate(lines):
		if line.startswith("#") or not line.strip():
			continue
		at = f"records/{name}.txt:{k + 1}"
		longs = r"((?:[0-9A-F]{8} ?)+)"
		m = need(re.fullmatch(rf"([\w ]+); ([0-9A-F]{{4}}) ([0-9A-F]{{4}}) ([0-9A-F]{{4}}); {longs}; {longs}; {longs} ->"
			r" ([0-9A-F]{4}) ([0-9A-F]{4}) ([0-9A-F]{4})", line), at, line)
		options = [] if m.group(1) == "none" else m.group(1).split()
		light, normal, matrix = ([s32(v) for v in m.group(g).split()] for g in (5, 6, 7))
		if any(o not in ("UseDepth", "UseGouraud") for o in options) or (len(light), len(normal), len(matrix)) != (3, 3, 12):
			raise SpecError(f"{at}: can't be read: {line[:100]}")
		words = [0] * (WORDS + 1)
		words[WORD_PMOD], words[WORD_COLOR], words[WORD_GRDA] = (int(m.group(g), 16) for g in (8, 9, 10))
		groups.append({"label": f"line {k + 1}", "before": [f"slLight((FIXED[3]){{ {', '.join(str(v) for v in light)} }});"],
			"faces": [{"points": points, "normal": tuple(normal), "sort": "|".join(["SORT_CEN", "UseTexture", "UseLight"] + options),
				"color": int(m.group(3), 16), "matrix": matrix, "mask": 1 << WORD_PMOD | 1 << WORD_COLOR | 1 << WORD_GRDA,
				"words": words, "own": (int(m.group(2), 16), int(m.group(4), 16), LIT_TEXTURE, 0xFFFF, False)}],
			"order": True, "one": True, "after": [], "words": 0})
	return groups


# list_corners_far.txt's faces: z at the screen's distance, where a unit is a dot, and the three points after the first,
# inside the window and 9 dots or less from the center, as its head says. The order their corners go in the command when
# the first one is outside the window, B first (sprite.md, "The corner a command starts at"): list_corners_quads.txt's
# head gives CMDCTRL 0014 for it.
FAR_Z = 160
FAR_OTHERS = ((9, -9), (9, 9), (-9, 9))
FAR_ORDER = (1, 0, 3, 2)
FAR_CTRL = 0x0014
CTRL_AS_GIVEN = 0x0004
WORD_CTRL = 0
WORD_XA = 6
CORNER_WORDS = tuple(range(WORD_XA, WORD_XA + 8))
CORNERS_MASK = 1 << WORD_CTRL | sum(1 << w for w in CORNER_WORDS)
# slInitSystem's window about its center (sprite.md, "Inside and outside").
WINDOW_INSIDE = (-160, 159, -112, 111)


def face_groups_corners_far(spec, name):
	"""list_corners_far.txt (polygon.md, "Points very far out", #386): a quad for each point, its first corner the
	point, 32 a frame in the order of their commands; the last part's with slDispPolygon."""
	lines = read_lines(spec, name)
	need(re.search(r"the other three are 9 dots or less from the centre", lines[2]), f"records/{name}.txt's head", "the quad")
	left, right, top, bottom = WINDOW_INSIDE
	groups, flat, expected_count, part, across_both = [], False, 0, 0, []
	for k, line in enumerate(lines):
		at = f"records/{name}.txt:{k + 1}"
		items = line.split()
		if line.startswith("##"):
			if expected_count != part:
				raise SpecError(f"{at}: the part before has {part} points and says {expected_count}")
			head, part, faces, items = line, 0, None, []
			expected_count = int(need(re.search(r": (\d+) points", line), at, "how many points").group(1))
			if "slDispPolygon" in line:
				# The record gives the rule and not its points, "the corner is the point itself in 1000": the points of
				# the part with x and y at random stand for them, with their own places as the corners.
				need(re.search(r"the corner is the point itself in 1000$", line), at, "slDispPolygon's corners")
				flat, items = True, [f"{p}>{p}" for p in across_both]
		elif line.startswith("#") or not items:
			continue
		elif head.startswith("## x and y at random"):
			across_both += [item.split(">")[0] for item in items]
		for item in items:
			m = need(re.fullmatch(r"(-?\d+),(-?\d+)>(-?\d+),(-?\d+)", item), at, item)
			x, y, out_x, out_y = (int(v) for v in m.groups())
			if faces is None or len(faces) == FACES_FRAME:
				faces = []
				groups.append({"label": f"line {k + 1}, {item}", "before": [], "faces": faces, "order": True, "one": True,
					"after": [], "words": 0})
			faces.append(far_face(x, y, out_x, out_y, 0x8001 + len(faces), flat))
			part += 1
	if expected_count != part or not groups:
		raise SpecError(f"records/{name}.txt: the last part has {part} points and says {expected_count}")
	return groups


def far_face(x, y, out_x, out_y, color, flat=False):
	"""A face of the records of points far out: its first corner the point (x, y) in dots from the center, at FAR_Z where
	a unit is a dot, the others FAR_OTHERS; its command's first corner (out_x, out_y), from the corner a command starts
	at (sprite.md). flat: slDispPolygon's."""
	left, right, top, bottom = WINDOW_INSIDE
	corners = [(out_x, out_y)] + list(FAR_OTHERS)
	inside = left <= out_x <= right and top <= out_y <= bottom
	words = [0] * (WORDS + 1)
	words[WORD_CTRL] = CTRL_AS_GIVEN if inside else FAR_CTRL
	for w, c in enumerate(range(4) if inside else FAR_ORDER):
		words[WORD_XA + 2 * w], words[WORD_XA + 2 * w + 1] = (v & 0xFFFF for v in corners[c])
	return {"points": [(px * 0x10000, py * 0x10000, FAR_Z * 0x10000) for px, py in ((x, y),) + FAR_OTHERS],
		"normal": NORMAL_TOWARD_EYE, "sort": "SORT_CEN", "color": color, "matrix": None, "mask": CORNERS_MASK,
		"words": words, "own": (DEPTH_NEAR_ATRB, 0, 0, 0xFFFF, True) if flat else None}


def in_frames(faces, label, before=(), after=(), one=True):
	"""faces in frames of FACES_FRAME, their colors 8001H and up in each, before ahead of each frame and after behind it:
	on the native the frames go on several discs, each a program of its own, so each sets its state."""
	groups = []
	for k in range(0, len(faces), FACES_FRAME):
		frame = faces[k:k + FACES_FRAME]
		for j, face in enumerate(frame):
			face["color"] = 0x8001 + j
			if face["mask"] == WORD_COLOR_BIT:
				face["words"] = [0] * WORD_COLOR + [face["color"]] + [0] * (WORDS - WORD_COLOR)
		groups.append({"label": f"{label} face {k}", "before": list(before), "faces": frame, "order": False, "one": one,
			"after": list(after), "words": 0})
	return groups


# list_far_calls.txt's four functions that project, as its program drew them (its head), and replay.h's names.
FAR_FUNCTIONS = (("slPutPolygon", "REPLAY_POLYGON"), ("slPutPolygonS", "REPLAY_POLYGON_S"),
	("slPutPolygonX", "REPLAY_POLYGON_X"), ("slPutPolygonX with UseGouraud", "REPLAY_POLYGON_X_GOURAUD"))


def face_groups_far_calls(spec, name):
	"""list_far_calls.txt (polygon.md, "Points very far out", #1056): each set's points drawn by each function that
	projects, with no slNearClipFlag yet, after slNearClipFlag(0), where the corner is the point, and after
	slNearClipFlag(1). Its points are whole dots, so both sets are drawn at FAR_Z (list_corners_far.txt's way).
	slDispPolygon's, whose corner is the point, are list_corners_far.txt's."""
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#") and not line.startswith("##"))
	where = f"records/{name}.txt's head"
	need(re.search(r"the other three 9 dots or less from the center", head), where, "the quad")
	need(re.search(r"slNearClipFlag\(0\) the corner was x,y itself with the four", head), where, "the corner with 0")
	sets = []		# [(label, count, [(x, y, u, v)])]
	for k, line in enumerate(lines):
		at = f"records/{name}.txt:{k + 1}"
		if line.startswith("##"):
			count = int(need(re.search(r": (\d+) points", line), at, "how many points").group(1))
			sets.append((need(re.match(r"## (at z \d+)", line), at, "the set").group(1), count, []))
			continue
		if line.startswith("#") or not line:
			continue
		if not sets:
			raise SpecError(f"{at}: a point before the first set")
		for item in line.split():
			sets[-1][2].append(tuple(int(v) for v in need(re.fullmatch(r"(-?\d+),(-?\d+)>(-?\d+),(-?\d+)", item), at,
				item).groups()))
	groups = []
	for label, count, points in sets:
		if len(points) != count:
			raise SpecError(f"records/{name}.txt: {label} has {len(points)} points and says {count}")
		for flag in (None, 0, 1):
			for function, replay in FAR_FUNCTIONS:
				faces = [far_face(x, y, x if flag == 0 else u, y if flag == 0 else v, 0) for x, y, u, v in points]
				before = ([] if flag is None else [f"slNearClipFlag({flag});"]) + [f"replay_face_function({replay});"]
				groups += in_frames(faces, f"{label}, {function}, flag {'none' if flag is None else flag},", before,
					["replay_face_function(REPLAY_POLYGON);", "slNearClipFlag(1);"], "X" not in replay)
	if not groups:
		raise SpecError(f"records/{name}.txt has no set")
	return groups


# list_least_z.txt's other three points, 400 units away (its head), and the words it gives: the first corner's two.
LEAST_Z_OTHERS = ((20, -30), (20, 30), (-20, 30))
LEAST_Z_OTHERS_AT = 400
LEAST_Z_QUADS = 64		# a line's


def face_groups_least_z(spec, name):
	"""list_least_z.txt (polygon.md, "The least z of a point", #1056): a quad for each z, its first point at it and the
	others far enough that SORT_MAX draws it, at every level and both distances, after slNearClipFlag(0); what is
	compared is the first corner."""
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#") and not line.startswith("##"))
	where = f"records/{name}.txt's head"
	need(re.search(r"the other three \(20, -30\), \(20, 30\) and \(-20, 30\) at z 400", head), where, "the quad")
	need(re.search(r"SORT_MAX, No_Texture, CL32KRGB, No_Option", head), where, "the face")
	need(re.search(r"slNearClipFlag\(0\) called once", head), where, "the flag")
	sections = []		# [((dist, level), [faces])]
	for k, line in enumerate(lines):
		at = f"records/{name}.txt:{k + 1}"
		if line.startswith("##"):
			m = need(re.fullmatch(r"## MsScreenDist ([0-9A-F]{8}), level (\d+): last [0-9A-F]{8}", line), at, line)
			dist = int(m.group(1), 16)
			if dist not in SCREEN_DISTS:
				raise SpecError(f"{at}: MsScreenDist {dist:08X} isn't one this script sets")
			sections.append(((dist, int(m.group(2))), []))
			continue
		if line.startswith("#") or not line:
			continue
		if not sections:
			raise SpecError(f"{at}: a line before the first level")
		m = need(re.fullmatch(r"([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8}): (.*)", line), at, line)
		x, y, z, step = (s32(v) for v in m.groups()[:4])
		corners = []
		for item in m.group(5).split():
			c = need(re.fullmatch(r"(-?\d+),(-?\d+)(?:\*(\d+))?", item), at, item)
			corners += [(int(c.group(1)), int(c.group(2)))] * int(c.group(3) or 1)
		if len(corners) != LEAST_Z_QUADS:
			raise SpecError(f"{at}: {len(corners)} corners, not {LEAST_Z_QUADS}")
		for quad, (cx, cy) in enumerate(corners):
			# The record's first corner is the point's: with it outside the window the command starts at B, and it is in
			# XB (sprite.md, "The corner a command starts at", list_corners_quads.txt's order FAR_ORDER).
			left, right, top, bottom = WINDOW_INSIDE
			at_word = WORD_XA if left <= cx <= right and top <= cy <= bottom else WORD_XA + 2 * FAR_ORDER.index(0)
			words = [0] * (WORDS + 1)
			words[at_word], words[at_word + 1] = cx & 0xFFFF, cy & 0xFFFF
			sections[-1][1].append({"points": [(x, y, z + quad * step)] + [(px * 0x10000, py * 0x10000,
				LEAST_Z_OTHERS_AT * 0x10000) for px, py in LEAST_Z_OTHERS], "normal": NORMAL_TOWARD_EYE, "sort": "SORT_MAX",
				"color": 0, "matrix": None, "mask": 0b11 << at_word, "words": words})
	groups = []
	for (dist, level), faces in sections:
		before = ["replay_reset();"] + SCREEN_DISTS[dist] + ["slNearClipFlag(0);", f"slZdspLevel({level});"]
		# slInitSystem's flag, level and distance back, for what runs after in the same program.
		groups += in_frames(faces, f"MsScreenDist {dist:08X} level {level},", before, ["slNearClipFlag(1);", "replay_reset();"])
	if not groups:
		raise SpecError(f"records/{name}.txt has no level")
	return groups


def face_groups_near_out(spec, name):
	"""list_near_out.txt (polygon.md, slNearClipFlag, "With 0, UseNearClip and a corner very far out", #1056): a quad
	with its first point R times a direction, at each R of the record's and each option and flag; what is compared is
	whether the face has a command."""
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	need(re.search(r"A flat quad at z 160, where a unit is a dot, SORT_CEN, Dual_Plane", head), where, "the quad")
	need(re.search(r"the other three are \(20, -30\), \(20, 30\) and \(-20, 30\)", head), where, "the points")
	first, last, step, before = (int(v) for v in need(re.search(r"R from (\d+) to (\d+) in steps of (\d+), and then each R"
		r" from (\d+) before the first one with no command to 1 past it", head), where, "the Rs").groups())
	groups = []
	for k, line in enumerate(lines):
		if line.startswith("#") or not line:
			continue
		at = f"records/{name}.txt:{k + 1}"
		m = need(re.fullmatch(r"flag ([01]), (UseNearClip|No_Option), \((-?\d+), (-?\d+)\): (\d+) to (\d+)"
			r"(?:, none from (\d+) to (\d+))?", line), at, line)
		flag, option, dx, dy = m.group(1), m.group(2), int(m.group(3)), int(m.group(4))
		drawn_to, none = int(m.group(6)), m.group(7) and int(m.group(7))
		if int(m.group(5)) != first or (none and (none != drawn_to + 1 or int(m.group(8)) != last)) or (
				not none and drawn_to != last):
			raise SpecError(f"{at}: the R's aren't the head's")
		radii = set(range(first, last + 1, step))
		if none:
			radii |= set(range(none - before, none + 2))
		faces = [{"points": [(r * dx * 0x10000, r * dy * 0x10000, FAR_Z * 0x10000)] + [(px * 0x10000, py * 0x10000,
			FAR_Z * 0x10000) for px, py in LEAST_Z_OTHERS], "normal": NORMAL_TOWARD_EYE,
			"sort": "SORT_CEN" + ("|UseNearClip" if option == "UseNearClip" else ""), "color": 0, "matrix": None,
			"mask": WORD_COLOR_BIT if r <= drawn_to else 0, "words": [0] * (WORDS + 1)} for r in sorted(radii)]
		groups += in_frames(faces, f"line {k + 1},", [f"slNearClipFlag({flag});"], ["slNearClipFlag(1);"])
	if not groups:
		raise SpecError(f"records/{name}.txt has no line")
	return groups


# list_near_key.txt's lines (#1056): 64 quads each; a "cen" or "side" line's go in two frames of FACES_FRAME, a "key"
# line's in one, its quad and 63 flat ones after it.
NEAR_KEY_QUADS = 64
NEAR_KEY_CEN, NEAR_KEY_KEY, NEAR_KEY_SIDE = 0, 1, 2


def write_near_key(writer, name):
	"""list_near_key.txt (polygon.md, "The least z of a point", #1056): a point nearer than a quarter of the near plane
	in its face's key and side. "cen": how many of the quads, their other points farther each time, have no command.
	"key": how many of the flat quads after it come before the quad in the list. "side": which of a Single_Plane face's
	z have a command. What is compared is which faces have one, and the key's place; a table and a loop, since its
	41472 faces as tables of their own would fill 26 discs."""
	lines = read_lines(writer.spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#") and not line.startswith("##"))
	where = f"records/{name}.txt's head"
	need(re.search(r"the first point is \(x, 0, z1\) and the other three \(20, -30\), \(20, 30\) and \(-20, 30\) at zo", head),
		where, "the quad")
	need(re.search(r"Dual_Plane, SORT_CEN, x 0, 64 values of zo", head), where, "the cen lines")
	need(re.search(r"Single_Plane, SORT_MAX, x 10, zo 400, 64 values of z1", head), where, "the side lines")
	need(re.search(r"Drawn with slPutPolygonS", head), where, "the function")
	need(re.search(r"slNearClipFlag\(0\) called once", head), where, "the flag")
	zo, flats, first, second, last = (int(v) for v in need(re.search(r"one such quad, zo (\d+) and No_Option, called first,"
		r" with (\d+) flat ones after it at z (\d+), (\d+) \.\.\. (\d+)", head), where, "the key lines").groups())
	step = second - first
	if flats + 1 != NEAR_KEY_QUADS or first + (flats - 1) * step != last:
		raise SpecError(f"{where}: the key lines' flat quads aren't {NEAR_KEY_QUADS - 1} from {first} by {step}")
	sections, entries = [], []
	cen = re.compile(r"cen (No_Option|UseNearClip) ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8}): (\d+)")
	key = re.compile(r"key ([0-9A-F]{8}): (\d+)")
	side = re.compile(r"side \(([0-9A-F]{8}), 0, ([0-9A-F]{8})\) ([0-9A-F]{8}) ([0-9A-F]{8}): ([01]{64})")
	for k, line in enumerate(lines):
		at = f"records/{name}.txt:{k + 1}"
		if line.startswith("##"):
			m = need(re.fullmatch(r"## MsScreenDist ([0-9A-F]{8}), level (\d+)", line), at, line)
			dist = int(m.group(1), 16)
			if dist not in SCREEN_DISTS:
				raise SpecError(f"{at}: MsScreenDist {dist:08X} isn't one this script sets")
			sections.append((dist, int(m.group(2))))
			continue
		if line.startswith("#") or not line:
			continue
		if not sections:
			raise SpecError(f"{at}: a line before the first level")
		e = {"line": k + 1, "section": len(sections) - 1, "near": 0, "z1": 0, "zo": 0, "step": 0, "nx": 0, "nz": 0, "n": 0,
			"bits": 0}
		if m := cen.fullmatch(line):
			e.update(kind=NEAR_KEY_CEN, near=int(m.group(1) == "UseNearClip"), z1=s32(m.group(2)), zo=s32(m.group(3)),
				step=s32(m.group(4)), n=int(m.group(5)))
			drawn = [q >= e["n"] for q in range(NEAR_KEY_QUADS)]
		elif m := key.fullmatch(line):
			e.update(kind=NEAR_KEY_KEY, z1=s32(m.group(1)), zo=zo * 0x10000, n=int(m.group(2)))
			drawn = [True] * NEAR_KEY_QUADS
		elif m := side.fullmatch(line):
			bits = m.group(5)
			e.update(kind=NEAR_KEY_SIDE, nx=s32(m.group(1)), nz=s32(m.group(2)), z1=s32(m.group(3)), step=s32(m.group(4)),
				bits=sum(1 << q for q in range(NEAR_KEY_QUADS) if bits[q] == "1"))
			drawn = [c == "1" for c in bits]
		else:
			raise SpecError(f"{at}: can't be read: {line[:100]}")
		label = f"line {e['line']}"
		e["wrong_at"] = drawn.index(True) if any(drawn) else 0
		e["wrong"] = writer.maybe_wrong(0, label) if any(drawn) else 0
		entries.append(e)
		frames = 1 if e["kind"] == NEAR_KEY_KEY else NEAR_KEY_QUADS // FACES_FRAME
		writer.count.cases += 1
		writer.count.ends += frames
		writer.count.commands += NEAR_KEY_QUADS
		writer.count.words += sum(drawn)
		writer.count.values += NEAR_KEY_QUADS + (e["kind"] == NEAR_KEY_KEY)
	if not entries:
		raise SpecError(f"records/{name}.txt has no line")
	out = ["typedef struct {", "\tuint16_t line;", "\tuint8_t kind, section, near, wrong_at, wrong;", "\tuint32_t n;",
		"\tint32_t z1, zo, step, nx, nz;", "\tuint64_t bits;", "} near_key_t;", "", "static const near_key_t near_keys[] = {"]
	out += [f"\t{{ {e['line']}, {e['kind']}, {e['section']}, {e['near']}, {e['wrong_at']}, {e['wrong']}, {e['n']},"
		f" {e['z1']}, {e['zo']}, {e['step']}, {e['nx']}, {e['nz']}, 0x{e['bits']:016X}ULL }}," for e in entries]
	out += ["};", "", "static void", "near_key_section(uint32_t section)", "{", "\treplay_reset();", "\tswitch (section) {"]
	for k, (dist, level) in enumerate(sections):
		out += [f"\tcase {k}:"] + [f"\t\t{c}" for c in SCREEN_DISTS[dist]] + [f"\t\tslZdspLevel({level});", "\t\tbreak;"]
	out += ["\tdefault:", "\t\tbreak;", "\t}", "}", "",
		"/* Quad q of the line: (x, 0, z1) and three at zo, or a \"key\" line's flat quad q - 1. */",
		"static void", "near_key_face(replay_face_t *face, const near_key_t *e, uint32_t q)", "{",
		"\tstatic const int32_t at[4][2] = { { 20, -30 }, { 20, 30 }, { -20, 30 }, { -20, -30 } };",
		f"\tconst bool flat = (e->kind == {NEAR_KEY_KEY}) && (q != 0);",
		f"\tconst bool side = e->kind == {NEAR_KEY_SIDE};",
		f"\tconst int32_t zo = flat ? (({first} + ((int32_t)q - 1) * {step}) << 16) :",
		f"\t    (e->zo + ((e->kind == {NEAR_KEY_CEN}) ? (int32_t)q * e->step : 0));",
		f"\tconst bool drawn = (e->kind == {NEAR_KEY_KEY}) || (side ? (((e->bits >> q) & 1) != 0) : (q >= e->n));", "",
		"\t*face = (replay_face_t){ 0 };",
		"\tfor (uint32_t c = 0; c < 4; c++) {",
		"\t\tconst uint32_t other = flat ? c : (c + 3) % 4;", "",
		"\t\tface->points[c][0] = at[other][0] * 65536;",
		"\t\tface->points[c][1] = at[other][1] * 65536;",
		"\t\tface->points[c][2] = zo;", "\t}",
		"\tif (!flat) {",
		"\t\tface->points[0][0] = side ? (10 * 65536) : 0;",
		"\t\tface->points[0][1] = 0;",
		"\t\tface->points[0][2] = e->z1 + (side ? (int32_t)q * e->step : 0);",
		f"\t\tif (side) {{", f"\t\t\tface->points[1][2] = face->points[2][2] = face->points[3][2] = {zo} << 16;", "\t\t}", "\t}",
		"\tface->normal[0] = side ? e->nx : 0;",
		"\tface->normal[2] = side ? e->nz : -65536;",
		"\tface->sort = (uint16_t)((side ? (SORT_MAX | REPLAY_SINGLE_PLANE) : SORT_CEN) | (e->near ? UseNearClip : 0));",
		"\tface->color = (uint16_t)(0x8001 + q);",
		f"\tface->expected.mask = drawn ? 0x{WORD_COLOR_BIT:04X} : 0;",
		f"\tface->expected.words[{WORD_COLOR}] = (uint16_t)(face->color ^ ((q == e->wrong_at) ? e->wrong : 0));", "}", "",
		"static void", "near_key_run(void)", "{",
		f"\tstatic replay_face_t faces[{NEAR_KEY_QUADS}];",
		"\tstatic char name[16];",
		"\tuint32_t section = UINT32_MAX;", "",
		"\tslNearClipFlag(0);",
		"\treplay_face_function(REPLAY_POLYGON_S);",
		"\tfor (uint32_t l = 0; l < sizeof(near_keys) / sizeof(near_keys[0]); l++) {",
		"\t\tconst near_key_t * const e = &near_keys[l];", "",
		"\t\tif (e->section != section) {", "\t\t\tsection = e->section;", "\t\t\tnear_key_section(section);", "\t\t}",
		'\t\t(void)snprintf(name, sizeof(name), "line %u", (unsigned)e->line);',
		"\t\treplay_case(name);",
		f"\t\tfor (uint32_t q = 0; q < {NEAR_KEY_QUADS}; q++) {{", "\t\t\tnear_key_face(&faces[q], e, q);", "\t\t}",
		f"\t\tif (e->kind == {NEAR_KEY_KEY}) {{",
		f"\t\t\treplay_faces_before(faces, {NEAR_KEY_QUADS}, e->n);",
		"\t\t} else {",
		f"\t\t\tfor (uint32_t q = 0; q < {NEAR_KEY_QUADS}; q += {FACES_FRAME}) {{",
		f"\t\t\t\treplay_faces(&faces[q], {FACES_FRAME}, false, true);",
		"\t\t\t}", "\t\t}", "\t}",
		"\t/* slInitSystem's flag, function, level and distance back, for the files after this one. */",
		"\tslNearClipFlag(1);",
		"\treplay_face_function(REPLAY_POLYGON);",
		"\treplay_reset();", "}", ""]
	writer.top += out
	writer.body.append("\tnear_key_run();")


def face_groups_near_clip(spec, name):
	"""near_clip.txt (polygon.md, slNearClipFlag, #250, #386): each line a frame, the parts in the order they ran, with
	slZdspLevel and slNearClipFlag as the part says, "flag n, 40" as another program."""
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	need(re.search(r"a red quad 40 units square \(Dual_Plane, SORT_CEN, no light\)", head), where, "the quad")
	need(re.search(r"after slTranslate\(5\.0, 3\.0, z\) and slRotX\(angle\)", head), where, "the matrix")
	need(re.search(r"at level 1 and with the quad 120 units wide and 240 high", head), where, "the large quad")
	groups, before = [], None
	for k, line in enumerate(lines):
		if line.startswith("#") or not line.strip():
			continue
		at = f"records/{name}.txt:{k + 1}"
		m = need(re.fullmatch(r"(start|level (\d+)|flag (-1|0|1)(, 40)?); (plain|near) z (\d+) angle ([0-9A-F]{4}) -> (.*)", line),
			at, line)
		calls = []
		if m.group(1) != before:
			before = m.group(1)
			if m.group(1) == "start" or m.group(3) == "-1":
				calls += ["replay_reset();", "slNearClipFlag(1);"]
			elif m.group(2):
				calls.append(f"slZdspLevel({m.group(2)});")
			else:
				calls.append(f"slNearClipFlag({m.group(3)});")
		half_x, half_y = (60, 120) if m.group(3) and not m.group(4) else (QUAD_HALF, QUAD_HALF)
		words, mask = [0] * (WORDS + 1), 0
		if m.group(8) != "END":
			mm = need(re.fullmatch(r"([0-9A-F]{4})((?: -?\d+){8})", m.group(8)), at, line)
			mask = CORNERS_MASK
			words[WORD_CTRL] = int(mm.group(1), 16)
			for w, v in zip(CORNER_WORDS, mm.group(2).split()):
				words[w] = int(v) & 0xFFFF
		calls.append(f"replay_matrix_turned(near_clip_matrix, toFIXED(5.0), toFIXED(3.0), toFIXED({m.group(6)}.0),"
			f" 0x{m.group(7)});")
		groups.append({"label": f"line {k + 1}", "before": calls,
			"faces": [{"points": [(x * 0x10000, y * 0x10000, 0) for x, y in ((-half_x, -half_y), (half_x, -half_y),
				(half_x, half_y), (-half_x, half_y))], "normal": NORMAL_TOWARD_EYE,
				"sort": "SORT_CEN" + ("|UseNearClip" if m.group(5) == "near" else ""), "color": 0x801F,
				"matrix": "near_clip_matrix", "mask": mask, "words": words}],
			"order": False, "one": True, "after": [], "words": 0,
			"top": [] if groups else ["static FIXED near_clip_matrix[12];"]})
	if not groups:
		raise SpecError(f"records/{name}.txt has no case")
	# slInitSystem's flag back, for the files after this one in the same program.
	groups[-1]["after"].append("slNearClipFlag(1);")
	return groups


# depth_near.txt's lines: its head gives CMDGRDA's low 12 bits.
DEPTH_NEAR_BITS = 0x0FFF
# polygon.md's list_depth_tbl words, and lit_texture's gstb: CMDPMOD of the usual face with CL32KRGB.
DEPTH_NEAR_ATRB = 0x00E8


def face_groups_depth_near(spec, name):
	"""depth_near.txt (polygon.md, "Depth below step", #626): (groups, the faces that stop SGL's program). A line is a
	frame: its slZdspLevel and slSetDepthLimit, and a face for each z, told by its colour."""
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	level = need(re.search(r"slZdspLevel\((\d+)\), or 1 in the line that says so", head), where, "slZdspLevel").group(1)
	need(re.search(r"A flat quad 1\.0 across with UseDepth and CL32KRGB", head), where, "the quad")
	need(re.search(r"the command's CMDGRDA, its low 12 bits", head), where, "the bits given")
	groups, stops = [], 0
	for k, line in enumerate(lines):
		if line.startswith("#") or not line.strip():
			continue
		at = f"records/{name}.txt:{k + 1}"
		m = need(re.fullmatch(r"\((\d+), (\d+), (\d+)\)(?: \+ (0\.5))?(?: slZdspLevel\((\d+)\))?: (.*)", line), at, line)
		fraction = int(float(m.group(4) or 0) * 0x10000)
		faces = []
		for item in m.group(6).split(", "):
			mi = need(re.fullmatch(r"(\d+) (stops|[0-9A-F]{3})", item), at, item)
			if mi.group(2) == "stops":
				stops += 1
				continue
			words = [0] * (WORDS + 1)
			words[WORD_GRDA] = int(mi.group(2), 16)
			z = int(mi.group(1)) * 0x10000 + fraction
			faces.append({"points": [(x // 2, y // 2, z) for x, y, _z in square(0x10000, 0)], "normal": NORMAL_TOWARD_EYE,
				"sort": "SORT_CEN|UseDepth", "color": 0x8001 + len(faces), "matrix": None, "mask": 1 << WORD_GRDA, "words": words,
				"own": (DEPTH_NEAR_ATRB, 0, 0, DEPTH_NEAR_BITS, False)})
		if faces:
			groups.append({"label": f"line {k + 1}", "before": [f"slZdspLevel({m.group(5) or level});",
				f"slSetDepthLimit({m.group(1)}, {m.group(2)}, {m.group(3)});"], "faces": faces, "order": False, "one": True,
				"after": [], "words": 0})
	if not groups:
		raise SpecError(f"records/{name}.txt has no case")
	# slInitSystem's levels and near plane back, for the files after this one in the same program.
	groups[-1]["after"] += ["slSetDepthLimit(0, 10, 5);", "slZdspLevel(1);"]
	return groups, stops


def face_groups_depth_tbl(spec, name):
	lines = read_lines(spec, name)
	head = " ".join(line[1:].strip() for line in lines if line.startswith("#"))
	where = f"records/{name}.txt's head"
	limit = need(re.search(r"(slSetDepthLimit\(\d+, \d+, \d+\)) once at the start", head), where, "slSetDepthLimit").group(1)
	m = need(re.search(r"VDP1 VRAM from \(number \* 8 - (\d+)\) to \(number \* 8 \+ \(count \+ (\d+)\) \* 8 \+ (\d+)\) filled with"
		r" ([0-9A-F]{4})", head), where, "the span")
	below, extra, above, fill = int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4), 16)
	m = need(re.search(r"in case (\d+) the table's (\d+) words XORed with ([0-9A-F]{4})", head), where, "the table changed")
	changed, table_words, xor = int(m.group(1)), int(m.group(2)), int(m.group(3), 16)
	groups = []
	for number, case in scenarios(lines, name):
		if case is None:
			continue
		at = f"records/{name}.txt:{number}"
		m = need(re.fullmatch(r"\[case (\d+)\] slSetDepthTbl\(table, ([0-9A-F]{4}), (\d+)\); table pattern \d+", case[0]), at, case[0])
		index, table_number, count = int(m.group(1)), int(m.group(2), 16), int(m.group(3))
		table, after_call, after_synch, faces = [], None, None, []
		for k, line in enumerate(case[1:], 1):
			line_at = f"records/{name}.txt:{number + k}"
			mt = re.fullmatch(r"    table ((?:[0-9A-F]{4} ?)+)", line)
			if mt:
				table += [int(w, 16) for w in mt.group(1).split()]
				continue
			ma = re.fullmatch(r"    after the call: (\d+) words", line)
			if ma:
				after_call = (int(ma.group(1)), [])
				continue
			if line == "    after slSynch: the same words":
				after_synch = after_call
				continue
			if line.startswith("      ") and after_call is not None and after_synch is None:
				for pair in line.split():
					offset, word = pair.split("=")
					after_call[1].append((int(offset, 16), int(word, 16)))
				continue
			mf = re.fullmatch(r"    face L (\d+) z (\d+) tag ([0-9A-F]{4}): (.*)", line)
			if mf:
				mask, words = face_command(mf.group(4), line_at)
				points = [(x * 0x10000, y * 0x10000, int(mf.group(2)) * 0x10000) for x, y, _z in square(QUAD_HALF, 0)]
				faces.append({"points": points, "normal": NORMAL_TOWARD_EYE, "sort": "SORT_CEN|UseDepth",
					"color": int(mf.group(3), 16), "matrix": None, "mask": mask, "words": words})
				continue
			raise SpecError(f"{line_at}: can't be read: {line[:100]}")
		if len(table) != table_words or after_call is None or after_synch is None or len(after_call[1]) != after_call[0]:
			raise SpecError(f"{at}: the table, or the words after the call or after slSynch, aren't all given")
		first = table_number * 8 - below
		last = table_number * 8 + (count + extra) * 8 + above
		span_words = (last - first) // 2
		listed = ", ".join(f"{{ 0x{o:05X}, 0x{w:04X} }}" for o, w in after_call[1])
		before = (["replay_reset();", f"{limit};"] if not groups else []) + [
			f"replay_vram_fill(0x{first:05X}, 0x{last:05X}, 0x{fill:04X});",
			f"slSetDepthTbl(depth_table_{index}, 0x{table_number:04X}, {count});",
			f"replay_vram_words(0x{first:05X}, 0x{last:05X}, 0x{fill:04X}, {len(after_call[1])}, depth_words_{index});"]
		if index == changed:
			before.append(f"for (uint32_t k = 0; k < {table_words}; k++) {{ depth_table_{index}[k] ^= 0x{xor:04X}; }}")
		groups.append({"label": f"case {index}", "before": before, "faces": faces, "order": False, "one": False,
			"after": [f"replay_vram_words(0x{first:05X}, 0x{last:05X}, 0x{fill:04X}, {len(after_synch[1])}, depth_words_{index});",
				"replay_frame();"], "words": 2 * span_words,
			"top": [f"static uint16_t depth_table_{index}[{table_words}] __attribute__((aligned(16))) = {{ "
				+ ", ".join(f"0x{w:04X}" for w in table) + " };",
				f"static const uint32_t depth_words_{index}[][2] = {{ {listed} }};"]})
	if not groups:
		raise SpecError(f"records/{name}.txt has no case")
	# The starting values back for the files after this one in the same program: slSetDepthLimit's (polygon.md) and
	# the table number 0, which slSetDepthTbl with count 0 gives here without writing (polygon.c; count 0 isn't
	# measured on SGL, so this is the test's own state, not a record's).
	groups[-1]["after"] += ["slSetDepthLimit(0, 10, 5);", "slSetDepthTbl(depth_table_0, 0, 0);"]
	return groups


def face_groups(spec, name):
	"""(groups, how many runs left out) of a file of FACE_FILES."""
	if name == "list_projection":
		return face_groups_projection(spec, name), 0
	if name == "list_near_far":
		return face_groups_near_far(spec, name), 0
	if name == "list_near_levels":
		return face_groups_near_levels(spec, name), 0
	if name == "list_light_start":
		return face_groups_light_start(spec, name)
	if name == "list_light_turned":
		return face_groups_light_turned(spec, name), 0
	if name == "lit_texture":
		return face_groups_lit_texture(spec, name), 0
	if name == "depth_near":
		return face_groups_depth_near(spec, name)
	if name == "list_corners_far":
		return face_groups_corners_far(spec, name), 0
	if name == "near_clip":
		return face_groups_near_clip(spec, name), 0
	if name == "list_far_calls":
		return face_groups_far_calls(spec, name), 0
	if name == "list_least_z":
		return face_groups_least_z(spec, name), 0
	if name == "list_near_out":
		return face_groups_near_out(spec, name), 0
	return face_groups_depth_tbl(spec, name), 0


def face_chunks(groups):
	"""The disc each group goes on, by FACES_DISC faces a disc."""
	chunks, total = [], 0
	for group in groups:
		chunks.append(total // FACES_DISC)
		total += len(group["faces"])
	return chunks


def write_faces(writer, name, only_part=None):
	groups, left = face_groups(writer.spec, name)
	writer.skip(STOPPED_FACES, left)
	chunks = face_chunks(groups)
	for group, chunk in zip(groups, chunks):
		if only_part is not None and chunk != only_part:
			continue
		writer.number += 1
		label = f"[{group['label']}]"
		rows = []
		for k, face in enumerate(group["faces"]):
			words = list(face["words"])
			if face["mask"]:
				first = next(w for w in range(WORDS + 1) if face["mask"] >> w & 1)
				words[first] = writer.maybe_wrong(words[first], label)
				writer.count.words += bin(face["mask"]).count("1")
			writer.count.commands += 1
			matrix = "NULL"
			if isinstance(face["matrix"], str):
				matrix = face["matrix"]
			elif face["matrix"] is not None:
				matrix = f"matrix_{writer.number}_{k}"
				writer.top.append(f"static const FIXED {matrix}[12] = {{ " + ", ".join(str(v) for v in face["matrix"]) + " };")
			own = "NULL"
			if face.get("own"):
				own = f"&own_{writer.number}_{k}"
				atrb, gstb, texno, grda_mask, flat = face["own"]
				writer.top.append(f"static const replay_face_own_t {own[1:]} = {{ 0x{atrb:04X}, 0x{gstb:04X}, {texno},"
					f" 0x{grda_mask:04X}, {'true' if flat else 'false'} }};")
			rows.append("\t{ { " + ", ".join("{ " + ", ".join(str(v) for v in p) + " }" for p in face["points"]) + " }, { "
				+ ", ".join(str(v) for v in face["normal"]) + f" }}, {face['sort']}, 0x{face['color']:04X}, {matrix}, "
				+ f"{{ 0x{face['mask']:04X}, {{ " + ", ".join(f"0x{w:04X}" for w in words) + f" }} }}, {own} }},")
		writer.top += group.get("top", [])
		writer.top += [f"static const replay_face_t faces_{writer.number}[] = {{"] + rows + ["};", ""]
		if group["one"]:
			writer.count.values += len(group["faces"])
		writer.count.cases += 1
		writer.count.ends += 1
		writer.count.words += group["words"]
		code = [f"static void case{writer.number}(void)", "{", f'\treplay_case("{label}");']
		code += [f"\t{c}" for c in group["before"]]
		code.append(f"\treplay_faces(faces_{writer.number}, {len(group['faces'])}, {'true' if group['order'] else 'false'},"
			f" {'true' if group['one'] else 'false'});")
		code += [f"\t{c}" for c in group["after"]]
		code += ["}", ""]
		writer.top += code
		writer.body.append(f"\tcase{writer.number}();")


def write_run(writer, name, only_part=None):
	"""One run of a file (or of one part of list_limits.txt)."""
	writer.file = name
	writer.starts = {(name, line) for line in program_starts(program_parts(writer.spec, name))}
	if name in FACE_FILES:
		writer.open_run(name if only_part is None else f"{name}:{only_part}")
		write_faces(writer, name, only_part)
		if writer.count.cases == 0:
			raise SpecError(f"records/{name}.txt has no case")
		writer.close_run()
		return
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
	elif name == "list_dirs":
		write_dirs(writer, name)
	elif name == "list_near_key":
		write_near_key(writer, name)
	elif name == "list_corners_turned":
		write_corners_turned(writer, name)
	elif name == "list_turned_limits":
		write_turned_limits(writer, name)
	elif name == "list_corners_quads":
		write_corners_quads(writer, name)
	elif name in ("list_turns", "list_sines"):
		write_turns(writer, name)
	else:
		state = {}
		history = program_history(writer.spec, name, program_parts(writer.spec, name))
		for number, scenario in scenarios(read_lines(writer.spec, name), name):
			if scenario is None:
				continue
			for other, at, lines in history.get(number, ()):
				write_scenario(writer, other, at, lines, {}, history=True)
			write_scenario(writer, name, number, scenario, state)
		if name == "list_models":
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
		f"TEXTURE replay_textures[{TEXTURES_MAX}] __attribute__((aligned(4)));",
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
	"""Every list_*.txt of the records is replayed or in NOT_REPLAYED, and their "# program" lines hold (#548)."""
	records = Path(spec) / "sgl" / "records"
	names = sorted(p.stem for p in records.glob("list_*.txt"))
	for name in FILES + tuple(NOT_REPLAYED):
		if not (records / f"{name}.txt").exists():
			raise SpecError(f"records/{name}.txt is missing")
	for name in names:
		if name not in FILES and name not in NOT_REPLAYED:
			raise SpecError(f"records/{name}.txt: nothing replays it")
	# After the files: with one missing, what the others say of it is wrong too.
	wrong = spec_check.programs(records)[1]
	if wrong:
		raise SpecError(f"the records' programs: {wrong[0]}")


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
	includes = [x for path in (PROJECT, folder, libsgl, libsgl / "include", Path(args.janus_vdp), Path(args.mic3d),
		Path(args.layer2d))
		for x in ("-I", str(path))]
	includes += [*host_gamemath.flags(), "-I", str(LIBLAYER2D)]
	gamemath, log = host_gamemath.objects(args.cc, folder)
	if gamemath is None:
		print("FAIL gamemath doesn't build on the PC:\n" + log)
		return 1
	gamemath += host_gamemath.libraries()
	cmd = [args.cc, "-std=c11", "-O1", "-DSGL_HOST_TEST", *(["-DSGL_LIST_NO_SLAVE"] if args.no_slave else []),
		"-Wall", "-Wno-int-to-pointer-cast",
		"-o", str(exe), *includes, str(cases),
		str(PROJECT / "replay.c"), str(PROJECT / "work.c"),
		*[str(libsgl / f"{name}.c") for name in ("list", "sprite", "polygon", "perspective", "math")],
		*layer2d_host_sources(args), *mic3d_host_sources(args), SPRITE_TURN_SOURCE, *gamemath]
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
	if not args.wrong:
		bad += run_negative_pc(args, folder, libsgl, includes, gamemath)
	return bad


def layer2d_host_sources(args):
	"""draw_list_work.c and the PC's bus in draw_list_work_bus.c's place (#579); sprite_command.c, sprite.c's words
	(#587)."""
	return [str(Path(args.layer2d) / "draw_list_work.c"), str(PROJECT / "draw_list_work_host.c"),
		str(Path(args.layer2d) / "sprite_command.c")]


def mic3d_host_sources(args):
	"""libmic3d's model_draw.c, which draws polygon.c's models (#586): plain C over gamemath."""
	return [str(Path(args.mic3d) / "model_draw.c")]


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
	programs = [(name.removeprefix("list_"), USUAL, [(name, None)]) for name in FILES
		if name != "list_limits" and name not in FACE_FILES]
	# FACE_FILES on discs of FACES_DISC faces each, their tables being too big for one.
	for name in FACE_FILES:
		parts = max(face_chunks(face_groups(args.spec, name)[0])) + 1
		programs += [(f"{name.removeprefix('list_')}_{k}", USUAL, [(name, k)]) for k in range(parts)]
	programs += [(f"limits_{part}", sizes, [("list_limits", part)]) for part, sizes, _f in limit_parts(args.spec)]
	writers = {}
	for name, _sizes, runs in programs:
		writer = writers[name] = new_writer(args)
		for file, part in runs:
			write_run(writer, file, part)
		(cases / f"cases_{name}.c").write_text(program(writer), encoding="utf-8", newline="\n")
	(cases / "programs.cmake").write_text("set(SGL_LIST_PROGRAMS\n" + "".join(
		f"\t{name}:{s['polygons']}:{s['vertices']}:{s['sort']}:{s['sprite']}\n" for name, s, _r in programs)
		+ ")\nset(SGL_LIST_NEGATIVE\n" + "".join(f"\t{r[0]}:0x{r[1]:04X}:{r[2]}\n" for r in NEGATIVE_RUNS) + ")\n",
		encoding="utf-8", newline="\n")

	entries = read_cache(Path(args.reference).resolve() / "CMakeCache.txt")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	configure = [cmake, "-S", str(PROJECT), "-B", str(folder / "build"), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={Path(entries['CMAKE_HOME_DIRECTORY']).as_posix()}",
		f"-DSGL_LIST_CASES={cases.as_posix()}", "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	# The reference tree's Janus, built once per tree, unless these options change it (#622).
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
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
	bad += run_late(run, folder)
	bad += run_negative_native(args, run, folder)
	return bad


# The frames with a negative frame count (#505, sgl_list/negative.c): system.md's run of "Frames with a negative
# frame count" made again, on the PC and on the native, in each mode it measured with -1, with -2, and with the frame
# count 1, whose answer is known (no clearing command). (name, slInitSystem's first argument as system.c's SGL_TV_*
# give it, its third, the display's size the mode gives, system.md's name of the mode.)
NEGATIVE_RUNS = (
	("224_m1", 0x0000, -1, 320, 224, "TV_320x224"),
	("224_m2", 0x0000, -2, 320, 224, "TV_320x224"),
	("240_m1", 0x0001, -1, 320, 240, "TV_320x240"),
	("256_m1", 0x0002, -1, 320, 256, "TV_320x256"),
	("704_m1", 0x001D, -1, 704, 480, "TV_704x480"),
	("224_p1", 0x0000, 1, 320, 224, "TV_320x224"),
)
# The native's controls (CMakeLists.txt makes each from a copy of list.c), run as 224_m1 and each of which must fail.
NEGATIVE_CONTROLS = ("none", "size", "word16")
# The words negative.c gives each command (its SPRITE_COLOR): the frame's number above, the command's below.
NEGATIVE_COLOR = lambda frame, k: ((frame + 1) << 8) | (k + 1)  # noqa: E731
ORDINALS = {"first": 1, "second": 2, "third": 3, "fourth": 4, "fifth": 5, "sixth": 6, "seventh": 7, "eighth": 8,
	"ninth": 9, "tenth": 10, "eleventh": 11, "twelfth": 12, "thirteenth": 13, "fourteenth": 14, "fifteenth": 15,
	"sixteenth": 16}


def negative_rule(spec):
	"""system.md's "Frames with a negative frame count" (#505): what sgl_list.py compares, read from its sentences."""
	path = Path(spec) / "sgl" / "system.md"
	if not path.exists():
		raise SpecError("system.md is missing")
	text = " ".join(path.read_text(encoding="utf-8").split())
	where = "system.md's \"Frames with a negative frame count\""
	hexw = r"([0-9A-F]{4})"
	m = need(re.search(r"With slInitSystem's third argument -1 \(fm1\) or -2, in (TV_\w+), (TV_\w+) and (TV_\w+), every"
		r" frame's list starts with a command of SGL's own in table 3, and the frame's commands go one table later:"
		r" from table 4 on", text), where, "the modes with the command")
	rule = {"with": set(m.groups())}
	m = need(re.search(r"With (TV_\w+) and -1 there is no such command: its frames' tables are those of the frame count"
		r" 1", text), where, "the mode without it")
	rule["without"] = m.group(1)
	words = []
	for name in ("CMDCTRL", "CMDLINK", "CMDPMOD", "CMDCOLR", "CMDSRCA", "CMDSIZE"):
		words.append(int(need(re.search(rf"- {name} {hexw}[:.]", text), where, name).group(1), 16))
	rule["words"] = words
	m = need(re.search(rf"- CMDXA and CMDYA: the zoom point at minus table 2's local coordinates, the screen's top left:"
		rf" {hexw} and {hexw} with TV_320x224's \d+ and \d+, {hexw} and {hexw} in TV_320x240, {hexw} and {hexw} in"
		rf" TV_320x256, and {hexw} and {hexw} in each after (slWindow\([^)]*\))", text), where, "CMDXA and CMDYA")
	v = [int(x, 16) for x in m.groups()[:8]]
	rule["corner"] = {"TV_320x224": v[0:2], "TV_320x240": v[2:4], "TV_320x256": v[4:6], "window": v[6:8]}
	rule["window"] = m.group(9)
	m = need(re.search(rf"- CMDXB and CMDYB: the display width, table 0's CMDXC and CMDYC: {hexw} and {hexw} in"
		rf" TV_320x224, {hexw} and {hexw} in TV_320x240, {hexw} and {hexw} in TV_320x256, the same after the"
		r" slWindow", text), where, "CMDXB and CMDYB")
	v = [int(x, 16) for x in m.groups()]
	rule["size"] = {"TV_320x224": v[0:2], "TV_320x240": v[2:4], "TV_320x256": v[4:6]}
	need(re.search(r"- CMDXC to CMDGRDA \(0x74-0x7D, 10 bytes\): the VDP1 doesn't read them for this command", text),
		where, "the words not compared")
	need(re.search(r"- The 16th word \(\+1E\) isn't written: it keeps what was there\.", text), where, "the 16th word")
	m = need(re.search(r"VDP1 VRAM's first 0x400 bytes and its last 0x100 are filled with ([0-9A-F]{4}) in one run",
		text), where, "the pattern")
	rule["fill"] = int(m.group(1), 16)
	m = need(re.search(r"the frames drawing ((?:\d+, )+\d+ and \d+) slSetSprite commands \(z (\d+), each its own color\),"
		r" with (slWindow\([^)]*\)) at the head of the (\w+)\.", text), where, "the frames")
	rule["sprites"] = [int(c) for c in re.findall(r"\d+", m.group(1))]
	if m.group(3) != rule["window"] or m.group(4) not in ORDINALS:
		raise SpecError(f"{where}: can't be read: the frame with {m.group(3)}")
	rule["window_frame"] = ORDINALS[m.group(4)] - 1
	return rule


def check_negative(text, run, rule):
	"""What negative.c printed against system.md's rule (negative_rule): ([problems], tables, words compared)."""
	name, _tv, frames_count, _w, _h, mode = run
	if frames_count < 0 and mode in rule["with"]:
		clears = True
	elif mode == rule["without"] and frames_count == -1 or frames_count > 0:
		clears = False
	else:
		raise SpecError(f"negative {name}: system.md doesn't say whether {mode} with {frames_count} has the command")
	rows = {}
	fill = None
	for line in text.splitlines():
		parts = line.split()
		if parts[:2] == ["NEG", "fill"]:
			fill = int(parts[2], 16)
		elif parts[:1] == ["NEG"] and len(parts) > 1:
			rows[int(parts[1])] = [[int(t[k:k + 4], 16) for k in range(0, 64, 4)] for t in parts[2:]]
	count = len(rule["sprites"])
	if sorted(rows) != list(range(count)) or "done" not in text.split():
		return [f"the program printed {len(rows)} frames of {count}" + ("" if "done" in text.split() else ", and no done")], 0, 0
	if fill != rule["fill"]:
		return [f"the program filled VDP1 VRAM with {fill}, where system.md's run used {rule['fill']:04X}"], 0, 0
	problems, tables, words = [], 0, 0

	def compare(frame, table, got, expected):
		nonlocal words
		for k, want in expected.items():
			words += 1
			if got[k] != want:
				problems.append(f"frame {frame}: table {table} word {k} is {got[k]:04X} where system.md gives {want:04X}")

	for frame in range(count):
		window = frame >= rule["window_frame"]
		expected = []		# {word: value} for each table from 3 to END
		if clears:
			xa, ya = rule["corner"]["window" if window else mode]
			xb, yb = rule["size"][mode]
			expected.append({**dict(enumerate(rule["words"] + [xa, ya, xb, yb])), WORD_LAST: fill})
		for k in range(rule["sprites"][frame]):
			expected.append({0: 0, 3: NEGATIVE_COLOR(frame, k), WORD_LAST: fill})
		expected.append({0: CTRL_END, WORD_LAST: fill})
		got = rows[frame]
		if len(got) != len(expected):
			problems.append(f"frame {frame}: END in table {TABLE_FIRST + len(got) - 1}, where system.md's rule puts it"
				f" in table {TABLE_FIRST + len(expected) - 1}")
		for k, (table_got, table_expected) in enumerate(zip(got, expected)):
			tables += 1
			compare(frame, TABLE_FIRST + k, table_got, table_expected)
	return problems, tables, words


def print_negative(name, problems, tables, words, passes, errors):
	"""One line for a run of negative.c, or a control's: 1 if it went wrong."""
	if passes:
		for problem in problems[:errors]:
			print(f"DIFF negative {name} {problem}")
		print(f"{'FAIL negative:' if problems else 'ok   negative'} {name}: {tables} tables, {words} words, "
			f"{len(problems)} differences")
		return int(bool(problems))
	print(f"{'ok  ' if problems else 'FAIL'} control negative {name}: " + (problems[0] if problems else "nothing differs"))
	return int(not problems)


def run_negative_pc(args, folder, libsgl, includes, gamemath):
	"""negative.c built on the PC for each of NEGATIVE_RUNS."""
	rule = negative_rule(args.spec)
	bad = 0
	for run in NEGATIVE_RUNS:
		name, tv, frames, width, height, _mode = run
		exe = folder / (f"negative_{name}.exe" if os.name == "nt" else f"negative_{name}")
		cmd = [args.cc, "-std=c11", "-O1", "-DSGL_HOST_TEST", *(["-DSGL_LIST_NO_SLAVE"] if args.no_slave else []),
			f"-DTEST_TV=0x{tv:04X}", f"-DTEST_FRAME_COUNT={frames}",
			f"-DTEST_WIDTH={width}", f"-DTEST_HEIGHT={height}", "-Wall", "-Wno-int-to-pointer-cast", "-o", str(exe),
			*includes, str(PROJECT / "negative.c"), str(PROJECT / "work.c"),
			*[str(libsgl / f"{n}.c") for n in ("list", "sprite", "polygon", "perspective", "math")],
			*layer2d_host_sources(args), *mic3d_host_sources(args), SPRITE_TURN_SOURCE, *gamemath]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(f"FAIL negative: {name} doesn't build:\n" + (r.stdout + r.stderr)[-4000:])
			bad += 1
			continue
		r = subprocess.run([str(exe)], capture_output=True, text=True)
		problems, tables, words = check_negative(r.stdout, run, rule)
		if r.returncode:
			problems.append(f"the program ended with code {r.returncode}")
		bad += print_negative(name, problems, tables, words, True, args.errors)
	return bad


def run_negative_native(args, run, folder):
	"""negative.c's discs on the native, and its controls, which must fail."""
	from sci_out import parse_sci_out

	rule = negative_rule(args.spec)
	first = NEGATIVE_RUNS[0]
	discs = [(r[0], r, True) for r in NEGATIVE_RUNS] + [(c, first, False) for c in NEGATIVE_CONTROLS]
	bad = 0
	for name, negative_run, passes in discs:
		out = folder / f"sci-negative-{name}.txt"
		r = subprocess.run([str(run.path), str(folder / "build" / f"sgl_list_negative_{name}.cue"), str(SAFETY_FRAMES),
			run.bios, "--sci-out", str(out)], capture_output=True, text=True)
		if r.returncode or not out.is_file():
			print(f"FAIL negative: {name}: the emulator ended with code {r.returncode}\n{r.stderr[-1000:]}")
			bad += 1
			continue
		text = bytes(byte for (_f, cpu, _c, byte) in parse_sci_out(out) if cpu == "master").decode("ascii", "replace")
		problems, tables, words = check_negative(text, negative_run, rule)
		bad += print_negative(name, problems, tables, words, passes, args.errors)
	return bad


# The late frame (#510, sgl_list/late.c): spec/sgl/system.md's run of "A slSynch that returns at once", on the native.
LATE_FRAMES = 40
LATE = (10, 25)			# late.c's TEST_LATE_FIRST and TEST_LATE_SECOND
LATE_SYNCH_CONST = 2
# The spec's run: the late frame's slSynch and the next returned at once, leaving SynchCount at -1 and then 1, and
# the slSynch after them waited one V-blank-in.
LATE_COUNTS = (-1, 1)
LATE_WAITED = 1
CTRL_END = 0x8000
# late.c's discs, and whether each must pass: the controls send the list where slSynch returns at once, for the
# next V-blank-out (sent) or into VDP1 VRAM at once (now).
LATE_DISCS = (("late", True), ("late_sent", False), ("late_now", False))


def check_late(text):
	"""What late.c printed against system.md: [problems]."""
	rows = {}
	for line in text.splitlines():
		m = re.fullmatch(r"LATE (\d+) (-?\d+) (-?\d+) (\d+) ([0-9A-F]{4}) ([0-9A-F]{4}) ([0-9A-F]{4})", line.strip())
		if m:
			frame, before, after, ins = (int(v) for v in m.groups()[:4])
			rows[frame] = (before, after, ins) + tuple(int(v, 16) for v in m.groups()[4:])
	if sorted(rows) != list(range(LATE_FRAMES)) or "done" not in text.split():
		return [f"the program printed {len(rows)} frames of {LATE_FRAMES}" + ("" if "done" in text.split() else ", and no done")]
	problems = []
	sent = None		# the color of the last frame whose slSynch waited, the list in VRAM
	for frame in range(LATE_FRAMES):
		before, after, ins, color_before, color_after, end = rows[frame]
		at_once = before < 0
		# slSynch (system.md, SynchCount): below 0 it returns at once leaving c + SynchConst, else waits and leaves
		# SynchConst - 1.
		if at_once and (ins != 0 or after != before + LATE_SYNCH_CONST):
			problems.append(f"frame {frame}: slSynch with SynchCount {before} took {ins} V-blank-ins and left {after}")
		if not at_once and (ins == 0 or after != LATE_SYNCH_CONST - 1):
			problems.append(f"frame {frame}: slSynch with SynchCount {before} took {ins} V-blank-ins and left {after}")
		# Only a slSynch that waits gets its list to VRAM, and the lists made since the last one sent are never there.
		if sent is not None and color_before != sent:
			problems.append(f"frame {frame}: before slSynch table 3 has color {color_before:04X}, where the last list sent was {sent:04X}")
		if not at_once:
			sent = frame
		if sent is not None and color_after != sent:
			problems.append(f"frame {frame}: after slSynch table 3 has color {color_after:04X}, where {sent:04X} is the last list sent")
		if end != CTRL_END:
			problems.append(f"frame {frame}: table 4's CMDCTRL is {end:04X}, not END")
		late_part = [k for late in LATE for k in (late, late + 1, late + 2) if k == frame]
		if not late_part and at_once:
			problems.append(f"frame {frame}: slSynch returned at once, where only the late frames are late")
	for late in LATE:
		# The spec's run, as it gives it.
		counts = (rows[late][1], rows[late + 1][1])
		if counts != LATE_COUNTS or rows[late][2] or rows[late + 1][2]:
			problems.append(f"frames {late} and {late + 1}: slSynch left {counts[0]} and {counts[1]} after "
				f"{rows[late][2]} and {rows[late + 1][2]} V-blank-ins, where the spec's run returned at once leaving -1 and 1")
		if rows[late + 2][2] != LATE_WAITED:
			problems.append(f"frame {late + 2}: slSynch waited {rows[late + 2][2]} V-blank-ins, where the spec's run waited one")
		if (rows[late][4], rows[late + 1][4], rows[late + 2][4]) != (late - 1, late - 1, late + 2):
			problems.append(f"frames {late} to {late + 2}: table 3 after each slSynch has colors "
				f"{rows[late][4]:04X} {rows[late + 1][4]:04X} {rows[late + 2][4]:04X}, where the spec's run had "
				f"{late - 1:04X} {late - 1:04X} {late + 2:04X}")
	return problems


def run_late(run, folder):
	"""late.c's disc and its two controls on the native: the disc must pass and each control fail."""
	from sci_out import parse_sci_out

	bad = 0
	for name, passes in LATE_DISCS:
		out = folder / f"sci-{name}.txt"
		r = subprocess.run([str(run.path), str(folder / "build" / f"sgl_list_{name}.cue"), str(SAFETY_FRAMES), run.bios,
			"--sci-out", str(out)], capture_output=True, text=True)
		if r.returncode or not out.is_file():
			print(f"FAIL {name}: the emulator ended with code {r.returncode}\n{r.stderr[-1000:]}")
			bad += 1
			continue
		text = bytes(byte for (_f, cpu, _c, byte) in parse_sci_out(out) if cpu == "master").decode("ascii", "replace")
		problems = check_late(text)
		if passes:
			for problem in problems:
				print(f"DIFF {name} {problem}")
			print(f"{'FAIL' if problems else 'ok  '} {name}: {LATE_FRAMES} frames, the late ones {LATE[0]} and {LATE[1]}, "
				f"{len(problems)} differences")
			bad += bool(problems)
		else:
			print(f"{'ok  ' if problems else 'FAIL'} control {name}: " + (problems[0] if problems else "nothing differs"))
			bad += not problems
	return bad


# model_draw.c's texts two of the controls change.
LIT_COLOR = "\t\t\t\t\t\tcolor = light_level_color((uint16_t)color, level);\n"
LIT_GREY_BIT = "\t\t\t\t\t\tpmod |= MODEL_PMOD_GOURAUD;\n\t\t\t\t\t\tgrda = view->light_tables"
CUE_BIT = "\t\t\t\t\tpmod |= MODEL_PMOD_GOURAUD;\n\t\t\t\t\tgrda = _cue_grda("
LIT_BRANCH = "\t\t\t\t\tif ((options & layout->texture) == 0) {\n"
BRING = "if (model_points_place(&model, &view) && kept->perspective && _sgl_bring) {"

# A rule broken in the code, in one place each: (the rule, the file, the text, what it becomes, the run that must
# report it first among the ones that do).
BROKEN = (
	# "layer2d/..." is a file of liblayer2d's: libsgl's list is its draw_list_work since #579.
	("equal keys in call order, the models'", "layer2d/draw_list_work.c",
		"\tif (s->first == _ENTRY_NONE) {\n\t\ts->first = record->first;\n",
		"\tif (s->first != _ENTRY_NONE) {\n\t\t*_entry_link(record->last) = s->first;\n\t\ts->first = record->first;\n"
		"\t\treturn;\n\t}\n\tif (s->first == _ENTRY_NONE) {\n\t\ts->first = record->first;\n", "list_sort"),
	("equal keys in call order, the sprites'", "layer2d/draw_list_work.c",
		"\t*_entry_link(number) = _ENTRY_NONE;\n\tif (s->first == _ENTRY_NONE) {",
		"\t*_entry_link(number) = s->first;\n\ts->last = (s->first == _ENTRY_NONE) ? (int16_t)number : s->last;\n"
		"\ts->first = (int16_t)number;\n\treturn;\n\tif (s->first == _ENTRY_NONE) {",
		"list_sort"),
	("the greatest key first", "layer2d/draw_list_work.c",
		"for (uint32_t k = _SORT_BUCKETS; k > 0; k--) {\n\t\tconst int16_t head =",
		"for (uint32_t j = _SORT_BUCKETS, k = 1; j > 0; j--, k++) {\n\t\tconst int16_t head =", "list_sort"),
	("the key less the near plane", "layer2d/draw_list_work.c", "(uint16_t)((uint32_t)(z - near) >> _FIXED_SHIFT)",
		"(uint16_t)((uint32_t)z >> _FIXED_SHIFT)", "list_depth"),
	("z greater than the near plane", "layer2d/draw_list_work.c", "if ((z <= near) ||", "if ((z < near) ||", "list_z"),
	("slWindow's depth", "layer2d/draw_list_work.c", "(near + ((int64_t)far << _FIXED_SHIFT))",
		"((int64_t)far << _FIXED_SHIFT)", "list_z"),
	("the limit across", "sprite.c", "#define SGL_LIMIT_X\t320", "#define SGL_LIMIT_X\t321", "list_z"),
	("slDispSpriteHV's x by its whole part", "sprite.c", "sprite_command_inside(&limits, whole_x, pos[SGL_POS_Y])",
		"sprite_command_inside(&limits, pos[SGL_POS_X], pos[SGL_POS_Y])", "list_z"),
	("the corner inside the window", "janus/vdp1/corners.h", "(x <= right) && (y >= top)", "(x < right) && (y >= top)",
		"list_corners"),
	("CMDCTRL turned over across", "janus/vdp1/corners.h", "table[VDP1_CORNERS_CTRL_WORD] ^= VDP1_CORNERS_DIR_ACROSS;", "",
		"list_corners"),
	("CMDCTRL turned over down", "janus/vdp1/corners.h", "table[VDP1_CORNERS_CTRL_WORD] ^= VDP1_CORNERS_DIR_DOWN;", "",
		"list_corners"),
	("the four outside: -v - 1 below 0", "list.c", "return (v >= 0) ? v : (-v - 1);", "return (v >= 0) ? v : -v;",
		"list_corners_out"),
	("the four outside: the earliest on a tie", "list.c", "if (weight < least) {", "if (weight <= least) {",
		"list_corners_out"),
	("the four outside: A by its signs", "list.c",
		"if ((vdp1_corners_x(command, VDP1_CORNERS_A) < 0) != (vdp1_corners_y(command, VDP1_CORNERS_A) < 0)) {",
		"if (false) {", "list_corners_out"),
	# #513's records (#526, sprite.md): slDispSpriteHV with an angle takes the sprites' rule after the zoom point's
	# turn, slPutPolygon the polygons' rule; each broken as sprite.md's controls were.
	("the turned four outside: -v - 1 below 0", "list.c", "return (v >= 0) ? v : (-v - 1);", "return (v >= 0) ? v : -v;",
		"list_corners_turned"),
	("the turned four outside: the earliest on a tie", "list.c", "if (weight < least) {", "if (weight <= least) {",
		"list_corners_turned"),
	# Since #587 liblayer2d's sprite_command starts the command on the zoom point's side: the control starts it at A
	# and turns it after the rule.
	("the turned four outside: after the zoom point's turn", "sprite.c",
		"\t    SPRITE_COMMAND_START_ZOOM_SIDE);\n\t_sgl_list_corners_turn(command, window, false);\n",
		"\t    SPRITE_COMMAND_START_A);\n\t_sgl_list_corners_turn(command, window, false);\n"
		"\tsprite_command_zoom_start(command, code);\n",
		"list_corners_turned"),
	# #539's record (sprite.md 0.5.3, #819): a turned corner is compared with its fraction, at all four limits and both
	# ends in; broken as sprite.md's copies were.
	("a turned corner by its whole part", "layer2d/sprite_command.c",
		"if (!sprite_command_inside(limits, corners[k].x, corners[k].y)) {",
		"if (!sprite_command_inside(limits, corners[k].x >> SPRITE_TURN_FINE_SHIFT << SPRITE_TURN_FINE_SHIFT,"
		" corners[k].y >> SPRITE_TURN_FINE_SHIFT << SPRITE_TURN_FINE_SHIFT)) {", "list_turned_limits"),
	("the left limit's end in", "layer2d/sprite_command.h", "return (x >= first_x *", "return (x > first_x *",
		"list_turned_limits"),
	("the right limit's end in", "layer2d/sprite_command.h", "&& (x <= last_x *", "&& (x < last_x *",
		"list_turned_limits"),
	("the top limit's end in", "layer2d/sprite_command.h", "&& (y >= first_y *", "&& (y > first_y *",
		"list_turned_limits"),
	("the bottom limit's end in", "layer2d/sprite_command.h", "&& (y <= last_y *", "&& (y < last_y *",
		"list_turned_limits"),
	("the quads' four outside: -v - 1 below 0", "list.c", "return (v >= 0) ? v : (-v - 1);", "return (v >= 0) ? v : -v;",
		"list_corners_quads"),
	("the quads' four outside: the earliest on a tie", "list.c", "if (weight < smallest) {", "if (weight <= smallest) {",
		"list_corners_quads"),
	("the quads' four outside: A compared too", "list.c",
		"for (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT; k++) {",
		"for (uint32_t k = VDP1_CORNERS_B; k < VDP1_CORNERS_COUNT; k++) {", "list_corners_quads"),
	("the quads' four outside: the polygons' rule, not the sprites'", "list.c",
		"vdp1_corners_start_at(command, polygon ? _sgl_corner_outside_polygon(command) : _sgl_corner_outside_sprite(command));",
		"vdp1_corners_start_at(command, _sgl_corner_outside_sprite(command));", "list_corners_quads"),
	("the first corner inside", "list.c", ".corners = DRAW_LIST_WORK_CORNERS_FIRST_INSIDE,",
		".corners = DRAW_LIST_WORK_CORNERS_AS_GIVEN,", "list_corners"),
	# A sprite's words are liblayer2d's sprite_command since #587, its scaled size and slSetSprite's table among them.
	("a scaled size less 1", "layer2d/sprite_command.c", "(uint16_t)(dots - 1) : 0", "(uint16_t)dots : 0",
		"list_sprites"),
	("slSetSprite's own LINK", "layer2d/sprite_command.c", "\t\tcommand[w] = table[w];",
		"\t\tcommand[w] = (w == SPRITE_COMMAND_LINK_WORD) ? command[w] : table[w];", "list_sprites"),
	# Angle 0's SGL exceptions over sprite_command_scaled_set (#587): its command dir's XOR 3, and the codes that aren't
	# a zoom point but 0 kept.
	("SGL's exception, angle 0's command dir's XOR 3", "sprite.c",
		"\tcommand[SGL_CMD_CTRL] ^= (uint16_t)(((attr->dir & SGL_HV_COMM_MASK) ^ SGL_HV_SCALED) ^ SPRITE_COMMAND_COMM_SCALED);\n",
		"", "list_sprites"),
	("SGL's exception, angle 0's codes that aren't a zoom point kept", "sprite.c",
		"if ((code != 0) && !sprite_command_zoom_point_valid(code)) {",
		"if (code > SPRITE_COMMAND_ZOOM_CODE_MASK) {", "list_sprites"),
	# The 16th word (#509, sprite.md): written 0 as #386 item 14 read it. No record fails it, as their VRAM held 0
	# there: write_vram's mark does.
	("the 16th word not written", "list.c", ".sent_words = SGL_SENT_WORDS,", ".sent_words = SGL_CMD_WORDS,", "list_sprites"),
	# The clearing command with a negative frame count (#505, system.md): none at all, its size the width and height
	# (not less 1), and one in TV_704x480 too, each failing negative.c's runs.
	("the clearing command", "list.c",
		".clear = (_sgl_system.frames < 0) ? DRAW_LIST_WORK_CLEAR_EACH_FRAME : DRAW_LIST_WORK_CLEAR_NONE,",
		".clear = DRAW_LIST_WORK_CLEAR_NONE,", "negative"),
	("the clearing command's size less 1", "layer2d/draw_list_work.c", "words->words[_WORD_XB] = (uint16_t)(width - 1);",
		"words->words[_WORD_XB] = (uint16_t)width;", "negative"),
	("no clearing command in TV_704x480", "list.c", ".clear_skip_count = SGL_CLEAR_SKIP_COUNT,",
		".clear_skip_count = 0,", "negative"),
	("a second window's tables", "layer2d/draw_list_work.c", "\t\t\t\t_window_tables_add(&work->slots[slot]);", "\t\t\t\t;",
		"list_frames"),
	("the first window holds", "list.c", "_sgl_list.first_window = _sgl_list.windows[0];",
		"_sgl_list.first_window = _sgl_list.windows[0] = _sgl_list.windows[draw_list_work_window_get()];", "list_frames"),
	("nothing written past END", "layer2d/draw_list_work.c",
		"draw_list_work_words_write(_work.first_table + _work.transfers, _work.work->end);",
		"draw_list_work_words_write(_work.first_table + _work.transfers, _work.work->end);\n"
		"\t_draw_list_work_bus_write16(DRAW_LIST_WORK_VDP1_VRAM + (_work.first_table + _work.transfers + 1) * "
		"DRAW_LIST_WORK_TABLE_BYTES + 3 * sizeof(uint16_t), 0);", "list_frames"),
	("MaxPolygons", "layer2d/draw_list_work.c", "return count <= (_work.work->command_limit - _work.commands);",
		"return count <= (_work.work->command_limit + 1 - _work.commands);", "list_limits:polygons"),
	("MaxVertices", "layer2d/draw_list_work.c", "!(points <= (work->point_limit - _work.points))",
		"!(points < (work->point_limit - _work.points))", "list_limits:vertices"),
	# #386's items 10, 12, 14 and 16 (sprite.md, polygon.md): each broken in one place.
	("slDispPolygon's second argument", "polygon.c", "attributes != SGL_DISP_FIRST_ATTR", "false", "list_models"),
	("the words a command doesn't write kept", "layer2d/draw_list_work.c",
		"\tcommand[DRAW_LIST_WORK_KEY_WORD] = key;\n\n\treturn command;",
		"\tfor (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {\n\t\tcommand[w] = 0;\n\t}\n"
		"\tcommand[DRAW_LIST_WORK_KEY_WORD] = key;\n\n\treturn command;", "list_frames"),
	("the halves alternating", "layer2d/draw_list_work.c", "\tif (++_work.half >= work->halves) {",
		"\tif (++_work.half >= 1) {", "list_sprites"),
	("slPutPolygon's faces from the half's start", "layer2d/draw_list_work.c",
		"\tconst uint32_t first = _draw_list_work_shared.from_first;",
		"\tstatic uint32_t frames;\n"
		"\tconst uint32_t first = _draw_list_work_shared.from_first + ((part->place == 0) ? (++frames % 5) : 0);",
		"list_sprites"),
	# Both direction bits set miss 32 of list_dirs.txt's 128 calls (sprite.md, #386 item 16, #549).
	# #1056: what polygon.md's three statements of it rest on, each broken on its record.
	("the least z in a face's key and side", "mic3d/model_draw.c",
		("		if (z < least_z) {\n			z = least_z;\n		}\n		cpu_divu_fix16_set(distance, z);",
		"		point->view.z = z;\n"),
		("		const fix16_t own_z = z;\n\n		if (z < least_z) {\n			z = least_z;\n		}\n		cpu_divu_fix16_set(distance, z);",
		"		point->view.z = own_z;\n"), "list_near_key"),
	("slNearClipFlag(0) keeping far points where they are", "polygon.c", "_sgl_bring = (flag != 0);",
		"_sgl_bring = true; (void)flag;", "list_far_calls"),
	("the third part of a far point's division kept even", "polygon.c", "		x >>= 2;\n		y >>= 2;\n",
		"		x >>= 1;\n		y >>= 1;\n", "list_far_calls"),
	("a quarter of the near plane as the least z", "polygon.c", "#define SGL_LEAST_Z_SHIFT	2",
		"#define SGL_LEAST_Z_SHIFT	1", "list_least_z"),
	("a corner past the VDP1's range with UseNearClip", "polygon.c", "&_sgl_corner_range : NULL", "NULL : NULL",
		"list_near_out"),
	("the VDP1's range ending at 1023", "polygon.c", "#define SGL_CORNER_MAX		1023", "#define SGL_CORNER_MAX		1024",
		"list_near_out"),
	("dir's direction bits turned over, not set", "janus/vdp1/corners.h",
		("table[VDP1_CORNERS_CTRL_WORD] ^= VDP1_CORNERS_DIR_ACROSS;", "table[VDP1_CORNERS_CTRL_WORD] ^= VDP1_CORNERS_DIR_DOWN;"),
		("table[VDP1_CORNERS_CTRL_WORD] |= VDP1_CORNERS_DIR_ACROSS;", "table[VDP1_CORNERS_CTRL_WORD] |= VDP1_CORNERS_DIR_DOWN;"),
		"list_dirs"),
	("SortListSize", "layer2d/draw_list_work.c",
		"(count < limit); count++", "(count <= limit); count++", "list_limits:sort_list"),
	# polygon.c's rules are libmic3d's model_draw since #586: each broken in its model_draw.c or mic3d/model_draw.h.
	# The broken projection divides by view.z, which is 0 at some points: there it keeps the right value, since a
	# division by 0 is undefined in C and its outcome was the compiler's (MinGW gcc went on to list_models' DIFF, Apple
	# clang 14's program took SIGFPE before any DIFF, 16-12-2026).
	("the perspective's scale cut to 16.16", "mic3d/model_draw.c", "\t\tpoint->x = (int16_t)fix16_high_mul(scale, point->view.x);\n",
		"\t\tpoint->x = (point->view.z == 0) ? (int16_t)fix16_high_mul(scale, point->view.x) :\n"
		"\t\t    (int16_t)((int64_t)point->view.x * distance / point->view.z >> MODEL_FIX16_SHIFT);\n",
		"list_models"),
	# Near and far by the key alone (#507, #543, polygon.md): the rule before it left out a face with any corner at
	# the near plane or nearer, or past the far limit; and UseNearClip's half of the near plane. And the levels (#545):
	# the near plane's whole part, UseNearClip's key with its fraction and its four corners against the window, each
	# put back to what model_draw does without them.
	("near and far by the key", "mic3d/model_draw.c", "\t\tseen->depth = depth;\n",
		"\t\tseen->depth = depth;\n"
		"\t\tif ((a->view.z <= walk->view->near) || (b->view.z <= walk->view->near) || (c->view.z <= walk->view->near)"
		" || (d->view.z <= walk->view->near) || (a->view.z > walk->view->far) || (b->view.z > walk->view->far)"
		" || (c->view.z > walk->view->far) || (d->view.z > walk->view->far)) {\n"
		"\t\t\tseen->attribute = NULL;\n\t\t\tkept--;\n\t\t\tcontinue;\n\t\t}\n",
		"list_near_far"),
	("UseNearClip above half the near plane", "mic3d/model_draw.c", "\t\tif ((options & near_clip) == 0) {\n",
		"\t\tif ((options | near_clip) != 0) {\n", "list_near_far"),
	("the far limit by the key", "mic3d/mic3d/model_draw.h", "return (at <= view->far);", "return true;", "list_near_far"),
	("the near plane's whole part", "polygon.c", ".near_whole = true,", ".near_whole = false,", "list_near_levels"),
	("UseNearClip's key with its fraction", "polygon.c", ".near_clip_fraction = true,", ".near_clip_fraction = false,",
		"list_near_far"),
	("UseNearClip's four corners outside the window", "polygon.c", ".near_clip_window = &window,", ".near_clip_window = NULL,",
		"list_near_levels"),
	# The projection with the distance's fraction cleared (#543, polygon.md, "The projection").
	("the distance's fraction cleared", "polygon.c", ".distance_whole = true,", ".distance_whole = false,", "list_projection"),
	# slSetDepthTbl (#544, polygon.md): its tables written with bit 15 set, the table number left at 0, and count
	# kept to 32 (polygon.md's broken copies).
	("slSetDepthTbl's words as they are", "mic3d/mic3d/model_draw.h", "\t\twords[c] = color;", "\t\twords[c] = color | 0x8000;",
		"list_depth_tbl"),
	("slSetDepthTbl's table number", "polygon.c", "\t_sgl_depth_table = number;", "\t(void)number;", "list_depth_tbl"),
	("slSetDepthTbl's count not kept to 32", "polygon.c", "\tfor (uint32_t k = 0; k < count; k++) {\n\t\tuint16_t words",
		"\tfor (uint32_t k = 0; k < ((count > 32) ? 32U : count); k++) {\n\t\tuint16_t words", "list_depth_tbl"),
	# slInitSystem's light (#546, polygon.md): (0, 0, 10000H), and 1/65536 less misses 15 faces.
	("slInitSystem's light", "polygon.c", "#define SGL_LIGHT_START_Z\tSGL_FIXED_ONE",
		"#define SGL_LIGHT_START_Z\t(SGL_FIXED_ONE - 1)", "list_light_start"),
	# A face's options (#508, polygon.md): the light's index from the front and from the back, each channel moved by
	# it, the depth's level, Gouraud's bit with UseDepth, and the texture's words.
	# #386's light (polygon.md 0.3.5, "Where the rule rounds", #820): the light turned into the model's axes times the
	# normal, (10000H - d) / 1000H from the front; BROKEN_MISSES checks that it misses polygon.md's 197 quads.
	("#386's light", "mic3d/model_draw.c", LIT_COLOR,
		"\t\t\t\t\t\tfix16_mat33_t turn = matrix->rotation;\n\t\t\t\t\t\tfix16_vec3_t normal;\n\n"
		"\t\t\t\t\t\t(void)level;\n\t\t\t\t\t\tfix16_mat33_vec3_mul(&turn, &next->face->normal, &normal);\n"
		"\t\t\t\t\t\tfix16_mat33_inplace_transpose(&turn);\n"
		"\t\t\t\t\t\tcolor = light_level_one_color(&turn, view->light, &next->face->normal, model_face_back(view->cull,"
		" &normal, &view->placed[next->face->corners[0]].view), (uint16_t)color);\n", "list_light_turned"),
	# The points far out (#386, "Points very far out"): the rule itself, the part of s for x below -512 made even, the
	# coordinate step 2 looks at, slNearClipFlag, and slDispPolygon's points left as they are.
	("the points far out brought closer", "polygon.c", BRING, BRING.replace("kept->perspective", "false"),
		"list_corners"),
	("the part of s for x below -512, even", "polygon.c", "\twhile (x < -SGL_REACH) {\n\t\tx >>= 2;\n\t\ty >>= 2;",
		"\twhile (x < -SGL_REACH) {\n\t\tx >>= 1;\n\t\ty >>= 1;", "list_corners_far"),
	("each part added by both coordinates", "polygon.c", "if (_sgl_inside_reach(out_x + x, out_y + y)) {",
		"if (_sgl_inside_reach(out_x + x, 0)) {", "list_corners_far"),
	("slDispPolygon's points left", "polygon.c", BRING, BRING.replace("kept->perspective && ", ""),
		"list_corners_far"),
	# A point nearer than a quarter of the near plane is taken there: near_clip.txt's large quads, and not at a z that
	# doesn't follow slZdspLevel, which list_near_levels.txt's quads at levels 4 to 7 are nearer than.
	("a point's least z", "polygon.c", ".least_z = kept->near >> SGL_LEAST_Z_SHIFT", ".least_z = 0", "near_clip"),
	("the least z by the near plane", "polygon.c", ".least_z = kept->near >> SGL_LEAST_Z_SHIFT",
		".least_z = 20 * SGL_FIXED_ONE", "list_near_levels"),
	("slNearClipFlag's 0", "polygon.c", "\t_sgl_bring = (flag != 0);", "\t(void)flag;", "near_clip"),
	# Depth below step (#626): the level of the range's last key, the top one, and of the keys up to near, 0.
	("the top level at the range's last key", "polygon.c", "\t\t.last_key_top = true\n", "\t\t.last_key_top = false\n",
		"depth_near"),
	("the last key itself", "mic3d/model_draw.c", "((INT64_C(1) << cue->range_log2) - 1)", "(INT64_C(1) << cue->range_log2)",
		"depth_near"),
	# A lit face with a texture (#508): polygon.md's five broken copies, each with the faces it misses (BROKEN_MISSES).
	("no grey for a lit texture", "polygon.c", "\t\t.light_tables = SGL_LIGHT_TABLES,\n", "", "lit_texture"),
	("the grey in two colour modes", "mic3d/model_draw.c",
		"return (mode == MODEL_PMOD_MODE_LOOKUP) || (mode == MODEL_PMOD_MODE_RGB);", "(void)mode;\n\treturn true;",
		"lit_texture"),
	("the grey's Gouraud bit", "mic3d/model_draw.c", LIT_GREY_BIT, LIT_GREY_BIT.split("\n")[1], "lit_texture"),
	("the grey over the depth's level", "mic3d/model_draw.c", "} else if ((view->light_tables != 0)",
		"} else if (((options & layout->depth_cue) == 0) && (view->light_tables != 0)", "lit_texture"),
	("a lit texture's own CMDCOLR", "mic3d/model_draw.c", LIT_BRANCH + LIT_COLOR,
		LIT_COLOR + LIT_BRANCH, "lit_texture"),
	# slLight's and slSetDepthLimit's rules are libmic3d's (#580): broken in its mic3d/shade_rules.h.
	("the light's sign", "mic3d/mic3d/shade_rules.h", "\tif (back) {\n\t\tif (d >= top) {",
		"\tif (!back) {\n\t\tif (d >= top) {", "list_models"),
	("each channel moved by the light", "mic3d/mic3d/shade_rules.h",
		"((level + SHADE_RULES_ENTRY_NEUTRAL) * SHADE_RULES_SPREAD(1));",
		"((level + 2 * SHADE_RULES_ENTRY_NEUTRAL) * SHADE_RULES_SPREAD(1));", "list_models"),
	("the depth's level by the shift", "mic3d/mic3d/shade_rules.h", "(keys >> shift)", "keys", "list_models"),
	("Gouraud's bit with UseDepth", "mic3d/model_draw.c", CUE_BIT, CUE_BIT.split("\n")[1], "list_models"),
	("the texture's words", "mic3d/model_draw.c", "command[MODEL_WORD_SRCA] = _word(texture, model->texture_words_at);", "",
		"list_models"),
	("the normal against the first point", "mic3d/mic3d/model_draw.h", "return (dot >= 0);", "return (normal->z >= 0);",
		"list_models"),
	("slDispPolygon without perspective", "polygon.c", "return _sgl_model_add(model, false,", "return _sgl_model_add(model, true,",
		"list_models"),
	("SORT_CEN, the mean of the four", "mic3d/model_draw.c", "\t\tif (rule == MODEL_DEPTH_MEAN) {\n",
		"\t\tif (rule == MODEL_DEPTH_MEAN) {\n"
		"\t\t\tconst fix16_t depths[MODEL_CORNERS] = { a->view.z, b->view.z, c->view.z, d->view.z };\n\n"
		"\t\t\tdepth = (fix16_t)(((int64_t)model_face_depth(MODEL_DEPTH_LEAST, depths) +\n"
		"\t\t\t    model_face_depth(MODEL_DEPTH_GREATEST, depths)) >> 1);\n"
		"\t\t} else if (keys == 0) {\n", "list_depth"),
	# A SORT_BFR face with no drawn face before it has key 0, which the near plane leaves out too since #507: the
	# control draws it with a key just past the near plane instead, as if it had one.
	("SORT_BFR without a face before", "mic3d/model_draw.c", "!_depth_before(walk, first, &depth)) {\n\t\t\t\tseen->attribute = NULL;\n\t\t\t\tkept--;\n\t\t\t\tcontinue;",
		"!_depth_before(walk, first, &depth)) {\n\t\t\t\tdepth = (fix16_t)(walk->view->near + MODEL_FIX16_FRACTION + 1);",
		"list_depth"),
	# slPerspective and slZdspLevel (#506, polygon.md): the half angle (a + 4) / 8, the true tangent up to 45 degrees
	# (gamemath's, #576) and SGL's exceptions above, and the levels 1 to 7 only (the rule before #506 took any level,
	# up to 31). list_z's 60 and 120 degrees are j = 1365, where SGL's tangent is gamemath's, and j = 2731, where it
	# is an exception.
	("slPerspective's half angle from a + 4", "perspective.c",
		"const int16_t width = (int16_t)_sgl_system.width;\n",
		"const int16_t width = (int16_t)_sgl_system.width;\n\tangle = (ANGLE)(angle - 4);\n", "list_z"),
	("the true tangent up to 45 degrees", "perspective.c", "\tif ((j >= SGL_TAN_EXCEPTION_FIRST)",
		"\tif (j < 2048) {\n\t\tdist = math3d_view_distance_tan_calc(width, fix16_tan_trunc_step4((angle_t)(j << 2)) + 1);\n\t}\n"
		"\tif ((j >= SGL_TAN_EXCEPTION_FIRST)", "list_z"),
	("SGL's exceptions above 45 degrees", "perspective.c", "\t\tif (t != 0) {", "\t\tif (0) {", "list_z"),
	("slZdspLevel takes 1 to 7 only", "list.c", ".shift_max = SGL_ZDSP_LEVEL_MAX,", ".shift_max = DRAW_LIST_WORK_SHIFT_MAX,",
		"list_z"),
	# slDispSpriteHV's turn (#401, sprite.md): #271's rule, a corner's two products rounded together; the second quarter
	# from 8192 - k; a negative value only the opposite; v plus 1 everywhere; and the zoom point on the right not turning.
	# Since #577 the corners are liblayer2d's: sprite.c's option (the corners walked by their sides) put back to
	# liblayer2d's default, and its SGL exception (a side one dot more: B at w, the middle at w / 2) taken out, must
	# each miss.
	("the corners walked by their sides", "sprite.c", ".rule = SPRITE_TURN_CORNERS_SIDES_16_16",
		".rule = SPRITE_TURN_CORNERS_EXACT", "list_turns"),
	("SGL's exception, B at w and the middle at w / 2", "sprite.c", "#define SGL_HV_EXCEPTION_DOTS\t1",
		"#define SGL_HV_EXCEPTION_DOTS\t0", "list_turns"),
	("the second quarter from 8191 - k", "sprite.c", "(SGL_HV_QUARTER_STEPS - 1 - k)", "(SGL_HV_QUARTER_STEPS - k)", "list_turns"),
	("a negative value the NOT of the positive one", "sprite.c", "return (quarter < 2) ? v : ~v;", "return (quarter < 2) ? v : -v;",
		"list_turns"),
	("v plus 2 below 4096", "sprite.c", "#define SGL_HV_LOW_ADD\t\t2", "#define SGL_HV_LOW_ADD\t\t1", "list_sines"),
	("the zoom point on the right turns across", "layer2d/sprite_command.c", "if (column == SPRITE_COMMAND_ZOOM_FAR) {",
		"if (column > SPRITE_COMMAND_ZOOM_FAR) {", "list_turns"),
)


# The broken copies whose misses spec/ counts: (a pattern, one match a miss, and how many). #386's light misses 197 of
# list_light_turned.txt's 960 quads (polygon.md 0.3.5, "Where the rule rounds", #820). Of list_turned_limits.txt's
# 640 calls (sprite.md 0.5.3, #539) the whole part misses 154, and a low end or a high end left out 4, which is 2 at
# each of its two limits; each call is replayed twice, its frames forward and reversed, so twice that (#819). A miss
# is a call's return: the frame's END that moves with it is a DIFF of its own, not counted.
TURNED_LIMITS_PASSES = 2
TURNED_LIMITS_MISSES = r"^DIFF list_turned_limits \[[^\]]+\], frame \d+: call \d+ returned "
# A face's last DIFF: one for each face, whatever words it misses.
LIT_MISSES = r"^DIFF lit_texture (\[[^\]]+\]).*$(?!\nDIFF lit_texture \1)"
BROKEN_MISSES = {
	"dir's direction bits turned over, not set": (r"^DIFF list_dirs .*: table \d+ word 0 is ", 32),
	"no grey for a lit texture": (LIT_MISSES, 139),
	"the grey in two colour modes": (LIT_MISSES, 149),
	"the grey's Gouraud bit": (LIT_MISSES, 25),
	"the grey over the depth's level": (LIT_MISSES, 74),
	"a lit texture's own CMDCOLR": (LIT_MISSES, 282),
	"#386's light": (r"^DIFF list_light_turned ", 197),
	"a turned corner by its whole part": (TURNED_LIMITS_MISSES, 154 * TURNED_LIMITS_PASSES),
	"the left limit's end in": (TURNED_LIMITS_MISSES, 2 * TURNED_LIMITS_PASSES),
	"the right limit's end in": (TURNED_LIMITS_MISSES, 2 * TURNED_LIMITS_PASSES),
	"the top limit's end in": (TURNED_LIMITS_MISSES, 2 * TURNED_LIMITS_PASSES),
	"the bottom limit's end in": (TURNED_LIMITS_MISSES, 2 * TURNED_LIMITS_PASSES),
}


def controls(args):
	# Each control is a piece of its own (#612): a run of this script on copies in a folder of its own, all of them in
	# threads (pieces.py), each returning 1 if it didn't fail as it must; they print in this order whichever ends first.
	pending = []

	def later(work, *a, **kw):
		pending.append(lambda: work(*a, **kw))

	def run_on(name, expect, spec=None, libsgl=None, code=1, extra=(), janus_vdp=None, mic3d=None, layer2d=None,
			misses=None):
		r = subprocess.run([sys.executable, str(Path(__file__).resolve()), "--cc", args.cc, "--errors", "1000000",
			"--spec", str(spec or args.spec), "--libsgl", str(libsgl or args.libsgl), "--janus-vdp",
			str(janus_vdp or args.janus_vdp), "--mic3d", str(mic3d or args.mic3d), "--layer2d",
			str(layer2d or args.layer2d), *extra], capture_output=True,
			text=True)
		out = r.stdout + r.stderr
		problems = [f"nothing says {e}" for e in expect if not re.search(e, out, re.M)]
		if r.returncode != code:
			problems.append(f"it ended with code {r.returncode}, not {code}")
		if "doesn't build" in out:
			problems.append("it doesn't build: " + out[:300])
		if misses is not None and len(re.findall(misses[0], out, re.M)) != misses[1]:
			problems.append(f"it misses {len(re.findall(misses[0], out, re.M))}, where spec/ gives {misses[1]}")
		found = re.findall(r"^FAIL (\S+): ", out, re.M)
		print(f"{'FAIL' if problems else 'ok  '} control {name}: " + ("; ".join(problems) or
			f"it fails as it must{', in ' + ', '.join(found) if found else ''}"))
		return int(bool(problems))

	def broken(rule, file, old, new, where):
		folder = Path(tempfile.mkdtemp(prefix="sgl-list-control-"))
		try:
			shutil.copytree(args.libsgl, folder / "libsgl")
			shutil.copytree(args.janus_vdp, folder / "vdp")
			shutil.copytree(Path(args.mic3d) / "mic3d", folder / "mic3d" / "mic3d")
			shutil.copy2(Path(args.mic3d) / "model_draw.c", folder / "mic3d" / "model_draw.c")
			# Beside libsgl, where list.c finds draw_list_work.h (../liblayer2d), as in the tree (#579).
			shutil.copytree(args.layer2d, folder / "liblayer2d")
			# "janus/..." is a file of Janus's VDP headers (the generic part, #484), "mic3d/..." of libmic3d's folder
			# (#580), "layer2d/..." one of liblayer2d's (#579), the rest libsgl's.
			if file.startswith("janus/"):
				source = folder / "vdp" / file[len("janus/"):]
			elif file.startswith("mic3d/"):
				source = folder / "mic3d" / file[len("mic3d/"):]
			elif file.startswith("layer2d/"):
				source = folder / "liblayer2d" / file[len("layer2d/"):]
			else:
				source = folder / "libsgl" / file
			text = source.read_text(encoding="utf-8")
			# A rule in more than one place gives each place's text and what takes it.
			for one, other in zip(*((old, new) if isinstance(old, tuple) else ((old,), (new,)))):
				if text.count(one) != 1:
					print(f"FAIL control {rule}: {file} has its text {text.count(one)} times")
					return 1
				text = text.replace(one, other)
			source.write_text(text, encoding="utf-8", newline="\n")
			return run_on(f"the code without {rule}", [rf"^DIFF {re.escape(where)} ", rf"^FAIL {re.escape(where)}: "],
				libsgl=folder / "libsgl", janus_vdp=folder / "vdp", mic3d=folder / "mic3d",
				layer2d=folder / "liblayer2d", misses=BROKEN_MISSES.get(rule))
		finally:
			shutil.rmtree(folder, ignore_errors=True)

	for rule, file, old, new, where in BROKEN:
		later(broken, rule, file, old, new, where)

	def records_control(name, change, expect, code=2):
		folder = Path(tempfile.mkdtemp(prefix="sgl-list-control-"))
		try:
			shutil.copytree(args.spec, folder / "spec")
			change(folder / "spec" / "sgl" / "records")
			return run_on(name, expect, spec=folder / "spec", code=code)
		finally:
			shutil.rmtree(folder, ignore_errors=True)

	def on_records(name, change, expect, code=2):
		later(records_control, name, change, expect, code)

	def replace_line(records, name, find, new):
		path = records / f"{name}.txt"
		lines = path.read_text(encoding="utf-8").split("\n")
		k = next(k for k, line in enumerate(lines) if find in line and not line.startswith("#"))
		lines[k:k + 1] = [] if new is None else [new(lines[k])]
		path.write_text("\n".join(lines), encoding="utf-8", newline="\n")

	for name in FILES + tuple(NOT_REPLAYED):
		on_records(f"records/{name}.txt left out", lambda records, n=name: (records / f"{n}.txt").unlink(),
			[rf"^FAIL records/{name}\.txt is missing$"])
	for name in NOT_REPLAYED:
		later(run_on, f"records/{name}.txt out of NOT_REPLAYED", [rf"^FAIL records/{name}\.txt: nothing replays it$"], code=2,
			extra=("--drop-not-replayed", name))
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
	# #386's items 10, 11, 13 and 16 in the records and sprite.md: each record read as it is, or not at all.
	on_records("slDispPolygon without its second argument in records/list_models.txt (#386 item 10)",
		lambda records: replace_line(records, "list_models", "slDispPolygon(&m1, 0)",
			lambda line: line.replace("slDispPolygon(&m1, 0)", "slDispPolygon(&m1)", 1)),
		[r"^FAIL records/list_models\.txt:\d+: can't be read: slDispPolygon\(&m1\)"])
	on_records("a hex color without 0x in records/list_frames.txt (#386 item 11)",
		lambda records: replace_line(records, "list_frames", "S(0x0100,", lambda line: line.replace("S(0x0100,", "S(0100,", 1)),
		[r"^FAIL records/list_frames\.txt:\d+: can't be read: the color 0100"])
	on_records("records/list_sprites.txt's texture table with texture 0 moved (#386 item 13)",
		lambda records: (records / "list_sprites.txt").write_text((records / "list_sprites.txt").read_text(encoding="utf-8")
			.replace("# The texture table given to slInitSystem: { 16, 16, 0x4000, 0x0210 }",
			"# The texture table given to slInitSystem: { 16, 16, 0x4004, 0x0210 }", 1), encoding="utf-8", newline="\n"),
		[r"^DIFF list_sprites ", r"^FAIL list_sprites: "], code=1)
	on_records("records/list_models.txt without its texture table (#386 item 13)",
		lambda records: (records / "list_models.txt").write_text("\n".join(line for line in
			(records / "list_models.txt").read_text(encoding="utf-8").split("\n")
			if not line.startswith("# The texture table")), encoding="utf-8", newline="\n"),
		[r"^FAIL records/list_models\.txt's head: can't be read: the texture table"])
	# The records' "# program" lines (#548): list_sprites.txt's second program moved a scenario on, or dropped, with
	# the numbers following, so only the lists can tell; and its line moved without them.
	def programs_of(records, change):
		path = records / "list_sprites.txt"
		lines = path.read_text(encoding="utf-8").split("\n")
		k = next(k for k, line in enumerate(lines) if line.startswith("# program tex2:"))
		m = spec_check.PROGRAM.match(lines[k])
		first = next(j for j, line in enumerate(lines) if line.startswith("# program tex:"))
		change(lines, first, k, int(m[3]))
		path.write_text("\n".join(lines), encoding="utf-8", newline="\n")

	def moved(lines, first, k, last):
		m = spec_check.PROGRAM.match(lines[first])
		lines[first] = lines[first].replace(f"to {m[3]}", f"to {int(m[3]) + 1}")
		lines[k], lines[k + 1] = lines[k + 1], lines[k].replace(f"to {last}", f"to {last - 1}")

	def dropped(lines, first, k, last):
		m = spec_check.PROGRAM.match(lines[first])
		lines[first] = lines[first].replace(f"to {m[3]}", f"to {int(m[3]) + last + 1}")
		del lines[k]

	def line_alone(lines, _first, k, _last):
		lines[k], lines[k + 1] = lines[k + 1], lines[k]

	for what, change in (("moved a scenario on", moved), ("dropped", dropped)):
		on_records(f"records/list_sprites.txt's second program {what} (#548)",
			lambda records, c=change: programs_of(records, c), [r"^DIFF list_sprites ", r"^FAIL list_sprites: "], code=1)
	on_records("records/list_sprites.txt's second program line moved without its numbers (#548)",
		lambda records: programs_of(records, line_alone), [r"^FAIL the records' programs: list_sprites\.txt:\d+: program tex"])

	# What is left out, one more of one pair than LEFT_EXPECTED has (#18): the check must report it.
	def left_control():
		writer = new_writer(args)
		for name in FILES:
			write_run(writer, name)
		totals = left_totals([writer])
		first = sorted(totals)[0]
		totals[first] += 1
		found = check_left(totals, native=False, quiet=True)
		print(f"{'ok  ' if found == 1 else 'FAIL'} control one more {first[0]} left out than LEFT_EXPECTED says: "
			f"{found} problems, where it must be 1")
		return int(found != 1)

	def wrong_control():
		r = subprocess.run([sys.executable, str(Path(__file__).resolve()), "--cc", args.cc, "--wrong", "--spec",
			str(args.spec), "--libsgl", str(args.libsgl), "--janus-vdp", str(args.janus_vdp), "--mic3d", str(args.mic3d),
			"--layer2d", str(args.layer2d)],
			capture_output=True, text=True)
		print(f"{'FAIL' if r.returncode else 'ok  '} control a wrong value in each file:")
		print("\n".join("     " + line for line in r.stdout.splitlines() if line.startswith(("ok", "FAIL", "     "))))
		return int(r.returncode != 0)

	later(left_control)
	later(wrong_control)
	# The controls' runs take gamemath's objects from here instead of building them each.
	shared = tempfile.mkdtemp(prefix="gamemath-objects-")
	try:
		log = host_gamemath.share(args.cc, shared)
		if log:
			print(f"FAIL gamemath doesn't build on the PC:\n{log}")
			return 1
		bad = sum(pieces.run("sgl_list controls", pending, lambda work: work(), args.jobs))
	finally:
		shutil.rmtree(shared, ignore_errors=True)
	print("ok" if bad == 0 else f"FAIL {bad} controls")
	return 1 if bad else 0


def main():
	parser = argparse.ArgumentParser(description="libsgl's VDP1 list against spec/'s records")
	parser.add_argument("reference", nargs="?", help="on the native: the reference build of the sdk")
	parser.add_argument("--cc", help="on the PC, with this C compiler (gcc or clang)")
	parser.add_argument("--spec", default=str(SPEC_ROOT), help="read this copy of spec/ (the controls')")
	parser.add_argument("--libsgl", default=str(LIBSGL), help="on the PC, build this copy of libsgl (the controls')")
	parser.add_argument("--janus-vdp", default=str(JANUS_VDP), help="on the PC, with this copy of Janus's VDP headers"
		" (the controls')")
	parser.add_argument("--mic3d", default=str(MIC3D), help="on the PC, with this copy of libmic3d's folder (the"
		" controls')")
	parser.add_argument("--layer2d", default=str(LIBLAYER2D), help="on the PC, with this copy of liblayer2d (the"
		" controls'): draw_list_work.c, libsgl's list (#579)")
	parser.add_argument("--keep", help="work in this folder and keep it")
	parser.add_argument("--no-slave", action="store_true", help="on the PC, no slave SH-2: every model drawn at the close")
	parser.add_argument("--errors", type=int, default=40, help="how many differences to print")
	parser.add_argument("--wrong", action="store_true", help="a wrong value in each file: only those must differ")
	parser.add_argument("--controls", action="store_true", help="run the controls, on the PC")
	parser.add_argument("--drop-not-replayed", metavar="NAME", help="a control's: the run without NAME in NOT_REPLAYED")
	pieces.add_jobs_arg(parser)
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
	if args.drop_not_replayed:
		if args.drop_not_replayed not in NOT_REPLAYED:
			parser.error(f"{args.drop_not_replayed} isn't in NOT_REPLAYED")
		del NOT_REPLAYED[args.drop_not_replayed]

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
