#!/usr/bin/env python3
"""
Name:         region.py
Description:  Builds sdk/tests/region and runs its four discs (IP_AREAS J, U, E, JUE) and its control on the native
              emulator with the JP, US and European BIOSes: each disc must boot on exactly the consoles its field
              names, and the control, the IP.BIN the build gave before #39, must boot on none.
Version:      0.1.3
Created:      25-11-2026
Modified:     16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.2: the tree's Janus, buildtree.janus_args; the control's IP.BIN from the stage the
              project links, #622)
Author:       Sebastian Toyos

Why it is built this way (#39): a console boots a disc when the IP.BIN's areas field holds the console's area
symbol and the console's area code is among the IP.BIN's first N area codes, N the field's symbols (measured,
docs/decisions.md). The build writes the field from IP_AREAS and one code per symbol, in its order. The BIOS is
the console's own code; the console itself is not measured, #1-#3. The control is what the build gave before:
IP_AREAS U with libyaul's four area codes, its field U and the US code third, so it must boot nowhere. The area
codes are libyaul's, never opened (the clean room), only passed to the assembler.

    py sdk/tests/region.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios-dir DIR] [--keep <folder>]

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

# The program has run by then: the stdio disc's program started at frame 656 with the JP BIOS, 667 with the US one
# and 568 with the European one, measured 25-11-2026 with the ODE.
FRAMES = 1180

DISCS = {"region_j": "J", "region_u": "U", "region_e": "E", "region_jue": "JUE"}
# The area symbol of the console each BIOS runs as on the native emulator: the area code comes from the BIOS
# (system_bus.cpp's _detectAreaBios: the Japanese dump is Japan; the US/EU dump is Europe PAL when its file name
# says EUR, else North America).
CONSOLES = {"jp": "J", "us": "U", "eur": "E"}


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
	"""The REGION_ defines of region_test.h as a dict, resolving names recursively. Raises ValueError naming what is
	missing."""
	text = header.read_text(encoding="utf-8", errors="replace")
	raw = {}
	for line in text.splitlines():
		# Strip both comment styles so the value is clean.
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(r'#define\s+(REGION_\w+)\s+(.*)', line)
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
			inner = re.sub(r'REGION_\w+', repl, inner)
			return eval(inner, {"__builtins__": {}}, {})
		# Hex.
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		# Decimal.
		if re.match(r'^\d+$', value):
			return int(value)
		# A name of another REGION_ define.
		if re.match(r'^REGION_\w+$', value):
			return resolve(value, depth + 1)
		raise ValueError(f"cannot resolve {name} = {value}")

	entries = {}
	for name in raw:
		entries[name] = resolve(name)
	return entries


def run_case(run, cue, base, name, offset, record_words):
	"""Runs the disc once: (code, stdout lines, stderr, the record, or None when the dump has no VDP2 VRAM)."""
	out = base / f"run-{name}"
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump",
		extra_args=[])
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


def build_control(base, toolchain, libyaul_ip_dir, host_tools, project_build):
	"""Builds the control disc from the project build's region_u.ip/ip.sx. Returns the cue path, or None on failure."""
	control_dir = base / "control"
	if control_dir.exists():
		shutil.rmtree(control_dir)
	control_dir.mkdir(parents=True)

	sx_path = project_build / "region_u.ip" / "ip.sx"
	if not sx_path.is_file():
		print(f"FAIL control: not found: {sx_path}")
		return None

	text = sx_path.read_text(encoding="utf-8")
	lines = text.splitlines()

	# Find the sys_are lines.
	sys_are_lines = []
	for i, line in enumerate(lines):
		if "sys_are" in line:
			sys_are_lines.append(i)

	if len(sys_are_lines) != 1 or lines[sys_are_lines[0]].strip() != '.incbin "blobs/sys_areu.bin"':
		found = [lines[i] for i in sys_are_lines]
		print(f"FAIL control: expected exactly one sys_are line in {sx_path}, found {len(sys_are_lines)}: {found}")
		return None

	idx = sys_are_lines[0]
	# Replace the one line with the four area codes.
	new_lines = [
		'.incbin "blobs/sys_arej.bin"',
		'.incbin "blobs/sys_aret.bin"',
		'.incbin "blobs/sys_areu.bin"',
		'.incbin "blobs/sys_aree.bin"',
	]
	lines[idx:idx + 1] = new_lines

	ip_sx_path = control_dir / "ip.sx"
	# The last line ends with its newline: without it the assembler takes the file's end for the middle of a
	# comment and, with --fatal-warnings, stops.
	ip_sx_path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")

	exe = ".exe" if os.name == "nt" else ""
	as_path = Path(toolchain) / "bin" / f"sh2eb-elf-as{exe}"
	gcc_path = Path(toolchain) / "bin" / f"sh2eb-elf-gcc{exe}"
	satdisc_path = Path(host_tools) / f"satdisc{exe}"

	# Assemble.
	cmd = [str(as_path), "--fatal-warnings", f"-I{libyaul_ip_dir}", "-o", "ip.o", "ip.sx"]
	r = subprocess.run(cmd, cwd=str(control_dir), capture_output=True, text=True)
	if r.returncode != 0:
		print(f"FAIL control: {' '.join(cmd)}")
		print(r.stderr)
		return None

	# Link.
	# ip.specs and ip.x are Janus's, staged beside its libraries (saturn_add_disc's -B): the project's own Janus's
	# stage, or the tree's it links (#622), as the project's cache says.
	stage_lib = Path(read_cache(Path(project_build) / "CMakeCache.txt")["SATURN_JANUS_STAGE_BUILT"])
	cmd = [str(gcc_path), "-nostdlib", "-m2", "-mb", "-nostartfiles", f"-B{stage_lib}",
		"-specs=ip.specs", "-o", "IP.BIN", "ip.o"]
	r = subprocess.run(cmd, cwd=str(control_dir), capture_output=True, text=True)
	if r.returncode != 0:
		print(f"FAIL control: {' '.join(cmd)}")
		print(r.stderr)
		return None

	# satdisc iso.
	cd_dir = project_build / "region_u.cd"
	cmd = [str(satdisc_path), "iso", str(cd_dir), str(control_dir / "IP.BIN"), str(control_dir), "region_u_control"]
	r = subprocess.run(cmd, cwd=str(control_dir), capture_output=True, text=True)
	if r.returncode != 0:
		print(f"FAIL control: {' '.join(cmd)}")
		print(r.stderr)
		return None

	# satdisc cue.
	audio_dir = control_dir / "audio"
	audio_dir.mkdir(exist_ok=True)
	cmd = [str(satdisc_path), "cue", str(audio_dir), str(control_dir / "region_u_control.iso")]
	r = subprocess.run(cmd, cwd=str(control_dir), capture_output=True, text=True)
	if r.returncode != 0:
		print(f"FAIL control: {' '.join(cmd)}")
		print(r.stderr)
		return None

	return control_dir / "region_u_control.cue"


def main():
	parser = argparse.ArgumentParser(description="The disc region test (#39): each disc boots on exactly the consoles its field names.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None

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
	project = sdk / "tests" / "region"
	header = project / "region_test.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		h = read_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	# The toolchain and host tools.
	toolchain = entries.get("SATURN_TOOLCHAIN")
	if not toolchain:
		print("FAIL: SATURN_TOOLCHAIN not in CMakeCache.txt")
		return 1
	host_tools = entries.get("SATURN_HOST_TOOLS")
	if not host_tools:
		print("FAIL: SATURN_HOST_TOOLS not in CMakeCache.txt")
		return 1
	libyaul_ip_dir = entries.get("LIBYAUL_IP_DIR")
	if not libyaul_ip_dir:
		print("FAIL: LIBYAUL_IP_DIR not in CMakeCache.txt")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	# Resolve the runs for each BIOS key.
	runs = {}
	for key in ("jp", "us", "eur"):
		bios_args = argparse.Namespace(**vars(args))
		bios_args.bios = key
		try:
			runs[key] = framecheck.resolve_run(bios_args)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1
		print(f"emulator ({key}): {runs[key]}")

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-region-"))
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

		project_build = base / "build"

		# Build the control.
		control_cue = build_control(base, toolchain, libyaul_ip_dir, host_tools, project_build)
		if control_cue is None:
			return 1

		offset = h["REGION_RECORD_OFFSET"]
		record_words = 1
		ran_marker = h["REGION_RAN"]

		all_ok = True

		# Run each disc with each BIOS.
		for disc, areas in DISCS.items():
			cue = project_build / f"{disc}.cue"
			if not cue.is_file():
				print(f"FAIL: {cue} was not built")
				return 1
			for key in ("jp", "us", "eur"):
				run = runs[key]
				code, lines, stderr, record = run_case(run, cue, base, f"{disc}-{key}", offset, record_words)
				if code not in (0, 1):
					print(f"FAIL {disc} {key}: no VDP2 VRAM in the dump (exit {code})\n{stderr[-400:]}")
					all_ok = False
					continue
				if record is None:
					print(f"FAIL {disc} {key}: no VDP2 VRAM in the dump (exit {code})\n{stderr[-400:]}")
					all_ok = False
					continue
				word = record[0]
				ran = (word == ran_marker)
				symbol = CONSOLES[key]
				should_run = symbol in areas
				if ran and should_run:
					print(f"ok {disc} {key} ran")
				elif ran and not should_run:
					print(f"FAIL {disc} {key}: ran, but the field {areas} does not name {symbol}")
					all_ok = False
				elif not ran and should_run:
					print(f"FAIL {disc} {key}: refused, but the field {areas} names {symbol}")
					all_ok = False
				else:
					print(f"ok {disc} {key} refused")

		# Run the control with each BIOS.
		for key in ("jp", "us", "eur"):
			run = runs[key]
			code, lines, stderr, record = run_case(run, control_cue, base, f"region_u_control-{key}", offset, record_words)
			if code not in (0, 1):
				print(f"FAIL region_u_control {key}: no VDP2 VRAM in the dump (exit {code})\n{stderr[-400:]}")
				all_ok = False
				continue
			if record is None:
				print(f"FAIL region_u_control {key}: no VDP2 VRAM in the dump (exit {code})\n{stderr[-400:]}")
				all_ok = False
				continue
			word = record[0]
			ran = (word == ran_marker)
			if ran:
				print(f"FAIL region_u_control {key}: ran, but the control must boot nowhere")
				all_ok = False
			else:
				print(f"ok region_u_control {key} refused")

		if all_ok:
			print("PASS")
			return 0
		print("FAILED")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
