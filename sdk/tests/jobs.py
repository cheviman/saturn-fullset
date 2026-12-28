#!/usr/bin/env python3
"""
Name:         jobs.py
Description:  Builds sdk/tests/jobs and runs its disc on the native emulator (issue #49): the program does a
              workload through Janus's job system (cpu/job.h) the master alone, with the slave, and with the slave
              and the SCU DSP, whose program satdsp assembles, and this script checks what each way left against
              its own model of the workload, each worker's part, the times, what the slave runs while the master is
              away from the job system (#976), and the SCU DSP as the emulator's debugging face shows it: its
              program, its trace and its state at a breakpoint.
Version:      0.2.1
Created:      29-11-2026
Modified:     28-12-2026 (0.2.1: a DMA's wait takes the turns the bus makes it, #1114),
              22-12-2026 (0.2.0: the master away, and --control depth, #976),
              16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #49): the reference is external. The results each way must leave are worked out
here from jobs.h's numbers (the points, each step's matrix, the sums of products kept to 32 bits), not taken from
the disc's own master-alone run, so the three ways are checked against the arithmetic and not against each other.
The DSP's program in the dump is checked against the words satdsp gives for transform.dsp, the trace against that
program command by command, and the data RAM at the breakpoint against the matrix the model gives.

The controls are the two discs built with one of the job system's cache purges left out (jobs/CMakeLists.txt):
--control arg runs the one whose slave doesn't purge a job's argument block, and --control out the one whose master
doesn't purge what a job wrote; the coherence probes must then fail as jobs.h says, and the run exits 0 when they
did. An emulator whose cache holds no data can't fail them: against it the controls fail.

The master away (#976): what the slave must have run, and in which order, is worked out here from cpu/job.h's rule (a
job only the slave may run is handed to it at its post, one either SH-2 may run while the slave holds fewer than two).
--control depth runs the disc whose job system holds every job to the two, as it did before #976: its slave must have
run two jobs in every case, and the run exits 0 when it did.

The times are the native's: the slave's way must beat the master alone in most steps there. The DSP's way is
printed and not judged: the native runs a DSP program whole at the write that starts it, in no time, so there the
DSP takes every job; the console's times are the ones that say what the DSP adds (docs/decisions.md).

    py sdk/tests/jobs.py <repository's build of the sdk> [--control arg|out|depth] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first cmake
on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the environment
overrides it.
"""

import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from frt_perf import CLOCK_HZ, read_cache

# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The program has run by then: a Janus disc reaches main() near frame 855 with the US BIOS, and the probes and
# the 26 steps take under a hundred frames more.
FRAMES = 1680

# The SCU DSP's program RAM and data RAM, in words (SCU User's Manual 4.1, p. 76).
DSP_PROGRAM_WORDS = 256
DSP_RAM_PAGE_WORDS = 64
# END (Figure 4.12, p. 156), the last command of a run of transform.dsp.
DSP_END = 0xF0000000
# JMP, the top 4 bits of a command; its address is the low 8 (Figure 4.12, p. 156).
DSP_JMP = 0xD
# The trace's lines asked for: more than a block's commands, a few runs of the program.
TRACE_LINES = 2000
# The breakpoint's files the emulator writes (emu/src/headless/scu_dsp_out.h's SCU_DSP_BREAK_FILES).
BREAK_FILES = 16
# The parameters' place in the DSP's data RAM (transform.dsp): page 3, the blocks' word and the page of the matrix.
DSP_PARAMS_PAGE = 3
DSP_PARAM_BLOCKS = 2
DSP_MATRIX_PAGE = 2
# The jobs the slave holds when it is handed one either SH-2 may run (cpu/job.h).
SLAVE_DEPTH = 2
# The share of the steps the slave's way must be faster in: more than a coin's.
FASTER_NUM = 3
FASTER_DEN = 4

MASK32 = 0xFFFFFFFF


def read_header(header):
	"""The JOBS_ defines of jobs.h as a dict: the integer ones, names resolved, and JOBS_ORDERS and JOBS_AWAY_LIST
	as lists of rows. Raises ValueError naming what is missing."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	for line in text.splitlines():
		line = re.sub(r"//.*", "", line)
		line = re.sub(r"/\*.*?\*/", "", line)
		match = re.match(r"#define\s+(JOBS_\w+)\s+(.*)", line)
		if match and match.group(2).strip():
			raw[match.group(1)] = match.group(2).strip()

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name not in raw:
			raise ValueError(f"{name} not in {header}")
		value = re.sub(r"(?<=[0-9A-Fa-f])UL\b", "", raw[name])
		value = re.sub(r"JOBS_\w+", lambda m: str(resolve(m.group(0), depth + 1)), value)
		# Only numbers, parentheses and arithmetic are left to evaluate: the header is the repository's own, and
		# anything else in a value is refused before eval sees it.
		if not re.fullmatch(r"[0-9A-Fa-fxX()+\-*/% <>]+", value):
			raise ValueError(f"not an integer expression: {name} = {raw[name]}")
		return int(eval(value.replace("/", "//"), {"__builtins__": {}}, {}))

	entries = {}
	for name in raw:
		if name in ("JOBS_ORDERS", "JOBS_AWAY_LIST"):
			entries[name] = [[int(n) for n in row] for row in re.findall(r"\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\}", raw[name])]
		else:
			entries[name] = resolve(name)
	return entries


def fnv1a(data, h, prime):
	for b in data:
		h = ((h ^ b) * prime) & MASK32
	return h


class Model:
	"""The workload by jobs.h's numbers: the points, a step's matrix, and what a step's work must leave."""

	def __init__(self, h):
		self.h = h
		s = h["JOBS_LCG_SEED"]
		self.points = []
		for _ in range(h["JOBS_POINTS"]):
			point = []
			for _ in range(h["JOBS_POINT_WORDS"] - 1):
				s = (s * h["JOBS_LCG_MUL"] + h["JOBS_LCG_ADD"]) & MASK32
				point.append(((s >> h["JOBS_LCG_SHIFT"]) & h["JOBS_COORD_MASK"]) - h["JOBS_COORD_BIAS"])
			point.append(1)
			self.points.append(point)

	def matrix(self, step):
		h = self.h
		return [(((step * h["JOBS_MATRIX_STEP_MUL"] + e * h["JOBS_MATRIX_ENTRY_MUL"]) % h["JOBS_MATRIX_RANGE"])
			- h["JOBS_MATRIX_BIAS"]) * (1 << h["JOBS_MATRIX_SHIFT"]) for e in range(h["JOBS_MATRIX_WORDS"])]

	def results(self, step):
		"""Every result of a step as unsigned 32-bit words, in memory order: block by block, a block's results by
		rows (jobs.h)."""
		h = self.h
		m = self.matrix(step)
		words = []
		for b in range(h["JOBS_BLOCKS"]):
			block = self.points[b * h["JOBS_BLOCK_POINTS"]:(b + 1) * h["JOBS_BLOCK_POINTS"]]
			for r in range(h["JOBS_RESULT_WORDS"]):
				row = m[r * h["JOBS_POINT_WORDS"]:(r + 1) * h["JOBS_POINT_WORDS"]]
				for point in block:
					words.append(sum(c * v for c, v in zip(row, point)) & MASK32)
		return words

	def hash(self, step):
		words = self.results(step)
		return fnv1a(struct.pack(f">{len(words)}I", *words), self.h["JOBS_FNV_OFFSET"], self.h["JOBS_FNV_PRIME"])


def read_record(dump_dir, h):
	"""The record's words from the dump's VDP2 VRAM, or a message."""
	path = dump_dir / "vdp2-vram.bin"
	if not path.is_file():
		return None, "no vdp2-vram.bin in the dump"
	vram = path.read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None, f"vdp2-vram.bin is {len(vram)} bytes, not {VDP2_VRAM_SIZE}"
	count = h["JOBS_RECORD_WORDS"]
	offset = h["JOBS_RECORD_OFFSET"]
	words = struct.unpack(f">{count}I", vram[offset:offset + count * 4])
	if words[h["JOBS_W_DONE"]] != h["JOBS_DONE"]:
		return None, (f"no JOBS_DONE at JOBS_W_DONE (0x{words[h['JOBS_W_DONE']]:08X}): the program never got there in "
			f"{FRAMES} frames")
	return words, ""


def check_probes(w, h, control):
	"""The coherence probes: all right on the disc; on a control, wrong as jobs.h says. Returns the failures."""
	reps = h["JOBS_PROBE_REPS"]
	slave = [w[h["JOBS_W_PROBE"] + r * h["JOBS_PROBE_WORDS"] + h["JOBS_P_SLAVE"]] for r in range(reps)]
	dsp = [w[h["JOBS_W_PROBE"] + r * h["JOBS_PROBE_WORDS"] + h["JOBS_P_DSP"]] for r in range(reps)]
	cell = h["JOBS_PROBE_CELL_WORDS"]
	block = h["JOBS_BLOCK_OUT_WORDS"]
	slave_right = sum(1 for n in slave if n == cell)
	dsp_right = sum(1 for n in dsp if n == block)
	print(f"info: probes: the slave's cell right in {slave} of {cell}, the DSP's results in {dsp} of {block}")
	failures = []
	if control is None:
		if slave_right != reps:
			failures.append(f"the slave's probe is right in {slave_right} of {reps} reps")
		if dsp_right != reps:
			failures.append(f"the DSP's probe is right in {dsp_right} of {reps} reps")
	elif control == "arg":
		# The slave holds the block of the rep before from the second rep on, and copies that value: no word of
		# the cell is the rep's. The DSP reads memory, not a cache: its probe stays right.
		wrong = sum(1 for n in slave[1:] if n == 0)
		if wrong != reps - 1:
			failures.append(f"without the slave's purge its probe is all wrong in {wrong} of {reps - 1} reps after the "
				"first: the slave's cache didn't keep the block (an emulator with no data cache, #116)")
		if dsp_right != reps:
			failures.append(f"the DSP's probe, which no purge of the slave's touches, is right in {dsp_right} of {reps} reps")
	else:
		# The master holds the poison's lines: some of the cell's words and of the DSP's results read as poison.
		slave_stale = sum(1 for n in slave[1:] if n < cell)
		dsp_stale = sum(1 for n in dsp[1:] if n < block)
		if slave_stale != reps - 1 or dsp_stale != reps - 1:
			failures.append(f"without the master's purge the probes read stale in {slave_stale} (the slave's) and "
				f"{dsp_stale} (the DSP's) of {reps - 1} reps after the first: the master's cache didn't keep the "
				"poison (an emulator with no data cache, #116)")
	return failures


def check_steps(w, h, model):
	"""The steps: order, results against the model, each worker's jobs and the times. Returns the failures."""
	failures = []
	steps = h["JOBS_STEPS"]
	ways = h["JOBS_WAYS"]
	workers = h["JOBS_WORKERS"]
	jobs = h["JOBS_JOBS"]
	master_way, slave_way, dsp_way = h["JOBS_WAY_MASTER"], h["JOBS_WAY_SLAVE"], h["JOBS_WAY_DSP"]

	clock = w[h["JOBS_W_CLOCK"]]
	div = w[h["JOBS_W_CLOCK_DIV"]]
	if w[h["JOBS_W_STEPS"]] != steps or clock > 3 or div > 2:
		return [f"JOBS_W_STEPS {w[h['JOBS_W_STEPS']]}, clock {clock}, divisor {div}"], None

	wrong = []
	counts_bad = []
	wall = [0] * ways
	ticks = [[0] * workers for _ in range(ways)]
	counts = [[0] * workers for _ in range(ways)]
	faster = [0] * ways
	first_hash = None
	fold = h["JOBS_FNV_OFFSET"]
	for k in range(steps):
		s = w[h["JOBS_W_STEP"] + k * h["JOBS_STEP_WORDS"]:][:h["JOBS_STEP_WORDS"]]
		if s[h["JOBS_S_ORDER"]] != k % h["JOBS_ORDER_COUNT"]:
			failures.append(f"step {k}: order {s[h['JOBS_S_ORDER']]}, not {k % h['JOBS_ORDER_COUNT']}")
		expected = model.hash(k + h["JOBS_WARMUP_STEPS"])
		for way in range(ways):
			got = s[h["JOBS_S_HASH"] + way]
			if got != expected:
				wrong.append(f"step {k} way {way}: results' hash 0x{got:08X}, the model's 0x{expected:08X}")
			wall[way] += s[h["JOBS_S_WALL"] + way]
			if s[h["JOBS_S_WALL"] + way] == 0:
				failures.append(f"step {k} way {way}: no time")
			if s[h["JOBS_S_WALL"] + way] < s[h["JOBS_S_WALL"] + master_way]:
				faster[way] += 1
			c = s[h["JOBS_S_COUNT"] + way * workers:][:workers]
			t = s[h["JOBS_S_TICKS"] + way * workers:][:workers]
			for worker in range(workers):
				counts[way][worker] += c[worker]
				ticks[way][worker] += t[worker]
				# A worker's time and its jobs go together: time with no job, or a job in no time, is a count
				# or a counter gone wrong.
				if (c[worker] == 0) != (t[worker] == 0):
					counts_bad.append(f"step {k} way {way} worker {worker}: {c[worker]} jobs in {t[worker]} ticks")
			if sum(c) != jobs:
				counts_bad.append(f"step {k} way {way}: {sum(c)} jobs done, not {jobs}")
			# Who may work each way: the master alone; the two SH-2; the two and the DSP, which must take part.
			if way == master_way and (c[1] or c[2]):
				counts_bad.append(f"step {k}: the master alone, and the slave did {c[1]} jobs and the DSP {c[2]}")
			if way == slave_way and (c[1] == 0 or c[2]):
				counts_bad.append(f"step {k}: with the slave, and the slave did {c[1]} jobs and the DSP {c[2]}")
			if way == dsp_way and c[2] == 0:
				counts_bad.append(f"step {k}: with the DSP, and the DSP did no job")
		if first_hash is None:
			first_hash = s[h["JOBS_S_HASH"] + master_way]
		fold = fnv1a(s[h["JOBS_S_HASH"] + master_way].to_bytes(4, "big"), fold, h["JOBS_FNV_PRIME"])

	failures += wrong[:12] + counts_bad[:12]
	if not wrong:
		print(f"ok: {steps} steps: each way's results are the model's ({steps * ways} hashes)")
	if not counts_bad:
		print(f"ok: {steps} steps: every job done once, by the workers each way has")

	# Microseconds from ticks: ticks * (8 << (2 * div)) * 1000000 / the clock (cpu/perf.h).
	scale = (8 << (2 * div)) * 1000000 / CLOCK_HZ[clock]
	names = ["the master alone", "with the slave", "with the DSP"]
	for way in range(ways):
		mean = wall[way] * scale / steps
		speedup = wall[master_way] / wall[way] if wall[way] else 0.0
		parts = ", ".join(f"{name} {counts[way][i] / steps:.1f} jobs in {ticks[way][i] * scale / steps:.0f} us"
			for i, name in enumerate(["master", "slave", "DSP"]))
		print(f"info: {names[way]}: {mean:.0f} us a step, speedup {speedup:.2f}, faster in {faster[way]} of {steps}; {parts}")
	if faster[slave_way] * FASTER_DEN < steps * FASTER_NUM:
		failures.append(f"with the slave faster than the master alone in only {faster[slave_way]} of {steps} steps")
	else:
		print(f"ok: with the slave faster than the master alone in {faster[slave_way]} of {steps} steps")
	print(f"info: first hash {first_hash:08X}, fold hash {fold:08X}")
	dsp_jobs = [w[h["JOBS_W_STEP"] + k * h["JOBS_STEP_WORDS"] + h["JOBS_S_COUNT"] + dsp_way * workers + 2] for k in range(steps)]
	return failures, sum(dsp_jobs)


def away_expected(jobs, either, early, depth_only):
	"""A case of the master away by cpu/job.h's rule: how many jobs the slave has run when the master comes back, and
	every job in the order it runs. depth_only is the rule before #976, the depth for every job."""
	handed, waiting = [], []
	for j in range(jobs):
		waiting.append(j)
		# The slave isn't among the workers yet: the job waits.
		if j < early:
			continue
		while waiting and len(handed) < SLAVE_DEPTH:
			handed.append(waiting.pop(0))
		if not depth_only:
			handed += [n for n in waiting if not either >> n & 1]
			waiting = [n for n in waiting if either >> n & 1]
	# The rest go in the order they were posted once the master is back.
	return len(handed), handed + waiting


def check_away(w, h, depth_only):
	"""The cases of the master away against the rule. Returns the failures."""
	failures = []
	cases = h["JOBS_AWAY_LIST"]
	if len(cases) != h["JOBS_AWAY_CASES"]:
		return [f"JOBS_AWAY_LIST has {len(cases)} rows, not JOBS_AWAY_CASES's {h['JOBS_AWAY_CASES']}"]
	for c, (jobs, either, early) in enumerate(cases):
		s = w[h["JOBS_W_AWAY"] + c * h["JOBS_AWAY_WORDS"]:][:h["JOBS_AWAY_WORDS"]]
		order = list(struct.pack(f">{h['JOBS_A_ORDER_WORDS']}I", *s[h["JOBS_A_ORDER"]:]))
		ran, expected = away_expected(jobs, either, early, depth_only)
		# The last job posted is done when the master comes back if it is among those run by then.
		last = int(jobs - 1 in expected[:ran])
		both = bin(either).count("1")
		name = f"master away, {jobs} jobs, {both} of them either SH-2's" + (f", {early} before the slave" if early else "")
		got = (s[h["JOBS_A_RAN"]], s[h["JOBS_A_LAST"]], s[h["JOBS_A_ALL"]])
		if got != (ran, last, jobs) or order != expected + [h["JOBS_AWAY_NONE"]] * (len(order) - jobs):
			failures.append(f"{name}: {got[0]} run when it came back, the last {'done' if got[1] else 'not done'}, {got[2]} in "
				f"all, in the order {[n for n in order if n != h['JOBS_AWAY_NONE']]}; the rule gives {ran}, "
				f"{'done' if last else 'not done'}, {jobs}, {expected}")
		else:
			print(f"ok: {name}: {ran} run when it came back, all in the rule's order")
	return failures


def check_dsp(dump_dir, trace_path, lines, h, model, program, labels, satdsp, dsp_jobs):
	"""The SCU DSP as the emulator's debugging face shows it: the dump's program and state, the trace, and the
	breakpoint's files. Returns the failures."""
	failures = []
	words = len(program)

	# The dump: the program RAM's first words are the assembled program, disassembled as satdsp disassembles them.
	ram = (dump_dir / "scu-dsp-program.bin").read_bytes()
	if len(ram) != DSP_PROGRAM_WORDS * 4:
		return [f"scu-dsp-program.bin is {len(ram)} bytes, not {DSP_PROGRAM_WORDS * 4}"]
	dumped = list(struct.unpack(f">{DSP_PROGRAM_WORDS}I", ram))
	if dumped[:words] != program:
		failures.append("the dump's program RAM is not transform.dsp's words")
	else:
		print(f"ok: the dump's program RAM holds transform.dsp's {words} commands")
	r = subprocess.run([satdsp, "dis", str(dump_dir / "scu-dsp-program.bin")], capture_output=True, text=True)
	listing = (dump_dir / "scu-dsp.txt").read_text(encoding="utf-8").splitlines()
	# The emulator's lines have a column before satdsp's: '>' at PC, a space elsewhere.
	if r.returncode != 0 or [line[1:] for line in listing] != r.stdout.splitlines() or len(listing) != DSP_PROGRAM_WORDS:
		failures.append("the dump's disassembly is not satdsp dis's of the dump's program")
	else:
		print("ok: the dump's disassembly is satdsp's, command by command")
	state = json.loads((dump_dir / "scu-dsp.json").read_text(encoding="utf-8"))
	data = (dump_dir / "scu-dsp-data.bin").read_bytes()
	blocks_left = struct.unpack_from(">I", data, (DSP_PARAMS_PAGE * DSP_RAM_PAGE_WORDS + DSP_PARAM_BLOCKS) * 4)[0]
	if state["flags"]["ex"] != 0 or blocks_left != 0:
		failures.append(f"after the run the DSP's EX is {state['flags']['ex']} and its blocks' word {blocks_left}, not 0 and 0")
	else:
		print("ok: after the run the DSP is stopped, its blocks' word counted down to 0")

	# The breakpoint, at the block's first command where that command is transform.dsp's: once for every block the
	# DSP did. The probes' eight come first, a block each, then the steps' jobs.
	block = labels["BLOCK"]
	hits = None
	for line in lines:
		match = re.fullmatch(rf"scu-dsp-break {block:02X}: (\d+) hits, the first (\d+) written", line)
		if match:
			hits = int(match.group(1))
	reps = h["JOBS_PROBE_REPS"]
	recorded = dsp_jobs * h["JOBS_JOB_BLOCKS"]
	warmup_most = h["JOBS_WARMUP_STEPS"] * h["JOBS_JOBS"] * h["JOBS_JOB_BLOCKS"]
	if hits is None:
		failures.append("no scu-dsp-break line in the emulator's output")
	elif not (0 <= hits - reps - recorded <= warmup_most) or (hits - reps - recorded) % h["JOBS_JOB_BLOCKS"]:
		failures.append(f"{hits} breakpoint hits: not the probes' {reps} blocks, the recorded steps' {recorded} and "
			f"whole jobs of the warm-up's")
	else:
		print(f"ok: the breakpoint at the block's first command was hit {hits} times: once a block the DSP did")
	bad = []
	for n in range(min(BREAK_FILES, hits or 0)):
		stem = dump_dir / f"scu-dsp-break-{n:02d}"
		at = json.loads(Path(str(stem) + ".json").read_text(encoding="utf-8"))
		ram_data = Path(str(stem) + "-data.bin").read_bytes()
		pages = [struct.unpack_from(f">{DSP_RAM_PAGE_WORDS}I", ram_data, p * DSP_RAM_PAGE_WORDS * 4) for p in range(4)]
		# The first reps hits are the probes, rep by rep: one block, and step rep's matrix already in data RAM 2.
		# The next is the warm-up's first job: step 0's matrix.
		step = n if n < reps else 0
		matrix = [m & MASK32 for m in model.matrix(step)]
		if at["pc"] != block or list(pages[DSP_MATRIX_PAGE][:len(matrix)]) != matrix:
			bad.append(f"hit {n}: PC {at['pc']}, data RAM 2 {[f'{v:08X}' for v in pages[DSP_MATRIX_PAGE][:4]]}...")
		if n < reps and pages[DSP_PARAMS_PAGE][DSP_PARAM_BLOCKS] != 1:
			bad.append(f"hit {n}: the blocks' word is {pages[DSP_PARAMS_PAGE][DSP_PARAM_BLOCKS]}, not a probe's 1")
		marked = [line for line in Path(str(stem) + ".txt").read_text(encoding="utf-8").splitlines() if line.startswith(">")]
		if len(marked) != 1 or not marked[0].startswith(f">{block:02X}  "):
			bad.append(f"hit {n}: the listing marks {marked}")
	failures += bad[:8]
	if hits and not bad:
		print(f"ok: the first {min(BREAK_FILES, hits)} hits' state: PC at the block, the matrix of each in data RAM 2")

	# The trace, from the first hit: every line is the program's command at its address, in satdsp's words, and the
	# first run (a probe: one block) executes what transform.dsp says a block takes.
	trace = [line.split(" ", 3) for line in trace_path.read_text(encoding="utf-8").splitlines() if not line.startswith("#")]
	if len(trace) != TRACE_LINES:
		failures.append(f"the trace has {len(trace)} lines, not the {TRACE_LINES} asked for")
		return failures
	texts = subprocess.run([satdsp, "dis", str(dump_dir / "scu-dsp-program.bin")], capture_output=True, text=True).stdout.splitlines()
	command_text = [line.split("  ", 2)[2] for line in texts]
	bad = []
	for frame, pc, word, text in trace:
		pc, word = int(pc, 16), int(word, 16)
		if pc >= words or word != program[pc] or text != command_text[pc] or not frame.isdigit():
			bad.append(f"trace line {frame} {pc:02X} {word:08X} {text!r}")
	failures += bad[:8]
	# A DMA's wait is a JMP T0 to itself and the command after it, which run until the transfer ends: as many turns as the
	# bus makes them (since the program takes its time, cheviman/saturn-chevoz#224), so one is counted.
	run = []
	turns = 0
	skip = False
	for _, pc, word, _ in trace:
		at = (int(pc, 16), int(word, 16))
		if skip:
			skip = False
			continue
		if at[1] >> 28 == DSP_JMP and at[1] & 0xFF == at[0] and run[-2:-1] == [at]:
			turns += 1
			skip = True
			continue
		run.append(at)
		if at[1] == DSP_END:
			break
	# A block, from its first command to END (transform.dsp): 4 commands to fetch it; a row's 3 to set up and 7 a
	# point; 4 to send the results; 5 to count the blocks down and end. A loop bottom once a point a row.
	rows, points = h["JOBS_RESULT_WORDS"], h["JOBS_BLOCK_POINTS"]
	expected = 4 + rows * (3 + points * 7) + 4 + 5
	btm = sum(1 for _, word in run if word == 0xE0000000)
	if run[0][0] != block or run[-1][1] != DSP_END:
		failures.append(f"the trace's first run goes from {run[0][0]:02X} to {run[-1][0]:02X}, not from the block to END")
	elif len(run) != expected or btm != rows * points:
		failures.append(f"the trace's first run is {len(run)} commands with {btm} loop bottoms, not {expected} and {rows * points}")
	elif not bad:
		print(f"ok: the trace's {TRACE_LINES} lines are the program's commands; a block is {expected} of them, {btm} loop bottoms, and {turns} more turns of its DMAs' waits")
	return failures


def main():
	parser = argparse.ArgumentParser(description="The job system's test (issue #49): both SH-2 and the SCU DSP on one workload.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", choices=["arg", "out", "depth"],
		help="run the disc without the slave's purge of a job's argument (arg) or the master's of its results (out): "
			"the probes must fail; or the one that hands the slave no more than two jobs (depth): it must leave the "
			"rest waiting for the master")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"jobs: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("jobs: the native emulator only: the test reads its dump of the SCU DSP, its trace and its breakpoint")
		return 2

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_HOST_TOOLS"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "jobs"
	try:
		h = read_header(project / "jobs.h")
	except (OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	satdsp = shutil.which("satdsp", path=entries["SATURN_HOST_TOOLS"])
	if satdsp is None:
		print(f"FAIL: no satdsp in {entries['SATURN_HOST_TOOLS']}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-jobs-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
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

		disc = {None: "jobs", "depth": "jobs_depth"}.get(args.control, f"jobs_stale_{args.control}")
		cue = base / "build" / f"{disc}.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		# The program, by satdsp: its words and its labels' addresses, from the header the build wrote.
		binary = base / "transform.bin"
		r = subprocess.run([satdsp, "bin", str(project / "transform.dsp"), str(binary)], capture_output=True, text=True)
		if r.returncode:
			print(f"FAIL: satdsp bin transform.dsp: {r.stderr.strip()}")
			return 1
		program = list(struct.unpack(f">{binary.stat().st_size // 4}I", binary.read_bytes()))
		generated = (base / "build" / "jobs.assets" / "transform.h").read_text(encoding="utf-8")
		labels = {name: int(value) for name, value in re.findall(r"#define TRANSFORM_(\w+) (\d+)", generated)}

		out = base / f"{disc}.png"
		dump_dir = base / f"{disc}.dump"
		trace_path = base / f"{disc}.trace.txt"
		extra = []
		if args.control is None:
			extra = ["--scu-dsp-trace", trace_path, "--scu-dsp-trace-max", TRACE_LINES,
				"--scu-dsp-break", f"{labels['BLOCK']:02X}:{program[labels['BLOCK']]:08X}"]
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out, None, dump_dir, extra_args=extra)
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
			return 1

		w, message = read_record(dump_dir, h)
		if w is None:
			print(f"FAIL: {message}")
			return 1

		if args.control == "depth":
			failures = check_away(w, h, True)
			if failures:
				print("\n".join(f"FAIL: {f}" for f in failures))
				print("jobs: the control did not leave the jobs waiting as it must")
				return 1
			print("ok: the control's slave runs two jobs of every case and stands idle until the master is back "
				"(--control depth)")
			print("jobs: passed")
			return 0

		failures = check_probes(w, h, args.control)
		if args.control is not None:
			if failures:
				print("\n".join(f"FAIL: {f}" for f in failures))
				print("jobs: the control did not fail as it must")
				return 1
			print(f"ok: the control fails the probes as it must (--control {args.control})")
			print("jobs: passed")
			return 0
		if not failures:
			print(f"ok: {h['JOBS_PROBE_REPS']} probes: the slave reads the block it is given, the master what the slave and the DSP wrote")

		model = Model(h)
		step_failures, dsp_jobs = check_steps(w, h, model)
		failures += step_failures
		failures += check_away(w, h, False)
		if dsp_jobs is not None:
			failures += check_dsp(dump_dir, trace_path, lines, h, model, program, labels, satdsp, dsp_jobs)

		if failures:
			print("\n".join(f"FAIL: {f}" for f in failures))
			print("jobs: checks failed")
			return 1
		print("jobs: passed")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
