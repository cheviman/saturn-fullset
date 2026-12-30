#!/usr/bin/env python3
"""
Name:         dual.py
Description:  Runs libmic3d's test disc on both SH-2's (sdk/tests/mic3d/dual.c; its scene, steps and record in
              dual.h) and checks the record: the done marker, the steps' order, ticks, divisor, the hashes of
              the VDP1 VRAM each step's two frames leave (equal, or not on --stale), the last step's hash
              against FNV-1a over the dump's VDP1 VRAM, the split's speedup, and the two hashes the console's
              photo is compared with (against the console's own with --console). --costs prints what the split's
              hand-off cost (mic3d_dual_costs), and --pad and --points check its controls (mic3d_dual_costs_pad and
              mic3d_dual_costs_points).
Version:      0.7.1
Created:      27-11-2026
Modified:     30-12-2026 (0.7.1: --console waits for the console while its photo is of other lists, #1256),
              24-12-2026 (0.7.0: --shared, #1014),
              24-12-2026 (0.6.0: --points, #1003),
              24-12-2026 (0.5.1: --pad counts a pad a job, not a start, #600),
              24-12-2026 (0.5.0: --deferred, #884),
              24-12-2026 (0.4.0: --costs and --pad read mic3d_dual_costs' record, #600),
              24-12-2026 (0.3.2: --console's help takes the build and the date from beside CONSOLE, #601),
              16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
              08-12-2026
Author:       Sebastian Toyos

Why it is built this way: the disc draws DUAL_GRIDS grids of DUAL_GRID x DUAL_GRID points, lit by one light,
at DUAL_STEPS angles, each step twice (the master alone, then split), and writes its record in VDP2 VRAM bank
B0 (dual.h's DUAL_RECORD_OFFSET). The checks read that record from the dump's vdp2-vram.bin and compare it
against the dump's vdp1-vram.bin: the hashes must be equal between the two frames of a step (the split must
draw the same scene), and the last step's second frame's hash must equal FNV-1a over the dump's VDP1 VRAM
(the disc's hash is the one this script computes). The times are read step by step: the split's master ticks
against the master alone's, and the slave's ticks for its jobs. --stale runs the control disc
(mic3d_dual_stale), whose slave doesn't purge its job: the hashes must differ in at least one step (the slave
works out its half of the points from the job its cache kept), as on the console (0 of 32 steps equal, SAROO,
28-11-2026); every step's lists equal is a failure, an emulator whose cache doesn't hold data (#116). With --stale
the slave's ticks may be 0: on the console its time was 0 us in 15 of the 32 steps (docs/decisions.md). The two
hashes the console's photo is compared with (dual.h's DUAL_S_HASH_ALONE, step 0's master-alone hash, and FNV-1a
over every step's master-alone hash) are printed as info:. --console checks them against the console's run
(CONSOLE, built at CONSOLE_BUILD): those discs came after #381 moved the clear polygon's first row
into the lists; a disc whose libmic3d or clear polygon draws other lists isn't compared: while the photo is older
than the lists (CONSOLE_OUTDATED) other hashes end the run as waiting for the console, 77, neither passed nor failed
(any other check that fails still ends it 1).

--deferred runs mic3d_dual_turned (#884), whose unlit Gouraud faces only the master can turn: it prints how many of the
slave's faces a frame are left to it, and the split's time isn't judged. --shared runs mic3d_dual_cut or
mic3d_dual_pieces, whose faces are cut or drawn as pieces (#1014): the slave must leave none, and the split be the times
faster given at least.

--costs reads what mic3d_dual_costs writes after the record (dual.h's DUAL_W_COSTS and DUAL_W_PURGE, #328) and prints
it by step and as page 1 does, a step's mean with page 1's integer divisions. --pad is its control's check, on
mic3d_dual_costs_pad, whose slave holds each job DUAL_PAD_TICKS longer once the master waits for it: it also runs the
mic3d_dual_costs.cue beside the disc given, and the wait must have grown by the pads' ticks (the slave's jobs a step
times DUAL_PAD_TICKS) within PAD_TOLERANCE, with the master's own work moved no more than its work alone is, whose
code is the same, but for OWN_TOLERANCE. The split isn't faster there, so that check is left out. Given
mic3d_dual_costs.cue itself, --pad must fail: nothing grew.

--points is the check of the master's other wait, for the slave's points of a mesh, which libmic3d does itself (#1003), on
mic3d_dual_costs_points, whose slave works its points out twice. Against mic3d_dual_costs.cue, the wait must have grown,
and by what the slave's own time grew, within POINTS_TOLERANCE, and the master's own work moved no more than --pad lets
it. A wait that isn't counted shows as own work, so it fails both.

    py sdk/tests/mic3d/dual.py <mic3d_dual.cue> [--stale] [--deferred] [--shared TIMES] [--console] [--out FOLDER]
        [emulator options]
    py sdk/tests/mic3d/dual.py <mic3d_dual_costs.cue> --costs [--out FOLDER] [emulator options]
    py sdk/tests/mic3d/dual.py <mic3d_dual_costs_pad.cue> --pad [--out FOLDER] [emulator options]
    py sdk/tests/mic3d/dual.py <mic3d_dual_costs_points.cue> --points [--out FOLDER] [emulator options]
"""

import argparse
import re
import shutil
import struct
import sys
import tempfile
from pathlib import Path

# framecheck and frt_perf are in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import framecheck
from frt_perf import CLOCK_HZ

# The console's first and fold hash from the photos of page 1 (SAROO, CONSOLE_DATE, SD folders "K-111 mic3ddual
# 904837a" and "R-49 dualstale 904837a", docs/decisions.md), by disc: mic3d_dual and, with --stale,
# mic3d_dual_stale, both built at CONSOLE_BUILD (#49, #328). The first run's, at 932bde8 (28-11-2026), were 37700DFE
# 3CFD5AAC and 32D4AE93 324F82F0, before #136, #137, #142 and #381 changed the lists.
# //? mic3d_dual_stale's pair is that build's: since #928 and #931 (21-12-2026) the native gives A6174C1A AC6E7D26 for the
# disc of today, still different in 32 of 32 steps, and the console hasn't run it.
# The commit those discs were built at and the day of the run, for --console's help: what changes CONSOLE changes these.
# 904837ad is 83546f08 of before #661's rewrite of the history, as #49, #328 and #601 name it.
# //? CONSOLE_OUTDATED says why the photo's hashes can't be today's (#1256): None once CONSOLE is of today's lists.
CONSOLE_BUILD = "904837ad"
CONSOLE_DATE = "08-12-2026"
CONSOLE = {False: (0x8495AA7A, 0xE476C468), True: (0x4F578417, 0xC73AA111)}
CONSOLE_OUTDATED = ("since #1174 (29-12-2026) each face's CMDCTRL in these discs' lists is a jump assign (1004H, not "
	"0004H), as libmic3d now writes it")
# The end of a run that waits for the console: ctest's usual SKIP_RETURN_CODE, apart from passed (0) and failed (1).
EXIT_WAITING = 77

# A Janus disc reaches its program near frame 855 with the US BIOS; on the native the steps with their hashes
# are done well before this.
FRAMES = 2580

# --pad: the disc the control is compared with, beside it in the build.
COSTS_CUE = "mic3d_dual_costs.cue"
# How near the wait's growth must be to the pads' ticks (#600): what isn't the pad is the slave's poll of the master's
# wait, at most DUAL_PAD_POLL_TICKS a job, 0.32% of it.
PAD_TOLERANCE = 0.01
# --points: how near the wait's growth must be to the slave's (#1003). The slave's time has its poll of the master's go
# too, and the two CPUs share the bus.
POINTS_TOLERANCE = 0.05
# What the master's own work may move past its work alone, as a part of itself: the two discs' code falls in other
# cache lines, which moves the two apart by 0.1% on the console and 0.2% on the native (08-12-2026, docs/decisions.md).
OWN_TOLERANCE = 0.01

# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000


def read_header(header):
	"""The DUAL_ defines of dual.h as a dict, resolving integer expressions of other macros. Values that are
	not integer expressions (C float literals like 0.6f, #115's scene parameters) are skipped: the checks
	only read the integer macros. Raises ValueError only for a cycle."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	for line in text.splitlines():
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(r'#define\s+(DUAL_\w+)\s+(.*)', line)
		if match:
			name = match.group(1)
			value = match.group(2).strip()
			if value:
				raw[name] = value

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name not in raw:
			raise ValueError(f"{name} not in {header}")
		value = raw[name]
		value = re.sub(r'(?<=[0-9A-Fa-f])UL\b', '', value)
		if value.startswith("(") and value.endswith(")"):
			inner = value[1:-1]
			def repl(m):
				return str(resolve(m.group(0), depth + 1))
			inner = re.sub(r'DUAL_\w+', repl, inner)
			return eval(inner, {"__builtins__": {}}, {})
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		if re.match(r'^\d+$', value):
			return int(value)
		if re.match(r'^DUAL_\w+$', value):
			return resolve(value, depth + 1)
		raise ValueError(f"not an integer expression: {name} = {value}")

	entries = {}
	for name in raw:
		try:
			entries[name] = resolve(name)
		except ValueError:
			# A C float literal (0.6f) or other non-integer value: the checks don't read it.
			pass
	return entries


def fnv1a(data, h):
	for b in data:
		h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
	return h


def ticks_us(ticks, div, clock):
	"""cpu_perf_ticks_us: FRT ticks to the nearest microsecond."""
	hz = CLOCK_HZ[clock]
	return (ticks * (8 << (2 * div)) * 1000000 + hz // 2) // hz


def costs_read(vram2, h):
	"""mic3d_dual_costs' figures: each step's costs (dual.h's DUAL_C_*) with its master's ticks alone and split, their
	sums, and the mesh purge's ticks."""
	words = h["DUAL_W_PURGE"] + 1
	off = h["DUAL_RECORD_OFFSET"]
	w = struct.unpack(f">{words}I", vram2[off:off + words * 4])
	steps = []
	for k in range(h["DUAL_STEPS"]):
		c = w[h["DUAL_W_COSTS"] + k * h["DUAL_COSTS_WORDS"]:][:h["DUAL_COSTS_WORDS"]]
		s = w[h["DUAL_W_STEP"] + k * h["DUAL_STEP_WORDS"]:][:h["DUAL_STEP_WORDS"]]
		steps.append({"wait": c[h["DUAL_C_WAIT"]], "master purge": c[h["DUAL_C_MASTER_PURGE"]],
			"slave purge": c[h["DUAL_C_SLAVE_PURGE"]], "start": c[h["DUAL_C_START"]], "starts": c[h["DUAL_C_STARTS"]],
			"jobs": c[h["DUAL_C_JOBS"]],
			"slave": s[h["DUAL_S_SLAVE_SPLIT"]], "alone": s[h["DUAL_S_MASTER_ALONE"]], "split": s[h["DUAL_S_MASTER_SPLIT"]]})
	return {"steps": steps, "sums": {name: sum(s[name] for s in steps) for name in steps[0]},
		"purge": w[h["DUAL_W_PURGE"]], "clock": w[h["DUAL_W_CLOCK"]],
		"div": w[h["DUAL_W_STEP"] + h["DUAL_S_CLOCK_DIV"]]}


def costs_print(costs, h):
	"""The costs by step and as page 1 shows them. Returns False when the disc wrote none: every job has a start, and a
	program that isn't mic3d_dual_costs leaves the words after the record alone."""
	n = h["DUAL_STEPS"]
	if any(not 1 <= s["starts"] <= s["jobs"] <= 0xFFFF or s["start"] == 0 or s["wait"] > s["split"] for s in costs["steps"]):
		print("FAIL: a step without the slave's starts, or with more wait than time: not a costs disc")
		return False

	def us(ticks):
		return ticks_us(ticks, costs["div"], costs["clock"])

	print("info: step, in us (FRT ticks): wait, master purge, slave purge, starts' time; starts, jobs")
	for k, s in enumerate(costs["steps"]):
		print(f"info: {k:4} " + " ".join(f"{us(s[c]):6} ({s[c]:5})" for c in ("wait", "master purge", "slave purge", "start"))
			+ f" {s['starts']:3} {s['jobs']:3}")
	sums = costs["sums"]
	print(f"info: all  " + " ".join(f"{us(sums[c]):6} ({sums[c]:5})" for c in ("wait", "master purge", "slave purge", "start"))
		+ f" {sums['starts']:3} {sums['jobs']:3}")
	x100 = sums["start"] * 100 // sums["starts"]
	print("info: page 1, a step:")
	print(f"info:   master wait:  {us(sums['wait'] // n)} us")
	print(f"info:   master own:   {us((sums['split'] - sums['wait']) // n)} us")
	print(f"info:   job purges m/s: {us(sums['master purge'] // n)} {us(sums['slave purge'] // n)} us")
	print(f"info:   slave starts: {sums['starts'] // n} a step")
	print(f"info:   a start:      {x100 // 100}.{x100 % 100:02} ticks")
	print(f"info:   mesh purge:   {costs['purge']} ticks")
	return True


def control_check(control, base, h, points):
	"""A control against the costs disc: the wait's growth is the pads' time, or with points the slave's own growth, and
	the master's own work moves as its work alone does."""
	good = True
	if (control["clock"], control["div"]) != (base["clock"], base["div"]):
		print("FAIL: the two discs count with other clocks")
		return False
	n = h["DUAL_STEPS"]

	def us(ticks):
		return ticks * (8 << (2 * control["div"])) * 1000000 / CLOCK_HZ[control["clock"]] / n

	grown = control["sums"]["wait"] - base["sums"]["wait"]
	text = f"the wait {us(base['sums']['wait']):.0f} -> {us(control['sums']['wait']):.0f} us a step, {us(grown):+.0f} against "
	if points:
		want = control["sums"]["slave"] - base["sums"]["slave"]
		tolerance = POINTS_TOLERANCE
		text += f"the slave's {us(want):+.0f}"
	else:
		# A pad a job, not a start: the slave counts no start for a job it takes before the notification (#992).
		want = control["sums"]["jobs"] * h["DUAL_PAD_TICKS"]
		tolerance = PAD_TOLERANCE
		text += f"the {control['sums']['jobs'] / n:g} pads' {us(want):.0f}"
	if want <= 0 or abs(grown - want) > tolerance * want:
		print(f"FAIL: {text}")
		good = False
	else:
		print(f"ok: {text} ({100 * (grown - want) / want:+.2f}%)")

	own_base = base["sums"]["split"] - base["sums"]["wait"]
	own = control["sums"]["split"] - control["sums"]["wait"] - own_base
	alone = control["sums"]["alone"] - base["sums"]["alone"]
	text = (f"the master's own work {us(own_base):.0f} us {us(own):+.0f}, its work alone {us(alone):+.0f}: "
		f"{us(own - alone):+.0f} apart")
	if abs(own - alone) > OWN_TOLERANCE * own_base:
		print(f"FAIL: {text}, more than {100 * OWN_TOLERANCE:.0f}%")
		good = False
	else:
		print(f"ok: {text}")
	return good


def main():
	parser = argparse.ArgumentParser(description="libmic3d's test disc on both SH-2's: the record's checks against the dump's VDP1 VRAM.")
	parser.add_argument("cue", help="the mic3d_dual.cue (or mic3d_dual_stale.cue with --stale)")
	parser.add_argument("--stale", action="store_true", help="run the control disc, whose slave doesn't purge its job")
	parser.add_argument("--deferred", action="store_true",
		help="mic3d_dual_turned.cue: the faces the slave leaves to the master")
	parser.add_argument("--shared", type=float, metavar="TIMES",
		help="mic3d_dual_cut.cue or mic3d_dual_pieces.cue: no face left to the master, and the split TIMES faster")
	parser.add_argument("--console", action="store_true",
		help=f"check the first and fold hashes against the console's ({CONSOLE_DATE}, discs built at {CONSOLE_BUILD})")
	parser.add_argument("--costs", action="store_true", help="mic3d_dual_costs.cue: also print the split's hand-off costs")
	parser.add_argument("--pad", action="store_true",
		help=f"mic3d_dual_costs_pad.cue: check the pads against the {COSTS_CUE} beside it")
	parser.add_argument("--points", action="store_true",
		help=f"mic3d_dual_costs_points.cue: check the slave's points worked twice against the {COSTS_CUE} beside it")
	parser.add_argument("--out", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if args.stale + bool(args.costs) + args.pad + args.points > 1:
		parser.error("--stale, --costs, --pad and --points are each another disc's")
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dual: {e}")
		return 2
	print(f"emulator: {run}")

	cue = Path(args.cue).resolve()
	if not cue.is_file():
		print(f"not found: {cue}")
		return 1

	script_dir = Path(__file__).resolve().parent
	header = script_dir / "dual.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	base = Path(args.out).resolve() if args.out else Path(tempfile.mkdtemp(prefix="janus-dual-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		out = base / "frame.png"
		dump_dir = base / "dump"
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out, None, dump_dir, extra_args=[])
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 1

		vram2_path = dump_dir / "vdp2-vram.bin"
		if not vram2_path.is_file():
			print(f"FAIL: no vdp2-vram.bin in the dump")
			return 1
		vram2 = vram2_path.read_bytes()
		if len(vram2) != VDP2_VRAM_SIZE:
			print(f"FAIL: vdp2-vram.bin is {len(vram2)} bytes, not {VDP2_VRAM_SIZE}")
			return 1

		off = h["DUAL_RECORD_OFFSET"]
		rec_words = h["DUAL_RECORD_WORDS"]
		raw = vram2[off:off + rec_words * 4]
		if len(raw) != rec_words * 4:
			print(f"FAIL: record at 0x{off:05X} is {len(raw)} bytes, not {rec_words * 4}")
			return 1
		w = struct.unpack(f">{rec_words}I", raw)

		failed = False

		# Check 1: the done marker, DUAL_W_STEPS, DUAL_W_CLOCK.
		done = w[h["DUAL_W_DONE"]]
		if done != h["DUAL_DONE"]:
			print(f"FAIL: no DUAL_DONE at DUAL_W_DONE (0x{done:08X}): the program never got there in {FRAMES} frames")
			return 1
		steps = w[h["DUAL_W_STEPS"]]
		clock = w[h["DUAL_W_CLOCK"]]
		if steps != h["DUAL_STEPS"]:
			print(f"FAIL: DUAL_W_STEPS {steps}, not {h['DUAL_STEPS']}")
			failed = True
		else:
			print(f"ok: DUAL_W_STEPS {steps}")
		if clock > 3:
			print(f"FAIL: DUAL_W_CLOCK {clock}, not 0..3")
			failed = True
		else:
			print(f"ok: DUAL_W_CLOCK {clock}")

		# Check 2: every step's order, ticks, divisor.
		step_bad = []
		for k in range(h["DUAL_STEPS"]):
			s = w[h["DUAL_W_STEP"] + k * h["DUAL_STEP_WORDS"]:][:h["DUAL_STEP_WORDS"]]
			order = s[h["DUAL_S_ORDER"]]
			alone = s[h["DUAL_S_MASTER_ALONE"]]
			split = s[h["DUAL_S_MASTER_SPLIT"]]
			slave = s[h["DUAL_S_SLAVE_SPLIT"]]
			div = s[h["DUAL_S_CLOCK_DIV"]]
			want = h["DUAL_ORDER_MASTER_FIRST"] if k % 2 == 0 else h["DUAL_ORDER_SPLIT_FIRST"]
			if order != want:
				step_bad.append(f"step {k}: order {order}, expected {want}")
			if alone == 0 or split == 0 or (slave == 0 and not args.stale):
				step_bad.append(f"step {k}: ticks alone {alone} split {split} slave {slave}")
			if div > 3:
				step_bad.append(f"step {k}: divisor {div}, not 0..3")
		if step_bad:
			for p in step_bad[:20]:
				print(f"FAIL: {p}")
			failed = True
		else:
			print(f"ok: {h['DUAL_STEPS']} steps: order, ticks, divisor")

		# Check 3: every step's two hashes equal (or not, with --stale).
		hash_bad = []
		stale_diff = 0
		for k in range(h["DUAL_STEPS"]):
			s = w[h["DUAL_W_STEP"] + k * h["DUAL_STEP_WORDS"]:][:h["DUAL_STEP_WORDS"]]
			ha = s[h["DUAL_S_HASH_ALONE"]]
			hs = s[h["DUAL_S_HASH_SPLIT"]]
			if args.stale:
				if ha != hs:
					stale_diff += 1
			elif ha != hs:
				hash_bad.append(f"step {k}: hashes differ, alone 0x{ha:08X} split 0x{hs:08X}")
		if args.stale:
			if stale_diff == 0:
				print(f"FAIL: every step's lists are equal: the slave's cache didn't keep the stale job (#116)")
				failed = True
			else:
				print(f"ok: the stale job changes {stale_diff} of {h['DUAL_STEPS']} steps' lists")
		elif hash_bad:
			for p in hash_bad[:20]:
				print(f"FAIL: {p}")
			failed = True
		else:
			print(f"ok: {h['DUAL_STEPS']} steps: hashes equal")

		# Check 4: the last step's second frame's hash equals FNV-1a over the dump's VDP1 VRAM.
		vram1_path = dump_dir / "vdp1-vram.bin"
		if not vram1_path.is_file():
			print(f"FAIL: no vdp1-vram.bin in the dump")
			failed = True
		else:
			vram1 = vram1_path.read_bytes()
			last_k = h["DUAL_STEPS"] - 1
			last_s = w[h["DUAL_W_STEP"] + last_k * h["DUAL_STEP_WORDS"]:][:h["DUAL_STEP_WORDS"]]
			last_order = last_s[h["DUAL_S_ORDER"]]
			last_ha = last_s[h["DUAL_S_HASH_ALONE"]]
			last_hs = last_s[h["DUAL_S_HASH_SPLIT"]]
			# The last step's second frame is the one VDP1 VRAM holds: split on an even step, the master alone
			# on an odd one.
			disc = last_hs if last_order == h["DUAL_ORDER_MASTER_FIRST"] else last_ha
			mine = fnv1a(vram1[h["DUAL_LIGHT_GST_VRAM"]:h["DUAL_LIGHT_GST_VRAM"] + h["DUAL_GST_BYTES"]],
				fnv1a(vram1[:h["DUAL_CMDT_BYTES"]], h["DUAL_FNV_OFFSET"]))
			if disc != mine:
				print(f"FAIL: the last step's hash 0x{disc:08X} is not FNV-1a over the dump's VDP1 VRAM, 0x{mine:08X}")
				failed = True
			else:
				print(f"ok: the last step's hash 0x{disc:08X} equals FNV-1a over the dump's VDP1 VRAM")

		# Check 5: the times: the split's speedup, and the means in microseconds.
		faster = 0
		sum_alone = 0
		sum_split = 0
		sum_slave = 0
		for k in range(h["DUAL_STEPS"]):
			s = w[h["DUAL_W_STEP"] + k * h["DUAL_STEP_WORDS"]:][:h["DUAL_STEP_WORDS"]]
			alone = s[h["DUAL_S_MASTER_ALONE"]]
			split = s[h["DUAL_S_MASTER_SPLIT"]]
			slave = s[h["DUAL_S_SLAVE_SPLIT"]]
			if split < alone:
				faster += 1
			sum_alone += alone
			sum_split += split
			sum_slave += slave
		if args.deferred or args.shared is not None:
			# The scenes of #884: what split saves in one left to the master is what is read, whatever it is.
			deferred, joined = struct.unpack_from(">2I", vram2, off + h["DUAL_W_DEFERRED"] * 4)
			print(f"info: the slave left {deferred / h['DUAL_STEPS']:.1f} faces a frame to the master and worked out "
				f"{joined / h['DUAL_STEPS']:.1f} commands; split faster in {faster} of {h['DUAL_STEPS']} steps")
			if args.deferred and deferred == 0:
				print("FAIL: no face left to the master")
				failed = True
			if args.shared is not None and deferred != 0:
				print("FAIL: faces left to the master")
				failed = True
			if args.shared is not None and sum_alone < args.shared * sum_split:
				print(f"FAIL: split less than {args.shared} times faster")
				failed = True
		elif not args.stale and not args.pad and not args.points:
			if faster * 4 < h["DUAL_STEPS"] * 3:
				print(f"FAIL: split faster in only {faster} of {h['DUAL_STEPS']} steps")
				failed = True
			else:
				print(f"ok: split faster in {faster} of {h['DUAL_STEPS']} steps")
		# Microseconds from ticks: ticks * (8 << (2 * div)) * 1000000 / CLOCK_HZ[clock].
		# The divisor is the same for every step (both phi/8, cpu_init.c and cpu_dual.c's _slave_init).
		div0 = w[h["DUAL_W_STEP"] + h["DUAL_S_CLOCK_DIV"]]
		scale = (8 << (2 * div0)) * 1000000
		hz = CLOCK_HZ[clock]
		mean_alone = sum_alone * scale / (h["DUAL_STEPS"] * hz)
		mean_split = sum_split * scale / (h["DUAL_STEPS"] * hz)
		mean_slave = sum_slave * scale / (h["DUAL_STEPS"] * hz)
		speedup = mean_alone / mean_split if mean_split else 0.0
		print(f"ok: means (us): master alone {mean_alone:.1f}, split master {mean_split:.1f}, slave {mean_slave:.1f}, speedup {speedup:.2f}")

		waiting = False

		# Check 6: the two hashes the console's photo is compared with.
		first_hash = w[h["DUAL_W_STEP"] + h["DUAL_S_HASH_ALONE"]]
		fold = h["DUAL_FNV_OFFSET"]
		for k in range(h["DUAL_STEPS"]):
			s = w[h["DUAL_W_STEP"] + k * h["DUAL_STEP_WORDS"]:][:h["DUAL_STEP_WORDS"]]
			ha = s[h["DUAL_S_HASH_ALONE"]]
			# Each hash as its four bytes high byte first, in step order.
			fold = fnv1a(ha.to_bytes(4, "big"), fold)
		print(f"info: first hash {first_hash:08X}, fold hash {fold:08X}")
		if args.console:
			console_first, console_fold = CONSOLE[args.stale]
			differs = first_hash != console_first or fold != console_fold
			if differs and CONSOLE_OUTDATED:
				print(f"WAITING for the console: first hash 0x{first_hash:08X}, fold hash 0x{fold:08X}; its photo of "
					f"{CONSOLE_DATE}, discs built at {CONSOLE_BUILD}, has 0x{console_first:08X} 0x{console_fold:08X} of other "
					f"lists: {CONSOLE_OUTDATED}")
				waiting = True
			elif differs:
				print(f"FAIL: first hash 0x{first_hash:08X} or fold hash 0x{fold:08X} differs from the console's 0x{console_first:08X} 0x{console_fold:08X}")
				failed = True
			else:
				print(f"ok: first hash and fold hash match the console's")

		# Check 7: the split's hand-off, and its controls.
		if args.costs or args.pad or args.points:
			costs = costs_read(vram2, h)
			if not costs_print(costs, h):
				failed = True
			elif args.pad or args.points:
				base_cue = cue.with_name(COSTS_CUE)
				if not base_cue.is_file():
					print(f"FAIL: not found: {base_cue}")
					return 1
				base_dump = base / "costs-dump"
				code, lines, stderr = framecheck.run_emulator(run, base_cue, FRAMES, base / "costs.png", None, base_dump,
					extra_args=[])
				if code not in (0, 1) or not (base_dump / "vdp2-vram.bin").is_file():
					print(f"FAIL: {run.kind} on {base_cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
						+ f"\n{stderr[-2000:]}")
					return 1
				base_vram2 = (base_dump / "vdp2-vram.bin").read_bytes()
				(base_done,) = struct.unpack_from(">I", base_vram2, off + h["DUAL_W_DONE"] * 4)
				print(f"info: {base_cue.name}:")
				if base_done != h["DUAL_DONE"]:
					print(f"FAIL: {base_cue.name} never got to the end of its record in {FRAMES} frames")
					failed = True
				else:
					base_costs = costs_read(base_vram2, h)
					if not costs_print(base_costs, h) or not control_check(costs, base_costs, h, args.points):
						failed = True

		if failed:
			print("dual: checks failed")
			return 1
		if waiting:
			print("dual: waiting for the console")
			return EXIT_WAITING
		print("dual: passed")
		return 0
	finally:
		if not args.out:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
