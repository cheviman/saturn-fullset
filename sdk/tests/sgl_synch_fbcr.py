#!/usr/bin/env python3
"""
Name:         sgl_synch_fbcr.py
Description:  What libsgl writes to the VDP1's FBCR at each V-blank-out: the programs of
              spec/sgl/records/synch_fbcr.txt made again on libsgl, their writes compared V-blank-out by V-blank-out
              with the record, and a list longer than a field shown cut or whole (#1206)
Version:      0.1.1
Created:      29-12-2026
Modified:     30-12-2026 (0.1.1: a stretch of drawing of one V-blank-out may be none in the other list, #1206)
Author:       Sebastian Toyos

    py sdk/tests/sgl_synch_fbcr.py <build> [--runs 1,3,42] [--keep FOLDER] [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_synch_fbcr, a project outside sdk/,
in a temporary folder (or --keep's). The native's --events give every write of FBCR with its cycle and every V-blank,
so only the native emulator does.

Every run of the record is one disc: its mode, third argument, what is done before or among the frames, the loads and
the late frames are read from its head, and its V-blank-outs from the record itself; nothing of it is copied here. What
is compared is the word FBCR gets at each V-blank-out from the first of frame 0, or "-" for none: not the SynchCount,
TVSTAT and DMA the record gives too. With the dynamic frame the record also gives what EDSR's CEF read, and how many
V-blank-outs find the VDP1 drawing is its list's and its machine's: libsgl's list of a large load ends one V-blank
sooner or later than SGL's. Where a run differs, it is compared again with every stretch of V-blank-outs that found
the VDP1 drawing let be one V-blank-out longer or shorter, down to none, so the word at each other V-blank-out must
still be the record's. A run also passes where each V-blank-out that differs
is one that found libsgl's list still being drawn, and wrote nothing, where SGL's had ended. The report says which. In double-density interlace the field a run starts in isn't its program's, so
the record's sequence is taken from either field. A write more than WRITE_WINDOW cycles after its V-blank-out is a
call's (slDynamicFrame's) and isn't compared.

Run 42 is the record's program that never gets its slSynch back: SGL waits for ever there. libsgl's call comes later
after the V-blank-out than SGL's, reads the VDP1 drawing and writes 0003, as SGL does where it reads it drawing, so
its V-blank-outs must be the record's up to the call's, and the program must reach its end. The disc "hang" does what
the call does where it reads CEF at 1 (main.c, HANG), and must reach its end too.

The cut: a third argument of 2 and a list that takes the VDP1 more than one field (main.c, CUT). The frame shows its
last polygon, green, only when the list is drawn whole.

Controls, each of which must fail: "zero", a libsgl that writes FBCR 0000 at every V-blank-out, as it did before #1206,
against the record's runs 3, 4, 7, 23 and 35 and the cut; "hang_off", a frame without the change that restarts a drawing
left in the 1-cycle mode, whose disc "hang" never reaches its end.
"""

import argparse
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project
from sgl_handover import ADDRESS_BITS, EVENT, SCU_VER

RECORD = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records" / "synch_fbcr.txt"

FBCR = 0x05D00002			# as the events print it (25D00002H's 27 bits)
EDSR = 0x05D00010			# the same
CEF = 0x0002				# EDSR's CEF (VDP1 User's Manual ST-013-R3, 4.6)
VBLANK_OUT_VECTOR = 0x41	# SCU interrupt 1 (Janus's scu/ic.h)
WRITE_WINDOW = 20000		# cycles after a V-blank-out in which a write is its handler's: under 12 lines of 1708
MARK_GAP = 400				# cycles between the two reads of VER that mark frame 0
FRAMES = 4000				# the most a run lasts: it stops at its "end"
EVENTS_FROM = 700			# the emulator's frame: the program starts after it (the boot takes some 850)
CUT_FRAME = 1400			# the cut disc's picture
CUT_LOAD = 6				# polygons of the whole screen: 1 to 2 fields of the VDP1 (the record's head)
HANG_RUN = 42
HANG_AT = 10				# run 42's V-blank-out of the call
ZERO_RUNS = (3, 4, 7, 23, 35)

MODES = {"TV_320x224": 0x00, "TV_640x224": 0x08, "TV_704x480": 0x1D, "TV_320x448": 0x10}
RUN_HEAD = re.compile(r"## (\d+): (TV_\w+), n = (-?\d+); (.*)$")
ENTRY = re.compile(r"(-?\d+)n?([eb])?[ov]?:([0-9A-F]{4}|-)L?$")
# The defines of main.c, by name.
LOADS = {"M": "LOAD_M", "H": "LOAD_H", "S": "LOAD_NONE", "X": "LOAD_NONE"}
LATES = {"M": "LATE_M", "X": "LATE_X", "H": "LATE_NONE", "S": "LATE_NONE"}


class SpecError(Exception):
	pass


def action(text):
	"""(define, value) of what a head says is done, or raises."""
	for pattern, define in ((r"SynchConst = (\d+)$", "DO_CONST"), (r"SynchCount = (-?\d+)$", "DO_COUNT")):
		m = re.match(pattern, text)
		if m:
			return define, int(m.group(1))
	fixed = {"slDynamicFrame(ON)": "DO_ON", "slDynamicFrame(OFF)": "DO_OFF",
		"slDynamicFrame(ON), slDynamicFrame(OFF)": "DO_ON_OFF"}
	if text in fixed:
		return fixed[text], 0
	raise SpecError(f"{RECORD.name}: an action not understood: {text}")


def head(number, mode, argument, rest):
	"""The defines of a run's program."""
	parts = [p.strip() for p in rest.split(";")]
	if not parts or not parts[-1].startswith("SynchConst"):
		raise SpecError(f"{RECORD.name}: run {number}'s head has no SynchConst at its end")
	before, at, at_frame = ("DO_NONE", 0), ("DO_NONE", 0), -1
	program = parts[-2]
	for part in parts[:-2]:
		m = re.match(r"before frame 0, (.*)$", part)
		if m:
			before = action(m.group(1))
			continue
		m = re.match(r"in frame (\d+), (.*)$", part)
		if not m:
			raise SpecError(f"{RECORD.name}: run {number}: not understood: {part}")
		at_frame, at = int(m.group(1)), action(m.group(2))
	m = re.match(r"(X with the loads of M|M|X|H|S|no load, none late), (\d+) frames(?:, (.*))?$", program)
	if not m:
		raise SpecError(f"{RECORD.name}: run {number}'s program not understood: {program}")
	kind, frames, more = m.group(1), int(m.group(2)), m.group(3)
	load, late = LOADS.get(kind, "LOAD_NONE"), LATES.get(kind, "LATE_NONE")
	if kind == "X with the loads of M":
		load, late = "LOAD_M", "LATE_X"
	start_at_once, wait_before = kind == "S", 0
	if more:
		if more == "frame 1 late by 3":
			late = "LATE_ONE"
		elif more == "a load of 12 in frames 0, 1 and 2":
			load = "LOAD_12_012"
		elif more == "after a wait for 10 V-blank-ins":
			wait_before = 10
		else:
			raise SpecError(f"{RECORD.name}: run {number}: not understood: {more}")
	return {"TEST_TV": MODES[mode], "ARG_N": argument, "TEST_START_AT_ONCE": int(start_at_once),
		"TEST_WAIT_BEFORE": wait_before, "BEFORE_DO": before[0], "BEFORE_VALUE": before[1], "AT_DO": at[0],
		"AT_VALUE": at[1], "AT_FRAME": at_frame, "TEST_LOAD": load, "TEST_LATE": late, "TEST_FRAMES": frames}


def record():
	"""{run: (defines, [(CEF "e", "b" or "", the word or "-") of each V-blank-out])}."""
	runs = {}
	current = None
	for line in RECORD.read_text(encoding="utf-8").splitlines():
		if line.startswith("## slDynamicFrame's own call"):
			break
		m = RUN_HEAD.match(line)
		if m:
			number = int(m.group(1))
			current = []
			runs[number] = (head(number, m.group(2), int(m.group(3)), m.group(4)), current)
			continue
		if not line or line.startswith("#"):
			continue
		if current is None:
			raise SpecError(f"{RECORD.name}: a line before any run: {line}")
		for token in line.split():
			entry = ENTRY.match(token)
			if not entry:
				raise SpecError(f"{RECORD.name}: an entry not understood: {token}")
			current.append((entry.group(2) or "", entry.group(3)))
	if len(runs) < HANG_RUN or any(not run[1] for run in runs.values()):
		raise SpecError(f"{RECORD.name}: {len(runs)} runs, or a run with no entries")
	return runs


def writes(events):
	"""From the events' lines: (CEF, words) of each V-blank-out after frame 0's mark, the CEF of its first read of EDSR
	and the set of words written, and how many writes came later than their V-blank-out's window."""
	marked, last_ver, blanks, late = False, None, [], 0
	for line in events:
		m = EVENT.match(line)
		if not m:
			continue
		kind, vector, address, value, _pc, mc = m.groups()
		mc = int(mc)
		if kind == "irq":
			if marked and vector is not None and int(vector, 16) == VBLANK_OUT_VECTOR:
				blanks.append([mc, "", set()])
			continue
		if address is None:
			continue
		address = int(address, 16) & ADDRESS_BITS
		if kind.startswith("r") and address == SCU_VER and not marked:
			marked = last_ver is not None and mc - last_ver <= MARK_GAP
			last_ver = mc
		elif kind.startswith("r") and address == EDSR and blanks:
			if not blanks[-1][1] and mc - blanks[-1][0] <= WRITE_WINDOW:
				blanks[-1][1] = "e" if int(value, 16) & CEF else "b"
		elif kind.startswith("w") and address == FBCR and blanks:
			if mc - blanks[-1][0] <= WRITE_WINDOW:
				blanks[-1][2].add(int(value, 16) & 0xFFFF)
			else:
				late += 1
	if not marked:
		raise sci_project.ProjectError("FAIL: no mark of frame 0 in the events")
	return [(cef, "-" if not s else "/".join(f"{w:04X}" for w in sorted(s))) for _, cef, s in blanks], late


def same_but_drawing(want, got):
	"""Whether got is want with each stretch that found the VDP1 drawing, and wrote nothing, at most one V-blank-out
	longer or shorter: a list that ends beside a V-blank-out falls on either side of it."""
	def stretch(blanks, at):
		end = at
		while end < len(blanks) and blanks[end] == ("b", "-"):
			end += 1
		return end

	i = j = 0
	while i < len(want):
		i_end, j_end = stretch(want, i), stretch(got, j)
		if i_end == len(want):			# the record ends drawing: ours may go on
			return j_end - j >= i_end - i - 1
		if abs((i_end - i) - (j_end - j)) > 1 or j_end >= len(got) or got[j_end] != want[i_end]:
			return False
		i, j = i_end + 1, j_end + 1
	return True


def compare(want, got, interlaced):
	"""(the index of the first V-blank-out whose word differs or None, how many differ)."""
	want = [word for _cef, word in want]
	got = [word for _cef, word in got]
	offsets = (0, 1) if interlaced else (0,)
	best = None
	for offset in offsets:
		wrong = [k for k in range(len(want)) if k + offset >= len(got) or got[k + offset] != want[k]]
		result = (wrong[0] if wrong else None, len(wrong))
		if best is None or result[1] < best[1]:
			best = result
	return best


def run_events(run, base, disc, frames):
	"""The disc's V-blank-outs' words, how many writes were a call's, and whether it reached its "end"."""
	cue = base / "build" / f"{disc}.cue"
	if not cue.is_file():
		raise sci_project.ProjectError(f"FAIL: {cue} was not built")
	sci = base / f"{disc}-sci-out.txt"
	log = base / f"{disc}-events.txt"
	cmd = [str(run.path), str(cue), str(frames), run.bios, "--sci-out", str(sci), f"--events={EVENTS_FROM}-{frames}",
		*sci_project.until_args(run, "end")]
	with open(log, "w", encoding="utf-8") as out:
		r = subprocess.run(cmd, stdout=out, stderr=subprocess.PIPE, text=True)
	if r.returncode != 0:
		raise sci_project.ProjectError(f"FAIL {disc}: exit {r.returncode}\n{r.stderr[-2000:]}")
	with open(log, encoding="utf-8") as events:
		blanks, late = writes(events)
	log.unlink()
	text = bytes(b for (_, cpu, _, b) in sci_project.parse_sci_out(sci) if cpu == "master")
	return blanks, late, b"end" in text


def green_pixels(run, base, disc):
	png = base / f"{disc}.png"
	code, _lines, stderr = framecheck.run_emulator(run, base / "build" / f"{disc}.cue", CUT_FRAME, png)
	if code != 0:
		raise sci_project.ProjectError(f"FAIL {disc}: exit {code}\n{stderr[-2000:]}")
	_w, _h, rgba = framecheck.read_rgba(png)
	return sum(1 for k in range(0, len(rgba), 4) if rgba[k] < 64 and rgba[k + 1] > 192 and rgba[k + 2] < 64)


def disc_item(name, control, defines):
	return "|".join([name, control, *(f"{k}={v}" for k, v in defines.items())])


def main():
	parser = argparse.ArgumentParser(description="libsgl's FBCR at each V-blank-out against spec/'s record (#1206).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--runs", help="only these runs of the record, and no controls nor cut")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		runs = record()
		run = framecheck.resolve_run(args)
	except (SpecError, ValueError) as e:
		print(f"sgl_synch_fbcr: {e}")
		return 2
	if run.kind != "native":
		print("sgl_synch_fbcr: the native emulator is required (--events)")
		return 2

	chosen = [int(n) for n in args.runs.split(",")] if args.runs else sorted(runs)
	discs = {f"fbcr_{n:02d}": (n, "none", runs[n][0]) for n in chosen}
	if not args.runs:
		for n in ZERO_RUNS:
			discs[f"fbcr_{n:02d}_zero"] = (n, "zero", runs[n][0])
		hang = {"TEST_TV": 0, "ARG_N": 1, "HANG": 1}
		discs["fbcr_hang"] = (None, "none", hang)
		discs["fbcr_hang_off"] = (None, "hang", hang)
		cut = {"TEST_TV": 0, "ARG_N": 2, "CUT_LOAD": CUT_LOAD}
		discs["fbcr_cut"] = (None, "none", cut)
		discs["fbcr_cut_zero"] = (None, "zero", cut)

	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-fbcr-")
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_synch_fbcr", base,
			["-DSGL_FBCR_DISCS=" + ";".join(disc_item(d, c, v) for d, (_n, c, v) in discs.items())])

		def measure(disc):
			number = discs[disc][0]
			if "CUT_LOAD" in discs[disc][2]:
				return green_pixels(run, base, disc)
			return run_events(run, base, disc, FRAMES)

		with ThreadPoolExecutor(max_workers=2) as pool:
			got = dict(zip(discs, pool.map(measure, discs)))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for disc, (number, control, defines) in discs.items():
		if "HANG" in defines:
			_blanks, _late, ended = got[disc]
			good = ended if control == "none" else not ended
			failed += not good
			print(f"{'ok  ' if good else 'FAIL'} {disc}: ended {ended}")
			continue
		if number is None:
			green = got[disc]
			good = (green > 0) if control == "none" else (green == 0)
			failed += not good
			print(f"{'ok  ' if good else 'FAIL'} {disc}: {green} green pixels at frame {CUT_FRAME}")
			continue
		want = runs[number][1]
		ours, late, ended = got[disc]
		first, count = compare(want, ours, runs[number][0]["TEST_TV"] in (MODES["TV_704x480"], MODES["TV_320x448"]))
		if control == "none" and number != HANG_RUN:
			good = ended and first is None
			text = f"{len(want)} V-blank-outs, {count} differ" + ("" if first is None else
				f", first at {first}: {ours[first][1] if first < len(ours) else 'none'}, "
				f"the record has {want[first][1]}")
			if ended and not good and any(cef == "b" for cef, _word in want):
				wrong = [k for k in range(len(want)) if k >= len(ours) or ours[k][1] != want[k][1]]
				if same_but_drawing(want, ours):
					good = True
					text += "; the same with a stretch of drawing one V-blank-out longer or shorter"
				elif all(k < len(ours) and ours[k] == ("b", "-") and want[k][0] == "e" for k in wrong):
					good = True
					text += "; libsgl's list was still being drawn there"
		elif control == "none":
			good = ended and first == HANG_AT and ours[first][1] == "0000/0003"
			text = f"ended {ended}, the record's up to V-blank-out {first}, the call's: {ours[HANG_AT][1]}"
		else:
			good = first is not None
			text = f"{count} of {len(want)} differ"
		failed += not good
		print(f"{'ok  ' if good else 'FAIL'} {disc}: {text}" + (f", {late} writes of a call" if late else ""))
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
