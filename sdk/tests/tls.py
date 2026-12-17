#!/usr/bin/env python3
"""
Name:         tls.py
Description:  Builds sdk/tests/tls and runs its disc on the native emulator (#48): each SH-2 reads and writes its
              thread-local variables and errno, and this script checks that each CPU has a block of its own, filled
              from the template.
Version:      0.2.2
Created:      24-11-2026
Modified:     16-12-2026 (0.2.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (#48): picolibc keeps errno and its other state thread-local, at GBR on the SH (janus.x),
and the reference is the C standard's and POSIX's errno values read from the toolchain's own sys/errno.h, and the
block layout janus.x gives (GBR = block - __sh32_tls_tcb_offset). The control: --control shared runs
tls_control_shared, whose slave takes the master's block, and the ten checks it breaks must all fail, each with
the value the shared block gives (the other CPU's, from tls_test.h, or the master's GBR and addresses), and no other
check may. The run exits 0 when they all did. Both discs purge each CPU's cache before it reads what the other may have
written (main.c, #378): the caches don't see each other's writes, and without the purge the master's three end
checks pass on its own cached values whatever the slave wrote.

    py sdk/tests/tls.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>] [--control shared]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was. The cmake to run is the one that configured the reference (its CMAKE_COMMAND): the first cmake
on PATH may be another one, such as an MSYS2 cmake that can't read Windows paths. CMAKE in the environment
overrides it.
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
import buildtree
import framecheck


# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The program has run by then: a disc's program starts near frame 855, after the BIOS.
FRAMES = 1380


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


def read_header(header):
	"""The TLS_ defines of tls_test.h as a dict, resolving names recursively. Raises ValueError naming what is
	missing."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	for line in text.splitlines():
		# Strip both comment styles so the value is clean.
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(r'#define\s+(TLS_\w+)\s+(.*)', line)
		if match:
			name = match.group(1)
			value = match.group(2).strip()
			if value and not value.startswith('"'):
				raw[name] = value

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name not in raw:
			raise ValueError(f"{name} not in {header}")
		value = raw[name]
		# Strip the UL suffix: after a digit there is no word boundary, so it is matched by what precedes it.
		value = re.sub(r'(?<=[0-9A-Fa-f])UL\b', '', value)
		# Parenthesised expression: resolve names inside, then evaluate.
		if value.startswith("(") and value.endswith(")"):
			inner = value[1:-1]
			def repl(m):
				return str(resolve(m.group(0), depth + 1))
			inner = re.sub(r'TLS_\w+', repl, inner)
			return eval(inner, {"__builtins__": {}}, {})
		# Hex.
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		# Decimal.
		if re.match(r'^\d+$', value):
			return int(value)
		# A name of another TLS_ define.
		if re.match(r'^TLS_\w+$', value):
			return resolve(value, depth + 1)
		raise ValueError(f"cannot resolve {name} = {value}")

	entries = {}
	for name in raw:
		entries[name] = resolve(name)
	return entries


def read_errno(toolchain):
	"""ERANGE and EINVAL from <toolchain>/sh2eb-elf/include/sys/errno.h. Raises ValueError naming what is missing."""
	path = Path(toolchain) / "sh2eb-elf" / "include" / "sys" / "errno.h"
	if not path.is_file():
		raise ValueError(f"not found: {path}")
	text = path.read_text(encoding="utf-8", errors="replace")
	values = {}
	for name in ("ERANGE", "EINVAL"):
		match = re.search(rf'#define\s+{name}\s+(\d+)', text)
		if not match:
			raise ValueError(f"{name} not in {path}")
		values[name] = int(match.group(1))
	return values


def run_case(run, cue, base, name, extra_args, offset, record_words):
	"""Runs the disc once: (code, stdout lines, stderr, the record, or None when the dump has no VDP2 VRAM)."""
	out = base / f"run-{name}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
		extra_args=extra_args)
	dump_path = out / "dump" / "vdp2-vram.bin"
	if not dump_path.is_file():
		return code, lines, stderr, None
	dump = dump_path.read_bytes()
	if len(dump) != VDP2_VRAM_SIZE:
		return code, lines, stderr, None
	record = dump[offset:offset + record_words * 4]
	if len(record) != record_words * 4:
		return code, lines, stderr, None
	words = []
	for i in range(record_words):
		words.append(int.from_bytes(record[i * 4:(i + 1) * 4], "big"))
	return code, lines, stderr, words


def main():
	parser = argparse.ArgumentParser(description="The thread-local storage test (#48): each CPU's block and errno.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["shared"],
		help="shared: the control of #48, the slave takes the master's block; every named check must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"tls: {e}")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)

	# The sdk folder comes from the build's own cache, never from this file's location.
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "tls"
	header = project / "tls_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	# The toolchain's errno values.
	toolchain = entries.get("SATURN_TOOLCHAIN")
	if not toolchain:
		print("FAIL: SATURN_TOOLCHAIN not in CMakeCache.txt")
		return 1
	try:
		errno_vals = read_errno(toolchain)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1
	erange = errno_vals["ERANGE"]
	einval = errno_vals["EINVAL"]

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-tls-"))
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

		disc_name = "tls_control_shared" if args.control else "tls"
		cue = base / "build" / f"{disc_name}.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} was not built")
			return 1

		offset = h["TLS_RECORD_OFFSET"]
		record_words = h["TLS_RECORD_WORDS"]
		done_marker = h["TLS_DONE"]
		tdata_init = h["TLS_TDATA_INIT"]
		master_tdata = h["TLS_MASTER_TDATA"]
		master_tbss = h["TLS_MASTER_TBSS"]
		slave_tdata = h["TLS_SLAVE_TDATA"]
		slave_tbss = h["TLS_SLAVE_TBSS"]
		w_master_tls = h["TLS_W_MASTER_TLS"]
		w_slave_tls = h["TLS_W_SLAVE_TLS"]
		w_tls_size = h["TLS_W_TLS_SIZE"]
		w_tcb_offset = h["TLS_W_TCB_OFFSET"]
		w_m_gbr = h["TLS_W_M_GBR"]
		w_m_tdata_addr = h["TLS_W_M_TDATA_ADDR"]
		w_m_tbss_addr = h["TLS_W_M_TBSS_ADDR"]
		w_m_errno_addr = h["TLS_W_M_ERRNO_ADDR"]
		w_m_tdata_start = h["TLS_W_M_TDATA_START"]
		w_m_tbss_start = h["TLS_W_M_TBSS_START"]
		w_m_errno_start = h["TLS_W_M_ERRNO_START"]
		w_m_errno_strtol = h["TLS_W_M_ERRNO_STRTOL"]
		w_s_gbr = h["TLS_W_S_GBR"]
		w_s_tdata_addr = h["TLS_W_S_TDATA_ADDR"]
		w_s_tbss_addr = h["TLS_W_S_TBSS_ADDR"]
		w_s_errno_addr = h["TLS_W_S_ERRNO_ADDR"]
		w_s_tdata_start = h["TLS_W_S_TDATA_START"]
		w_s_tbss_start = h["TLS_W_S_TBSS_START"]
		w_s_errno_start = h["TLS_W_S_ERRNO_START"]
		w_s_errno_strtol = h["TLS_W_S_ERRNO_STRTOL"]
		w_m_tdata_end = h["TLS_W_M_TDATA_END"]
		w_m_tbss_end = h["TLS_W_M_TBSS_END"]
		w_m_errno_end = h["TLS_W_M_ERRNO_END"]
		w_done = h["TLS_W_DONE"]

		code, lines, stderr, record = run_case(run, cue, base, "main", [], offset, record_words)
		if code not in (0, 1):
			print(f"FAIL: {run.kind} on {cue.name}, {FRAMES} frames (exit {code})\n" + "\n".join(lines)
				+ f"\n{stderr[-2000:]}")
			return 1
		if record is None:
			print(f"FAIL: no vdp2-vram.bin of {VDP2_VRAM_SIZE} bytes in the dump")
			return 1

		checks = []

		# done
		got = record[w_done]
		expected = done_marker
		checks.append(("done", got, expected))

		# tcb offset
		got = min(record[w_tcb_offset], 8)
		expected = 8
		checks.append(("tcb offset", got, expected))

		# master gbr
		got = record[w_m_gbr]
		expected = record[w_master_tls] - record[w_tcb_offset]
		checks.append(("master gbr", got, expected))

		# slave gbr
		got = record[w_s_gbr]
		expected = record[w_slave_tls] - record[w_tcb_offset]
		checks.append(("slave gbr", got, expected))

		# master addresses in its block
		block = record[w_master_tls]
		size = record[w_tls_size]
		for name, addr in (("tdata addr", record[w_m_tdata_addr]),
			("tbss addr", record[w_m_tbss_addr]),
			("errno addr", record[w_m_errno_addr])):
			got = 1 if (block <= addr < block + size) else 0
			expected = 1
			checks.append((f"master {name} in its block", got, expected))

		# slave addresses in its block
		block = record[w_slave_tls]
		size = record[w_tls_size]
		for name, addr in (("tdata addr", record[w_s_tdata_addr]),
			("tbss addr", record[w_s_tbss_addr]),
			("errno addr", record[w_s_errno_addr])):
			got = 1 if (block <= addr < block + size) else 0
			expected = 1
			checks.append((f"slave {name} in its block", got, expected))

		# master tdata start
		got = record[w_m_tdata_start]
		expected = tdata_init
		checks.append(("master tdata start", got, expected))

		# master tbss start
		got = record[w_m_tbss_start]
		expected = 0
		checks.append(("master tbss start", got, expected))

		# master errno start
		got = record[w_m_errno_start]
		expected = 0
		checks.append(("master errno start", got, expected))

		# master errno after strtol
		got = record[w_m_errno_strtol]
		expected = erange
		checks.append(("master errno after strtol", got, expected))

		# slave tdata start
		got = record[w_s_tdata_start]
		expected = tdata_init
		checks.append(("slave tdata start", got, expected))

		# slave tbss start
		got = record[w_s_tbss_start]
		expected = 0
		checks.append(("slave tbss start", got, expected))

		# slave errno start
		got = record[w_s_errno_start]
		expected = 0
		checks.append(("slave errno start", got, expected))

		# slave errno after strtol
		got = record[w_s_errno_strtol]
		expected = einval
		checks.append(("slave errno after strtol", got, expected))

		# master tdata end
		got = record[w_m_tdata_end]
		expected = master_tdata
		checks.append(("master tdata end", got, expected))

		# master tbss end
		got = record[w_m_tbss_end]
		expected = master_tbss
		checks.append(("master tbss end", got, expected))

		# master errno end
		got = record[w_m_errno_end]
		expected = erange
		checks.append(("master errno end", got, expected))

		passed = 0
		for name, got, expected in checks:
			if got == expected:
				print(f"ok   {name}")
				passed += 1
			else:
				print(f"FAIL {name}: got 0x{got:08X}, expected 0x{expected:08X}")
		print(f"checks: {passed} passed of {len(checks)}")

		if args.control:
			# What the shared block gives in each of the ten checks it breaks: a check that fails with another value
			# failed for another reason, such as a program that never got there. The slave's addresses are the
			# master's, so none is in its own block (0), and their words must be the master's themselves.
			control_values = {
				"slave gbr": record[w_m_gbr],
				"slave tdata addr in its block": 0,
				"slave tbss addr in its block": 0,
				"slave errno addr in its block": 0,
				"slave tdata start": master_tdata,
				"slave tbss start": master_tbss,
				"slave errno start": erange,
				"master tdata end": slave_tdata,
				"master tbss end": slave_tbss,
				"master errno end": einval,
			}
			control_failed = 0
			reasons = []
			for name, got, expected in checks:
				if name not in control_values:
					if got != expected:
						reasons.append(f"{name} failed, and a shared block doesn't change it")
				elif got == expected:
					reasons.append(f"{name} passed")
				elif got != control_values[name]:
					reasons.append(f"{name} failed with 0x{got:08X}, not the shared block's 0x{control_values[name]:08X}")
				else:
					control_failed += 1
			for name, m, s in (("tdata", w_m_tdata_addr, w_s_tdata_addr), ("tbss", w_m_tbss_addr, w_s_tbss_addr),
				("errno", w_m_errno_addr, w_s_errno_addr)):
				if record[s] != record[m]:
					reasons.append(f"the slave's {name} address 0x{record[s]:08X} is not the master's 0x{record[m]:08X}")
			for reason in reasons:
				print(f"control: {reason}")
			if control_failed == len(control_values) and not reasons:
				print("control: 10 of 10 of the control's checks failed, as they must, each with the shared block's value")
				return 0
			else:
				print(f"control: {control_failed} of 10 of the control's checks failed with the shared block's value, "
					"and they all must")
				return 1
		else:
			if passed == len(checks):
				print("PASS")
				return 0
			print("FAILED")
			return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
