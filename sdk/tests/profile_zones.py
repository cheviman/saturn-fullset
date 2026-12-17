#!/usr/bin/env python3
"""
Name:         profile_zones.py
Description:  Builds sdk/tests/profile_zones and runs its discs on the native emulator (issue #693): the program runs
              three profiling zones of known length on each SH-2 at once, chevoz_headless --zones writes them as a
              Perfetto trace, and this script checks the zones' cycles against the loops' cycles the SH7604
              hardware manual gives, the frames with the zones against those without, and the binary without
              PROFILE against the one built from main.c without the zones' lines.
Version:      0.1.1
Created:      12-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

Why it is built this way (issue #693): the reference is external. The loops' cycles per iteration are the SH7604
hardware manual's execution states (frt_perf_test.h has the tables and pages), so a zone's cycles are checked against
the manual, not against what an emulator once measured; within 0.05%, the native's stated accuracy (docs/decisions.md
#114). Zone 2 is zone 0 with twice the iterations, so their difference, the overhead of the zone itself cancelled, is
checked against the loop alone too, as frt_perf's doubling pairs are. The control is the length: with --control length
the cycles per iteration are one more (a loop one instruction longer: NOP's 1 state, SH7604 manual), and every zone
check must then fail, while the binary and the frames still pass; the run exits 0 when they did.

The test runs as the frame checks run (framecheck.py): the emulator and the BIOS come from sdk/tests/emulator.ini,
and --emulator, --config, --bios and --bios-dir override it. The zones are the native emulator's (--zones is
chevoz_headless).

    py sdk/tests/profile_zones.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control length]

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
import subprocess
import sys
import tempfile
from fractions import Fraction
from pathlib import Path

import buildlog
import buildtree
import framecheck


# The program has run by then: SDK discs reach main() near frame 855 with the US BIOS, and the zones run
# PROFILE_ZONES_FRAMES rounds from the first V-blank after main starts.
FRAMES = 1380

# The tolerance for the zone cycles: 0.05% (the native's stated accuracy against the SH7604 tables, #114).
TOLERANCE = Fraction(5, 10000)

# The NTSC 320 clock in Hz: ST-169-R1 p.3, table 1.1, the SMPC manual's clock.
CLOCK_NTSC_320_HZ = 26874100

# The slack of the nesting check: zones_out.cpp prints the positions to 4 decimals of a microsecond.
NESTING_SLACK_US = 0.0002

# The control's extra cycles per iteration: a loop one instruction longer, NOP's 1 state (SH7604 manual).
CONTROL_LENGTH_EXTRA = 1


def read_cache(cache):
	"""The entries of a CMakeCache.txt as a dict, skipping comment lines."""
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line.startswith("#") or line.startswith("//"):
			continue
		if "=" not in line or ":" not in line.split("=", 1)[0]:
			continue
		name, value = line.split("=", 1)
		entries[name.split(":", 1)[0]] = value
	return entries


def read_defines(header, prefix):
	"""The #define <prefix><word chars> <value> lines of header as a dict, resolving names recursively. Values are decimal
	ints, hex ints, string literals (kept without quotes) or names of other defines with the same prefix. Parenthesised
	expressions and other forms are skipped. Raises ValueError naming what is missing when a resolved name is not
	found."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	for line in text.splitlines():
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(r'#define\s+(' + re.escape(prefix) + r'\w+)\s+(.*)', line)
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
		# Strip the UL suffix.
		value = re.sub(r'(?<=[0-9A-Fa-f])UL\b', '', value)
		# String literal.
		if value.startswith('"') and value.endswith('"'):
			return value[1:-1]
		# Parenthesised expression: skip.
		if value.startswith("("):
			return None
		# Hex.
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		# Decimal.
		if re.match(r'^\d+$', value):
			return int(value)
		# A name of another define with the same prefix.
		if re.match(r'^' + re.escape(prefix) + r'\w+$', value):
			return resolve(value, depth + 1)
		# Anything else: skip.
		return None

	entries = {}
	for name in raw:
		entries[name] = resolve(name)
	return entries


def main():
	parser = argparse.ArgumentParser(description="The profiling zones' test (issue #693): cycles against the loops' cycles.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["length"],
		help="length: the zones' cycles per iteration one more; every zone check must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"profile_zones: {e}")
		return 2
	if run.kind != "native":
		print("profile_zones: --zones is the native emulator's (chevoz_headless)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "profile_zones"
	loops_header = sdk / "tests" / "frt_perf" / "frt_perf_test.h"
	if not project.is_dir():
		print(f"not found: {project}")
		return 1
	if not loops_header.is_file():
		print(f"not found: {loops_header}")
		return 1

	# Read the zone defines.
	try:
		z = read_defines(project / "profile_zones_test.h", "PROFILE_ZONES_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	# Read the loop cycle defines from frt_perf_test.h.
	try:
		f = read_defines(loops_header, "FRT_PERF_")
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	needed_fr = ("FRT_PERF_NOPS_CYCLES", "FRT_PERF_BRANCHES_CYCLES", "FRT_PERF_LAST_ITERATION_SAVES")
	for name in needed_fr:
		if name not in f or f[name] is None:
			print(f"FAIL: {name} not resolved in {loops_header}")
			return 1

	nops_cycles = f["FRT_PERF_NOPS_CYCLES"]
	branches_cycles = f["FRT_PERF_BRANCHES_CYCLES"]
	last_saves = f["FRT_PERF_LAST_ITERATION_SAVES"]

	# Read the zone data.
	count = z["PROFILE_ZONES_COUNT"]
	frames = z["PROFILE_ZONES_FRAMES"]
	warm_round = z["PROFILE_ZONES_WARM_ROUND"]
	loop_nops = z["PROFILE_ZONES_LOOP_NOPS"]
	loop_branches = z["PROFILE_ZONES_LOOP_BRANCHES"]

	zones = []
	for n in range(count):
		name = z[f"PROFILE_ZONES_{n}_NAME"]
		loop = z[f"PROFILE_ZONES_{n}_LOOP"]
		iterations = z[f"PROFILE_ZONES_{n}_ITERATIONS"]
		zones.append((name, loop, iterations))

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-profile-zones-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		# Write the stripped copy of main.c.
		stripped_dir = base / "stripped"
		stripped_dir.mkdir(parents=True, exist_ok=True)
		main_src = project / "main.c"
		if not main_src.is_file():
			print(f"FAIL: not found: {main_src}")
			return 1
		lines = main_src.read_text(encoding="utf-8", errors="replace").splitlines(True)
		stripped_lines = []
		replaced = False
		pattern = re.compile(r'^PROFILE_(ZONE|BEGIN|END)\(')
		for line in lines:
			if pattern.match(line.lstrip()):
				stripped_lines.append("\n")
				replaced = True
			else:
				stripped_lines.append(line)
		if not replaced:
			print("FAIL: no PROFILE_ZONE/BEGIN/END line found in main.c")
			return 1
		stripped_main = stripped_dir / "main.c"
		with open(stripped_main, "w", encoding="utf-8", newline="") as fh:
			fh.writelines(stripped_lines)

		# Configure and build.
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
			f"-DPROFILE_ZONES_STRIPPED={(base / 'stripped' / 'main.c').as_posix()}"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		# Check 1: the binary with and without zones is the same.
		bin_off = None
		bin_stripped = None
		for p in (base / "build").rglob("profile_off.bin"):
			bin_off = p
			break
		for p in (base / "build").rglob("profile_stripped.bin"):
			bin_stripped = p
			break
		if bin_off is None:
			print("FAIL: binary: profile_off.bin not found")
			return 1
		if bin_stripped is None:
			print("FAIL: binary: profile_stripped.bin not found")
			return 1
		data_off = bin_off.read_bytes()
		data_stripped = bin_stripped.read_bytes()
		if data_off == data_stripped:
			print(f"ok: binary: profile_off.bin and profile_stripped.bin are the same {len(data_off)} bytes")
		else:
			size_off = len(data_off)
			size_stripped = len(data_stripped)
			first_diff = -1
			for i in range(min(size_off, size_stripped)):
				if data_off[i] != data_stripped[i]:
					first_diff = i
					break
			if first_diff == -1:
				first_diff = min(size_off, size_stripped)
			print(f"FAIL: binary: profile_off.bin and profile_stripped.bin differ at offset 0x{first_diff:X}, "
				f"sizes {size_off} and {size_stripped}")
			return 1
		# The comparison's control: with PROFILE the zones are in the program, so its binary must differ. If it
		# didn't, the comparison above would prove nothing about the macros.
		bin_on = next((base / "build").rglob("profile_on.bin"), None)
		if bin_on is None:
			print("FAIL: binary: profile_on.bin not found")
			return 1
		data_on = bin_on.read_bytes()
		if data_on == data_off:
			print("FAIL: binary control: profile_on.bin is profile_off.bin: PROFILE put nothing in the program")
			return 1
		print(f"ok: binary control: profile_on.bin ({len(data_on)} bytes) differs from profile_off.bin")

		# Run profile_on and profile_off.
		cue_on = None
		cue_off = None
		for p in (base / "build").rglob("profile_on.cue"):
			cue_on = p
			break
		for p in (base / "build").rglob("profile_off.cue"):
			cue_off = p
			break
		if cue_on is None:
			print(f"FAIL: profile_on.cue was not built")
			return 1
		if cue_off is None:
			print(f"FAIL: profile_off.cue was not built")
			return 1

		trace_path = base / "trace.json"
		hashes_on_path = base / "hashes_on.txt"
		hashes_off_path = base / "hashes_off.txt"

		out_on = base / "run-on"
		out_on.mkdir(parents=True, exist_ok=True)
		code_on, lines_on, stderr_on = framecheck.run_emulator(
			run, cue_on, FRAMES, out_on / "frame.png", None, None,
			extra_args=["--zones", str(trace_path), "--frame-hashes", str(hashes_on_path)])

		out_off = base / "run-off"
		out_off.mkdir(parents=True, exist_ok=True)
		code_off, lines_off, stderr_off = framecheck.run_emulator(
			run, cue_off, FRAMES, out_off / "frame.png", None, None,
			extra_args=["--frame-hashes", str(hashes_off_path)])

		if code_on not in (0, 1):
			print(f"FAIL: {run.kind} on {cue_on.name}, {FRAMES} frames (exit {code_on})\n" + "\n".join(lines_on)
				+ f"\n{stderr_on[-2000:]}")
			return 1
		if code_off not in (0, 1):
			print(f"FAIL: {run.kind} on {cue_off.name}, {FRAMES} frames (exit {code_off})\n" + "\n".join(lines_off)
				+ f"\n{stderr_off[-2000:]}")
			return 1

		failed = False
		# A check other than a zone's length failed: the control must not pass on it.
		other_failed = False
		zone_checks_passed = 0
		zone_checks_total = 0

		# Check 2: the frames.
		if not hashes_on_path.is_file():
			print(f"FAIL: frames: {hashes_on_path} not found")
			return 1
		if not hashes_off_path.is_file():
			print(f"FAIL: frames: {hashes_off_path} not found")
			return 1
		hashes_on_lines = hashes_on_path.read_text(encoding="utf-8", errors="replace").splitlines()
		hashes_off_lines = hashes_off_path.read_text(encoding="utf-8", errors="replace").splitlines()
		if not hashes_on_lines or not hashes_off_lines:
			print("FAIL: frames: hash files are empty")
			return 1
		if len(hashes_on_lines) != len(hashes_off_lines):
			print(f"FAIL: frames: {len(hashes_on_lines)} vs {len(hashes_off_lines)} lines")
			return 1
		first_diff_line = -1
		for i in range(len(hashes_on_lines)):
			if hashes_on_lines[i] != hashes_off_lines[i]:
				first_diff_line = i
				break
		if first_diff_line == -1:
			print(f"ok: frames: the {len(hashes_on_lines)} frames' hashes with the zones are those without them")
		else:
			print(f"FAIL: frames: first differing line {first_diff_line}: "
				f"'{hashes_on_lines[first_diff_line]}' vs '{hashes_off_lines[first_diff_line]}'")
			failed = True
			other_failed = True

		# Check 3: the trace.
		if not trace_path.is_file():
			print(f"FAIL: trace: {trace_path} not found")
			return 1
		with open(trace_path, "r", encoding="utf-8") as fh:
			data = json.load(fh)
		events = data.get("traceEvents", [])
		zones_events = [e for e in events if e.get("ph") == "X" and e.get("cat") == "zone"]

		# Separate by tid: 1 the master, 2 the slave (zones_out.h).
		by_cpu = (("master", sorted([e for e in zones_events if e.get("tid") == 1], key=lambda e: e.get("ts", 0))),
			("slave", sorted([e for e in zones_events if e.get("tid") == 2], key=lambda e: e.get("ts", 0))))

		expected_count = frames * count
		cycles_per_iter = {}
		for n in range(count):
			cycles_per_iter[n] = nops_cycles if zones[n][1] == loop_nops else branches_cycles
			if zones[n][1] not in (loop_nops, loop_branches):
				print(f"FAIL: zone {n}: loop {zones[n][1]} is neither nops nor branches")
				return 1

		for cpu_name, cpu_zones in by_cpu:
			if len(cpu_zones) != expected_count:
				print(f"FAIL: trace {cpu_name}: {len(cpu_zones)} zones, expected {expected_count}")
				failed = True
				other_failed = True
				continue

			for k, e in enumerate(cpu_zones):
				zone_idx = k % count
				name, loop, iterations = zones[zone_idx]
				r = k // count
				if e.get("name") != name:
					print(f"FAIL: {cpu_name} round {r}: zone {zone_idx} is named {e.get('name')!r}, not {name!r}")
					failed = True
					other_failed = True
					continue
				cpi = cycles_per_iter[zone_idx]
				if args.control:
					cpi += CONTROL_LENGTH_EXTRA
				expected_cycles = Fraction(cpi * iterations - last_saves)
				measured = int(e.get("args", {}).get("cycles", 0))
				error = abs(Fraction(measured) - expected_cycles) / expected_cycles
				# A round before the warm one runs from a cold cache, whose misses the tables don't count
				# (profile_zones_test.h): shown, not judged.
				if r < warm_round:
					print(f"info: {cpu_name} round {r} {name}: {measured} cycles, expected {expected_cycles}, "
						f"error {float(error)*100:.3f}% (cold cache, not judged)")
					continue
				zone_checks_total += 1
				if error <= TOLERANCE:
					zone_checks_passed += 1
					print(f"ok: {cpu_name} round {r} {name}: {measured} cycles, expected {expected_cycles}, "
						f"error {float(error)*100:.3f}%")
				else:
					print(f"FAIL: {cpu_name} round {r} {name}: {measured} cycles, expected {expected_cycles}, "
						f"error {float(error)*100:.3f}%")
					failed = True

				# The length in microseconds, which Perfetto shows, is the cycles at the clock.
				dur = e.get("dur", 0)
				dur_cycles = dur * CLOCK_NTSC_320_HZ / 1e6
				if abs(dur_cycles - measured) > 1:
					print(f"FAIL: {cpu_name} round {r} {name}: dur {dur} us is {dur_cycles:.1f} cycles, not {measured}")
					failed = True
					other_failed = True

		# The doubling (not in the control): the nops zones with the most and the fewest iterations, whose difference
		# is the loop's own cycles, the zone's overhead cancelled.
		if not args.control:
			nops_zones = sorted([(i, zones[i]) for i in range(count) if zones[i][1] == loop_nops], key=lambda x: x[1][2])
			if len(nops_zones) >= 2:
				least_i, least_z = nops_zones[0]
				most_i, most_z = nops_zones[-1]
				expected_diff = Fraction(nops_cycles * (most_z[2] - least_z[2]))
				for cpu_name, cpu_zones in by_cpu:
					for r in range(warm_round, frames):
						k_most = r * count + most_i
						k_least = r * count + least_i
						if k_most >= len(cpu_zones) or k_least >= len(cpu_zones):
							break
						diff = int(cpu_zones[k_most]["args"]["cycles"]) - int(cpu_zones[k_least]["args"]["cycles"])
						error_diff = abs(Fraction(diff) - expected_diff) / expected_diff
						verdict = "ok" if error_diff <= TOLERANCE else "FAIL"
						print(f"{verdict}: {cpu_name} doubling round {r}: zone {most_i} - zone {least_i} = {diff} "
							f"cycles, expected {expected_diff}, error {float(error_diff)*100:.3f}%")
						if verdict == "FAIL":
							failed = True

		# Perfetto nests the complete events of a thread, and a slice that overlaps the one before it in part is an import
		# error there (slice_spill_overlapping_complete_event): the sample's zones follow one another, so each starts
		# where the one before ended or later. The positions are printed to 4 decimals of a microsecond: that much slack.
		for cpu_name, cpu_zones in by_cpu:
			overlaps = [(a["name"], b["name"]) for a, b in zip(cpu_zones, cpu_zones[1:])
				if b["ts"] < a["ts"] + a["dur"] - NESTING_SLACK_US]
			if overlaps:
				print(f"FAIL: nesting: {len(overlaps)} of the {cpu_name}'s zones start inside the one before, "
					f"the first {overlaps[0][1]!r} inside {overlaps[0][0]!r}")
				failed = True
				other_failed = True
			else:
				print(f"ok: nesting: none of the {cpu_name}'s {len(cpu_zones)} zones overlaps the one before")

		# The two CPUs side by side: a zone of the master's and one of the slave's overlap on the timeline.
		master_zones, slave_zones = by_cpu[0][1], by_cpu[1][1]
		overlap_found = any(m["ts"] < s["ts"] + s["dur"] and s["ts"] < m["ts"] + m["dur"]
			for m in master_zones for s in slave_zones)
		if overlap_found:
			print("ok: overlap: the master's and the slave's zones run side by side")
		else:
			print("FAIL: overlap: the master's and the slave's zones never overlap")
			failed = True
			other_failed = True

		# Information: V-blank in and VDP1 draw events.
		vblank_count = sum(1 for e in events if e.get("ph") == "i" and e.get("name") == "V-blank in")
		vdp1_draw_count = sum(1 for e in events if e.get("ph") == "X" and e.get("name") == "VDP1 draw")
		print(f"info: V-blank in events: {vblank_count}, VDP1 draw events: {vdp1_draw_count}")

		# Result.
		if args.control:
			# The binary and frame checks must still pass, and every zone check must fail.
			if zone_checks_passed == 0 and zone_checks_total > 0 and not other_failed:
				print("ok: control: every zone failed")
				return 0
			print(f"FAIL: control: {zone_checks_passed} zones passed out of {zone_checks_total}"
				+ (", and a check other than the zones' lengths failed" if other_failed else ""))
			return 1
		if failed:
			print("FAILED")
			return 1
		print("PASS")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
