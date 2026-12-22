#!/usr/bin/env python3
"""
Name:         cpu_profile.py
Description:  Builds sdk/tests/cpu_profile and runs its disc on the native emulator (cheviman/saturn-chevoz#229 and
              #292): a frame's --profile and --counts checked against the cycles, instructions and cache misses the
              SH7604 manual gives its kernels, and the frame hashes of a run counted against a run not counted.
Version:      0.1.2
Created:      21-12-2026
Modified:     22-12-2026 (0.1.2: the symbol script found from saturn-fullset's build too); 21-12-2026 (0.1.1: an emulator without the options fails, not raises)
Author:       Sebastian Toyos

Why it is built this way: the reference is the manual (cpu_profile_test.h says what each kernel costs and why), not
what the emulator gave once. The checks, on the master, in the profiled frame:
- kernels A and B: every instruction but BF/S reads its runs times its states (table 2.17), with no cache miss, no
  idle and no exception cycle at any of them; BF/S reads 2 states for each branch taken and 1 for each not taken, and
  it is not taken once a call, so its cycles are 2 runs less the calls (the RTS's runs, give or take the call the
  frame cuts).
- the control (#229's): kernel B is A with one NOP more, so its iteration costs that NOP's state more, and that NOP
  reads it at its own address.
- the thrash kernel (#292's known counts): every run of a block's first instruction, blocks 1 to 4, misses the cache;
  the instruction after it, in the same line, never does.
- --counts' master line for the frame is the profile's master rows added up, and, with the master never idle, its
  cycles over FIELDS frames are FIELDS fields of 320 mode as field_length measured them on the console.
- tools/profile_symbols.py, beside the emulator, sums kernel A's rows under its symbol.
- the frame hashes of every frame are the same with --counts and --profile and without them: the counters observe.

    py sdk/tests/cpu_profile.py <repository's build of the sdk> [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

The options are the native emulator's (chevoz_headless --counts and --profile): another emulator can't run it. With
--keep the disc and the runs' files stay in <folder>. The sdk, the toolchain and the other settings come from the
reference's CMakeCache.txt, so the project is built as the reference was; CMAKE in the environment overrides its
cmake.
"""

import argparse
import os
import subprocess
import sys
import tempfile
import shutil
from pathlib import Path

import buildlog
import buildtree
import framecheck
from audio_codecs import read_header
from frt_perf import read_cache

# The program is in its loop well before this: SDK discs start around frame 855.
FRAMES = 1300
PROFILE_FRAME = 1250
# How far kernel B's cycles an iteration may be from kernel A's plus one NOP's state: a call's last iteration,
# whose BF/S isn't taken, costs one state less, once in CP_ITERATIONS iterations.
ITERATION_TOLERANCE = 0.01
# A field in 320 mode, in master cycles: field_length's console figure (a US Model 2, 26-11-2026, 263 lines of 1708;
# README's field_length section). The disc is in 320 mode (main.c's user_init).
FIELD_CYCLES_320 = 449204
# The frames whose cycles are summed: a frame ends at the first step past its end, so only the sum's two ends are off,
# each by less than the longest step in the frame.
FIELDS = 10


def read_profile(path):
	"""{cpu: {pc: {column: count}}} of a --profile file."""
	columns = ["instructions", "cycles", "fetch_misses", "idle", "exceptions"]
	rows = {}
	for line in path.read_text(encoding="ascii").splitlines():
		if line.startswith("#") or not line.strip():
			continue
		f = line.split()
		rows.setdefault(f[0], {})[int(f[1], 16)] = dict(zip(columns, (int(v) for v in f[2:])))
	return rows


def read_counts(path, frame, cpu):
	"""--counts' line of that frame and CPU as {column: count}, or None."""
	columns = ["instructions", "cycles", "fetch_misses", "uncached_fetches", "idle", "exceptions"]
	for line in path.read_text(encoding="ascii").splitlines():
		f = line.split()
		if line.startswith("#") or len(f) != 8:
			continue
		if int(f[0]) == frame and f[1] == cpu:
			return dict(zip(columns, (int(v) for v in f[2:])))
	return None


def nm_addresses(nm, elf):
	"""{name: address} of the .elf's defined symbols."""
	r = subprocess.run([nm, "--defined-only", str(elf)], capture_output=True, text=True)
	symbols = {}
	for line in r.stdout.splitlines():
		f = line.split()
		if len(f) == 3:
			symbols[f[2]] = int(f[0], 16)
	return symbols


def row(rows, pc):
	empty = {"instructions": 0, "cycles": 0, "fetch_misses": 0, "idle": 0, "exceptions": 0}
	return rows.get(pc, empty)


def check_kernel(name, rows, base, nops, h, failures):
	"""Kernel A or B at `base`: each PC's cycles by the manual. Returns its cycles an iteration, or None."""
	step = h["INSTRUCTION_BYTES"]
	dt = base
	nop_pcs = [base + step * (1 + i) for i in range(nops)]
	bfs = base + step * (1 + nops)
	slot = bfs + step
	rts = slot + step
	ok = True
	runs = row(rows, dt)["instructions"]
	if runs == 0:
		failures.append(f"{name}: no run of its DT at {dt:08X} in the frame")
		return None
	for pc, states, what in [(dt, h["DT_STATES"], "DT")] + [(p, h["NOP_STATES"], "NOP") for p in nop_pcs] + [(slot, h["NOP_STATES"], "the slot's NOP")]:
		r = row(rows, pc)
		if r["cycles"] != r["instructions"] * states:
			failures.append(f"{name}: {what} at {pc:08X}: {r['cycles']} cycles for {r['instructions']} runs, not {states} each")
			ok = False
	for pc in [dt] + nop_pcs + [bfs, slot]:
		r = row(rows, pc)
		if r["fetch_misses"] or r["idle"] or r["exceptions"]:
			failures.append(f"{name}: {pc:08X} has {r['fetch_misses']} misses, {r['idle']} idle and {r['exceptions']} exception cycles, not 0")
			ok = False
	r = row(rows, bfs)
	calls = row(rows, rts)["instructions"]
	not_taken = h["BFS_TAKEN_STATES"] * r["instructions"] - r["cycles"]
	# Each branch taken costs BFS_TAKEN_STATES and each not taken BFS_NOT_TAKEN_STATES, one state less: the states
	# short of all taken are the calls' last iterations.
	if abs(not_taken - calls) > 1 or h["BFS_TAKEN_STATES"] - h["BFS_NOT_TAKEN_STATES"] != 1:
		failures.append(f"{name}: BF/S at {bfs:08X}: {r['cycles']} cycles for {r['instructions']} runs, {not_taken} not taken against {calls} calls")
		ok = False
	if ok:
		print(f"PASS {name}: {runs} iterations, every PC its states by table 2.17")
	loop = [dt] + nop_pcs + [bfs, slot]
	return sum(row(rows, pc)["cycles"] for pc in loop) / runs


def main():
	parser = argparse.ArgumentParser(description="The CPU profile test (chevoz #229, #292): --profile and --counts against the manual.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cpu_profile: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cpu_profile: --profile and --counts are the native emulator's (chevoz_headless)")
		return 2

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "CMAKE_NM"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "cpu_profile"
	h = read_header(project / "cpu_profile_test.h", "CP")
	# The symbol script is the emulator's: beside its build, in its tree (chevoz's tools/). An emulator built by this
	# repository is at build/emu, whose sibling tools/ is the host tools' build: then it is the submodule's.
	script = Path(run.path).resolve().parent.parent / "tools" / "profile_symbols.py"
	if not script.exists():
		script = Path(__file__).resolve().parents[2] / "emu" / "tools" / "profile_symbols.py"

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-cprf-"))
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
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		cue = base / "build" / "cpu_profile.cue"
		elf = base / "build" / "cpu_profile.elf"
		for built in (cue, elf):
			if not built.is_file():
				print(f"FAIL: {built} was not built")
				return 1

		# The same frames twice: not counted, then counted.
		hashes = {}
		for label, extra in (("plain", []), ("counted", ["--counts", base / "counts.txt", "--profile", f"{PROFILE_FRAME}:{base / 'profile.txt'}"])):
			out = base / f"run-{label}"
			out.mkdir(parents=True, exist_ok=True)
			hashes[label] = out / "frame-hashes.txt"
			code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
				extra_args=["--frame-hashes", hashes[label]] + extra)
			if code != 0:
				print(f"FAIL: {run.kind} on {cue.name}, {label} (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
				return 1
		# An emulator without the options runs as if they weren't given, and writes neither file.
		for written in (base / "counts.txt", base / "profile.txt"):
			if not written.is_file():
				print(f"FAIL: the emulator wrote no {written.name}: it has no --counts or --profile")
				return 1
		dump = (base / "run-counted" / "dump" / "vdp2-vram.bin").read_bytes()
		record = [int.from_bytes(dump[h["RECORD_OFFSET"] + 4 * i:h["RECORD_OFFSET"] + 4 * i + 4], "big") for i in range(h["RECORD_WORDS"])]
		if record[h["W_DONE"]] != h["DONE"]:
			print("FAIL: the program never reached its loop (no record)")
			return 1
		if not record[h["W_CCR"]] & 1:
			print(f"FAIL: the master's cache was off (CCR {record[h['W_CCR']]:02X}): the kernels' states assume it on")
			return 1

		failures = []
		plain, counted = hashes["plain"].read_bytes(), hashes["counted"].read_bytes()
		if plain != counted or not plain:
			failures.append(f"the frame hashes differ with the counters on ({hashes['plain']} against {hashes['counted']})")
		else:
			print(f"PASS observe: {len(plain.splitlines())} frame hashes the same with --counts and --profile as without")

		symbols = nm_addresses(entries["CMAKE_NM"], elf)
		for name in ("_cp_kernel_a", "_cp_kernel_b", "_cp_kernel_thrash", "_cp_thrash_block0"):
			if name not in symbols:
				print(f"FAIL: no symbol {name} in {elf}")
				return 1
		rows = read_profile(base / "profile.txt").get("master", {})

		a = check_kernel("kernel A", rows, symbols["_cp_kernel_a"], h["A_NOPS"], h, failures)
		b = check_kernel("kernel B", rows, symbols["_cp_kernel_b"], h["B_NOPS"], h, failures)
		expected_a = h["DT_STATES"] + h["A_NOPS"] * h["NOP_STATES"] + h["BFS_TAKEN_STATES"] + h["NOP_STATES"]
		if a is not None and b is not None:
			extra = row(rows, symbols["_cp_kernel_b"] + h["INSTRUCTION_BYTES"] * h["B_NOPS"])
			if abs(a - expected_a) > ITERATION_TOLERANCE:
				failures.append(f"kernel A: {a:.4f} cycles an iteration, not {expected_a}")
			elif abs(b - a - h["NOP_STATES"]) > ITERATION_TOLERANCE or extra["cycles"] != extra["instructions"] * h["NOP_STATES"] or extra["instructions"] == 0:
				failures.append(f"control: kernel B {b:.4f} cycles an iteration against A's {a:.4f}, its extra NOP {extra['cycles']} cycles for {extra['instructions']} runs")
			else:
				print(f"PASS control: kernel B's iteration {b:.4f} cycles, A's {a:.4f}: one NOP's state more, at that NOP")

		block0 = symbols["_cp_thrash_block0"]
		thrash_ok = True
		for k in range(1, h["THRASH_BLOCKS"]):
			first = row(rows, block0 + k * h["THRASH_STRIDE"])
			second = row(rows, block0 + k * h["THRASH_STRIDE"] + h["INSTRUCTION_BYTES"])
			if first["instructions"] == 0 or first["fetch_misses"] != first["instructions"] or second["fetch_misses"] != 0:
				failures.append(f"thrash block {k}: {first['fetch_misses']} misses in {first['instructions']} runs of its first instruction, {second['fetch_misses']} at its second")
				thrash_ok = False
		if thrash_ok:
			print(f"PASS misses: every run of blocks 1-{h['THRASH_BLOCKS'] - 1}'s first instruction missed, five lines in one entry's {h['CACHE_WAYS']} ways")

		counts = read_counts(base / "counts.txt", PROFILE_FRAME, "master")
		sums = {c: sum(r[c] for r in rows.values()) for c in ("instructions", "cycles", "fetch_misses", "idle", "exceptions")}
		if counts is None or any(counts[c] != sums[c] for c in sums):
			failures.append(f"--counts' master line for frame {PROFILE_FRAME} is {counts}, the profile's rows add up to {sums}")
		else:
			print(f"PASS counts: frame {PROFILE_FRAME}, master {counts['instructions']} instructions, {counts['cycles']} cycles, {counts['fetch_misses']} misses, as the profile's rows")

		frames = [read_counts(base / "counts.txt", f, "master") for f in range(PROFILE_FRAME - FIELDS + 1, PROFILE_FRAME + 1)]
		longest = max((r["cycles"] + r["instructions"] - 1) // r["instructions"] for r in rows.values() if r["instructions"])
		if any(f is None for f in frames):
			failures.append(f"--counts has no master line for frames {PROFILE_FRAME - FIELDS + 1} to {PROFILE_FRAME}")
		else:
			total = sum(f["cycles"] for f in frames)
			idle = sum(f["idle"] for f in frames)
			if idle or abs(total - FIELDS * FIELD_CYCLES_320) > 2 * longest:
				failures.append(f"--counts: the master's {total} cycles ({idle} idle) in {FIELDS} frames, not {FIELDS} fields of {FIELD_CYCLES_320} within {2 * longest}")
			else:
				print(f"PASS fields: the master's {total} cycles in {FIELDS} frames, {FIELDS} fields of {FIELD_CYCLES_320} within two steps ({2 * longest})")

		if not script.is_file():
			failures.append(f"no {script} beside the emulator")
		else:
			r = subprocess.run([sys.executable, str(script), str(base / "profile.txt"), str(elf), "--nm", entries["CMAKE_NM"], "--cpu", "master"],
				capture_output=True, text=True)
			want = sum(r_["cycles"] for pc, r_ in rows.items() if symbols["_cp_kernel_a"] <= pc < symbols["_cp_kernel_b"])
			got = None
			for line in r.stdout.splitlines():
				f = line.split()
				if f and f[-1] == "_cp_kernel_a":
					got = int(f[0])
			if r.returncode != 0 or got != want:
				failures.append(f"profile_symbols.py: _cp_kernel_a {got} cycles, its rows {want} (exit {r.returncode}) {r.stderr[-500:]}")
			else:
				print(f"PASS symbols: profile_symbols.py sums _cp_kernel_a's {want} cycles")

		for failure in failures:
			print(f"FAIL: {failure}")
		print("PASSED" if not failures else f"FAILED: {len(failures)}")
		return 0 if not failures else 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
