"""
Name:         vdp_frame.py
Description:  Janus's vdp_frame on the native emulator (#582): builds sdk/tests/vdp_frame from a reference build of
              the sdk, runs its disc with --sci-out and --events over the hand-over phases, and checks the count, the
              wait, each V-blank step's order and cycle window, and each option, against the rules vdp_frame.h states
              and the manuals they cite; then each control, a copy of vdp_frame.c with one option broken, which must
              fail.
Version:      0.3.0
Created:      09-12-2026
Modified:     25-12-2026 (0.3.0: the rotation tables with a rotation screen on and off, phases 15 and 16, #1041),
              24-12-2026 (0.2.0: regs_each, phase 14, #933),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026
Author:       Sebastian Toyos

The reference is not what the disc did: the count and the wait are vdp_frame.h's rules, written again here as a model
(step, stays, simulate) that the disc's readings must match V-blank-in by V-blank-in, and the windows are the manuals':

- the V blank, from the V-blank-in interrupt to the V-blank-out one (SCU User's Manual 2.2, Figure 2.11, p. 29): the
  registers' 144 writes, offsets 0x000 to 0x11E in order, and the callback, in the V-blank-in after each frame's
  end and in no other;
- FBCR "immediately after the V-blank OUT interrupt", before the first H-blank-in after it (ST-013-R3 4.2, p. 38):
  here within a line of the V-blank-out's acceptance, LINE_CYCLES. //? Where in its line the V-blank-out falls is
  not measured: the native raises it with a line's H-blank-in (emu/src/scheduler/scheduler.cpp), so the first one
  after it is a line later; the bound is taken from the interrupt's acceptance, a few cycles after it is raised;
- the list after FBCR, at the V-blank-out after a frame's end that waited, and at no other;
- the IST write after the callback, before the V-blank-out, with the value asked for (SCU User's Manual 3.5,
  Table 3.8, p. 59);
- the callback's interrupt mask: after_mask, or the V-blank-in's level, 15 (SCU User's Manual Table 2.1, p. 27),
  which the SH-2 puts in SR's mask when it takes the interrupt (SH7604 Hardware Manual 2.1.2, p. 16);
- the registers' DMA with its wait: level 2 stopped right after (DSTA's D2WT and D2MV at 0, SCU User's Manual 3.2,
  Figure 3.13, p. 51); without its wait, the same read sees it running, the control of that probe.

    py sdk/tests/vdp_frame.py <reference build of the sdk> [--keep FOLDER] [--control NAME | --controls]
        [emulator options]

--controls runs the disc and then every control; --control one of them alone.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855 (sdk-discs-boot); the phases and the printing
# after them end well before this.
FRAMES = 2580
# The hand-over phases come first, right after main starts: the events cover them.
EVENTS_FROM = 780
EVENTS_TO = 1180

DISC = "vdp_frame"
CONTROLS = ("kept", "made_up", "reload", "interlaced", "wait", "blank", "regs", "regs_cpu", "regs_wait", "regs_each", "rotation", "shown",
	"mask", "ist", "fbcr", "list")

# A line in the 320 mode on NTSC, in master cycles (sdk/tests/field_length, #197; vdp_frame.h).
LINE_CYCLES = 1708
# The V-blank-in's and V-blank-out's vectors (SCU interrupts 0 and 1, vectors 40H and 41H, as Janus's scu/ic.h).
VBLANK_IN_VECTOR = 0x40
VBLANK_OUT_VECTOR = 0x41
ADDRESS_BITS = 0x07FFFFFF
VDP2_REGS = 0x05F80000
VDP2_REGS_WORDS = 144
SCU_IST = 0x05FE00A4
SCU_VER = 0x05FE00C8
VDP1_FBCR = 0x05D00002
VDP1_EDSR = 0x05D00010
# main.c's marks: the close callback reads IST, the after callback VER, the list callback EDSR.
MARK_CLOSE = SCU_IST
MARK_AFTER = SCU_VER
MARK_LIST = VDP1_EDSR

# main.c's options and scripts.
KEPT, MADE_UP, RELOAD = 0, 1, 2
WAIT, IN_BLANK, IN_BLANK_ZERO = 0, -1, -2
H_FIELDS = 2
H_WAITS = (6, 6, 4)
H1_MASK = 7
H1_IST = 0xFFFFFFFB
HANDLER_MASK = 15
SCRIPT_COUNT = (WAIT, WAIT, 2, WAIT, WAIT, 5, WAIT, WAIT, WAIT, WAIT)
SCRIPT_BLANK = (IN_BLANK,) * 3
SCRIPT_BLANK_ZERO = (IN_BLANK_ZERO,) * 3
SCRIPT_ROTATION = (WAIT, 1, WAIT, 2, WAIT)
SCRIPT_EACH = (1, 1, 1, 1, WAIT, WAIT, 1, 3)
# The phases that judge the table's first longword, and the one with regs_each.
ROTATION_PHASES = (11, 12, 13, 14, 15, 16)
EACH_PHASE = 14
ROT_SENTINEL = 0x5A5A5A5A
ROT_EACH, ROT_WITH_REGS, ROT_NONE = 1, 2, 0
DSTA_LEVEL2 = 0x00003000

# phase: (fields, late, late_interlaced, late_fields, reload, interlaced, script, rotation, mask)
PHASES = {
	1: (H_FIELDS, KEPT, RELOAD, 1, H_FIELDS - 1, False, (WAIT,) * H_WAITS[0], ROT_WITH_REGS, H1_MASK),
	2: (H_FIELDS, KEPT, RELOAD, 1, H_FIELDS - 1, False, (WAIT,) * H_WAITS[1], ROT_WITH_REGS, HANDLER_MASK),
	3: (H_FIELDS, KEPT, RELOAD, 1, H_FIELDS - 1, False, (WAIT,) * H_WAITS[2], ROT_WITH_REGS, HANDLER_MASK),
	4: (2, KEPT, KEPT, 1, 0, False, SCRIPT_COUNT, ROT_WITH_REGS, HANDLER_MASK),
	5: (2, MADE_UP, KEPT, 2, 0, False, SCRIPT_COUNT, ROT_WITH_REGS, HANDLER_MASK),
	6: (1, MADE_UP, KEPT, 2, 0, False, SCRIPT_COUNT, ROT_WITH_REGS, HANDLER_MASK),
	7: (3, RELOAD, KEPT, 1, 1, False, SCRIPT_COUNT, ROT_WITH_REGS, HANDLER_MASK),
	8: (2, KEPT, MADE_UP, 1, 0, True, SCRIPT_COUNT, ROT_WITH_REGS, HANDLER_MASK),
	9: (1, KEPT, KEPT, 1, 0, False, SCRIPT_BLANK, ROT_WITH_REGS, HANDLER_MASK),
	10: (1, MADE_UP, KEPT, 1, 0, False, SCRIPT_BLANK_ZERO, ROT_WITH_REGS, HANDLER_MASK),
	11: (1, KEPT, RELOAD, 1, 0, False, SCRIPT_ROTATION, ROT_EACH, HANDLER_MASK),
	12: (1, KEPT, RELOAD, 1, 0, False, SCRIPT_ROTATION, ROT_WITH_REGS, HANDLER_MASK),
	13: (1, KEPT, RELOAD, 1, 0, False, SCRIPT_ROTATION, ROT_NONE, HANDLER_MASK),
	14: (2, KEPT, RELOAD, 1, 1, False, SCRIPT_EACH, ROT_WITH_REGS, HANDLER_MASK),
	# VDP_FRAME_ROTATION_SHOWN: with RBG0 on it is at each V-blank-in, with no rotation screen on it is none.
	15: (1, KEPT, RELOAD, 1, 0, False, SCRIPT_ROTATION, ROT_EACH, HANDLER_MASK),
	16: (1, KEPT, RELOAD, 1, 0, False, SCRIPT_ROTATION, ROT_NONE, HANDLER_MASK),
}
PHASE_NAMES = {1: "H1", 2: "H2", 3: "H3", 4: "C1 kept", 5: "C2 made up", 6: "C3 made up, short frames",
	7: "C4 reload", 8: "C5 interlaced", 9: "C6 in the blank, stays", 10: "C7 in the blank, goes on",
	11: "R1 each", 12: "R2 with the registers", 13: "R3 none",
	14: "R4 the registers with no frame ended", 15: "R5 shown, RBG0 on", 16: "R6 shown, no rotation screen"}


def s8(v):
	"""A signed byte."""
	v &= 0xFF
	return v - 0x100 if v & 0x80 else v


def step(count, fields, rule, late_fields, reload):
	"""The count at a V-blank-in (vdp_frame.h, vdp_frame_late_t)."""
	if count > 0:
		return count - 1
	if rule == MADE_UP:
		return count - 1 if (fields >= late_fields and count > -128) else count
	if rule == RELOAD:
		return reload
	return count


def stays(fields, rule, late_fields, reload):
	"""Whether the count stays at 0 at a V-blank-in."""
	if rule == MADE_UP:
		return fields < late_fields
	if rule == RELOAD:
		return reload == 0
	return True


def simulate(phase):
	"""What phase's readings must be: [(count, mask, rot)] a V-blank-in, [(before, returned, ins, outs, after)] a
	wait."""
	fields, late, late_i, late_fields, reload, interlaced, script, rotation, mask = PHASES[phase]
	rule = late_i if interlaced else late
	vbis, waits = [], []
	count = fields - 1
	rot = ROT_SENTINEL
	# A wait asks for the registers, and with them the rotation tables, at the next V-blank-in, whether it returns at
	# once or not (vdp_frame_wait).
	due = False

	def vbi(k):
		nonlocal count, rot, due
		if phase == EACH_PHASE:
			due = count <= 0
		count = step(count, fields, rule, late_fields, reload)
		if rotation == ROT_EACH or (rotation == ROT_WITH_REGS and due):
			rot = k
		due = False
		vbis.append((count, mask, rot))

	for index, op in enumerate(script):
		# main.c's rotation phases put the script's step, k + 1, in the table before each op; the others leave 0.
		k = index + 1 if phase in ROTATION_PHASES else 0
		if op > 0:
			for _n in range(op):
				vbi(k)
			continue
		in_blank = op in (IN_BLANK, IN_BLANK_ZERO)
		if in_blank:
			vbi(k)
		if op == IN_BLANK_ZERO:
			count = 0
		before = count
		due = True
		if count < 0:
			count = s8(count + fields)
			waits.append((before, 0, 0, 0, count))
			continue
		ins = 0 if (count == 0 and in_blank and stays(fields, rule, late_fields, reload)) else count + 1
		for _n in range(ins):
			vbi(k)
		count = fields - 1
		# The wait returns at the first V-blank-out after its V-blank-ins: from the display that is the last one's, one
		# a V-blank-in; from the V blank the blank's own V-blank-out comes first.
		waits.append((before, 1, ins, ins + (1 if in_blank else 0), count))
	if phase not in ROTATION_PHASES:
		# Outside the rotation phases the table's first longword is whatever the frame last sent: not judged.
		vbis = [(c, m, None) for c, m, _r in vbis]
	return vbis, waits


def parse_text(text):
	vbis, waits, dsta = {}, {}, None
	for line in text.splitlines():
		m = re.fullmatch(r"V (\d+) (-?\d+) (\d+) ([0-9A-F]{8})", line.strip())
		if m:
			vbis.setdefault(int(m[1]), []).append((int(m[2]), int(m[3]), int(m[4], 16)))
			continue
		m = re.fullmatch(r"W (\d+) (-?\d+) (\d) (\d+) (\d+) (-?\d+)", line.strip())
		if m:
			waits.setdefault(int(m[1]), []).append(tuple(int(m[k]) for k in range(2, 7)))
			continue
		m = re.fullmatch(r"D ([0-9A-F]{8}) ([0-9A-F]{8})", line.strip())
		if m:
			dsta = (int(m[1], 16), int(m[2], 16))
	return vbis, waits, dsta


def check_text(text):
	"""The readings against the model: [problems]."""
	problems = []
	vbis, waits, dsta = parse_text(text)
	for phase in PHASES:
		want_v, want_w = simulate(phase)
		got_v = [(c, m, None if want_v and want_v[0][2] is None else r) for c, m, r in vbis.get(phase, [])]
		got_w = waits.get(phase, [])
		name = PHASE_NAMES[phase]
		if got_w != want_w:
			problems.append(f"{name}: waits (count before, returned, V-blank-ins, V-blank-outs, count after) {got_w}, "
				f"the rule gives {want_w}")
		if got_v != want_v:
			first = next((k for k in range(max(len(got_v), len(want_v)))
				if k >= len(got_v) or k >= len(want_v) or got_v[k] != want_v[k]), 0)
			problems.append(f"{name}: V-blank-in {first} of {len(got_v)} (count, mask, rotation's first longword) "
				f"{got_v[first] if first < len(got_v) else 'none'}, the rule gives "
				f"{want_v[first] if first < len(want_v) else 'none'} ({len(want_v)} V-blank-ins)")
	if dsta is None:
		problems.append("no D line")
	else:
		waited, not_waited = dsta
		if waited & DSTA_LEVEL2:
			problems.append(f"the waited DMA: DSTA's level 2 bits {waited:04X} right after, not stopped")
		if not not_waited & DSTA_LEVEL2:
			problems.append("the DMA not waited for: DSTA's level 2 bits 0 right after, the probe sees no transfer")
	return problems


EVENT = re.compile(r"ev (\w+)(?: l=\d+)?(?: v=([0-9a-f]+))?(?: a=([0-9a-f]+) v=([0-9a-f]+))? m=([0-9a-f]+) mc=(\d+)")


def parse_events(path):
	"""[(kind, a, v, mc)]: kind "vbi", "vbo", or r/w with the size; a and v the address and value."""
	out = []
	with open(path, encoding="utf-8", errors="replace") as f:
		for line in f:
			m = EVENT.match(line)
			if not m:
				continue
			kind, vector, address, value, _pc, mc = m.groups()
			mc = int(mc)
			if kind == "irq" and vector is not None:
				v = int(vector, 16)
				if v == VBLANK_IN_VECTOR:
					out.append(("vbi", None, None, mc))
				elif v == VBLANK_OUT_VECTOR:
					out.append(("vbo", None, None, mc))
				continue
			if address is None:
				continue
			out.append((kind, int(address, 16) & ADDRESS_BITS, int(value, 16), mc))
	return out


def check_events(events):
	"""The hand-over phases' steps from the bus events: [problems]."""
	problems = []
	closes = [k for k, e in enumerate(events) if e[0] == "r4" and e[1] == MARK_CLOSE]
	vbis = [k for k, e in enumerate(events) if e[0] == "vbi"]
	# The phases: close marks no more than a frame's V-blank-ins apart.
	groups = []
	for c in closes:
		if groups and sum(1 for v in vbis if groups[-1][-1] < v < c) <= H_FIELDS:
			groups[-1].append(c)
		else:
			groups.append([c])
	# The hand-over phases come first; the count and rotation phases after them close frames too.
	groups = groups[:len(H_WAITS)]
	if [len(g) for g in groups] != list(H_WAITS):
		return [f"the hand-over phases: close marks in groups of {[len(g) for g in groups]}, main.c makes "
			f"{list(H_WAITS)}"]
	for phase, group in enumerate(groups, start=1):
		name = PHASE_NAMES[phase]
		after_last = [v for v in vbis if v > group[-1]][:H_FIELDS]
		window = [v for v in vbis if group[0] < v <= after_last[-1]] if len(after_last) == H_FIELDS else []
		if not window:
			problems.append(f"{name}: the events end before its last wait returns")
			continue
		for i, v in enumerate(window):
			nxt = next((w for w in vbis if w > v), len(events))
			vbo = next((k for k in range(v, nxt) if events[k][0] == "vbo"), None)
			if vbo is None:
				problems.append(f"{name}: V-blank-in {i} has no V-blank-out before the next")
				continue
			prev = window[i - 1] if i else max([w for w in vbis if w < v], default=0)
			due = any(prev < c < v for c in group)
			prev_vbo = max([k for k in range(prev, v) if events[k][0] == "vbo"], default=prev)
			list_due = any(prev_vbo < c < vbo for c in group)
			blank, display = range(v, vbo), range(vbo, nxt)
			regs = [k for k in range(v, nxt) if events[k][0].startswith("w")
				and VDP2_REGS <= events[k][1] < VDP2_REGS + 2 * VDP2_REGS_WORDS]
			afters = [k for k in blank if events[k][0] == "r4" and events[k][1] == MARK_AFTER]
			ists = [k for k in blank if events[k][0] == "w4" and events[k][1] == SCU_IST]
			fbcrs = [k for k in display if events[k][0] == "w2" and events[k][1] == VDP1_FBCR]
			lists = [k for k in display if events[k][0] == "r2" and events[k][1] == MARK_LIST]
			where = f"{name}: V-blank-in {i}"
			if due and phase in (1, 2):
				offsets = [events[k][1] - VDP2_REGS for k in regs]
				if offsets != list(range(0, 2 * VDP2_REGS_WORDS, 2)):
					problems.append(f"{where}, after a frame's end: {len(regs)} register writes, offsets "
						f"{' '.join(f'{o:03X}' for o in offsets[:6])}..., not 0x000 to 0x11E in order")
				elif not all(k in blank for k in regs):
					problems.append(f"{where}: register writes outside the V blank (to "
						f"{events[regs[-1]][3] - events[vbo][3]} cycles after the V-blank-out)")
			elif regs:
				problems.append(f"{where}: {len(regs)} register writes, " +
					("H3 sends none" if phase == 3 else "with no frame's end before it"))
			if len(afters) != 1:
				problems.append(f"{where}: {len(afters)} callbacks in the V blank, not 1")
			elif regs and regs[-1] > afters[0]:
				problems.append(f"{where}: the callback before the registers' last write")
			if phase == 1:
				mine = [k for k in ists if afters and k > afters[0] and events[k][2] == H1_IST]
				if len(mine) != 1:
					problems.append(f"{where}: {len(mine)} IST writes of {H1_IST:08X} after the callback, in the V blank")
			elif any(events[k][2] == H1_IST for k in ists):
				problems.append(f"{where}: an IST write of {H1_IST:08X}, which this phase doesn't ask for")
			if phase in (1, 2):
				if not fbcrs:
					problems.append(f"{where}: no FBCR write after its V-blank-out")
				elif events[fbcrs[0]][3] - events[vbo][3] >= LINE_CYCLES:
					problems.append(f"{where}: FBCR written {events[fbcrs[0]][3] - events[vbo][3]} cycles after the "
						f"V-blank-out, past the first H-blank-in ({LINE_CYCLES})")
			elif fbcrs:
				problems.append(f"{where}: an FBCR write, which H3 doesn't ask for")
			if list_due:
				if len(lists) != 1:
					problems.append(f"{where}: {len(lists)} lists at the V-blank-out after a frame's end, not 1")
				elif fbcrs and lists[0] < fbcrs[0]:
					problems.append(f"{where}: the list before FBCR")
			elif lists:
				problems.append(f"{where}: a list at a V-blank-out with no frame's end before it")
	return problems


def run_disc(run, out, base, disc):
	"""(the master's text, the events' path), or (None, a reason)."""
	cue = out / f"{disc}.cue"
	if not cue.is_file():
		return None, f"{cue} not found"
	sci_file = base / f"{disc}-sci-out.txt"
	events_file = base / f"{disc}-events.txt"
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(sci_file),
		f"--events={EVENTS_FROM}-{EVENTS_TO}"]
	with open(events_file, "w", encoding="utf-8") as ev:
		r = subprocess.run(cmd, stdout=ev, stderr=subprocess.PIPE, text=True)
	if r.returncode != 0:
		return None, f"exit {r.returncode}\n{r.stderr[-2000:]}"
	try:
		sci = parse_sci_out(sci_file)
	except (ValueError, OSError) as e:
		return None, str(e)
	text = bytes(b for (_frame, cpu, _cycle, b) in sci if cpu == "master").decode("ascii", errors="replace")
	if "done" not in text.splitlines():
		return None, f"the program did not reach its end\n{text[-200:]}"
	return (text, events_file), None


def judge(run, out, base, disc):
	"""[problems] of one disc."""
	result, reason = run_disc(run, out, base, disc)
	if result is None:
		return None, reason
	text, events_file = result
	return check_text(text) + check_events(parse_events(events_file)), None


def main():
	parser = argparse.ArgumentParser(description="Janus's vdp_frame on the native emulator (#582).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	group = parser.add_mutually_exclusive_group()
	group.add_argument("--control", choices=CONTROLS, help="run this control alone: it must fail")
	group.add_argument("--controls", action="store_true", help="the disc and then every control")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"vdp_frame.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("vdp_frame.py: --sci-out and --events are the native emulator's (chevoz_headless)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-vdp_frame-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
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
		project = Path(__file__).resolve().parent / "vdp_frame"
		print(f"sdk: {sdk}")

		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		out = base / "build"
		configure = [cmake, "-S", str(project), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1

		discs = [] if args.control else [DISC]
		if args.control:
			discs.append(f"{DISC}_{args.control}")
		elif args.controls:
			discs += [f"{DISC}_{name}" for name in CONTROLS]
		for disc in discs:
			cmd = [cmake, "--build", str(out), "--target", f"{disc}_disc"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		failed = 0
		for disc in discs:
			problems, reason = judge(run, out, base, disc)
			if problems is None:
				print(f"FAIL {disc}: {reason}")
				failed += 1
			elif disc == DISC:
				for problem in problems:
					print(f"DIFF {problem}")
				print(f"{'FAIL' if problems else 'ok  '} {disc}: {len(PHASES)} phases, {len(problems)} differences")
				failed += bool(problems)
			else:
				print(f"{'ok  ' if problems else 'FAIL'} control {disc[len(DISC) + 1:]}: "
					+ (f"{len(problems)} differences, the first: {problems[0]}" if problems else "nothing differs"))
				failed += not problems
		if failed:
			print(f"FAIL {failed} of {len(discs)}")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
