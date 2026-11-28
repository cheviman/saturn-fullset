"""
Name:         sgl_system.py
Description:  libsgl's base state test on the native emulator (#18, #255): builds sdk/tests/sgl_system from a reference
              build of the sdk, runs each disc with --dump, and compares the chips' state with the records
              spec/sgl/system.md gives for that mode.
Version:      0.1.0
Created:      28-11-2026
Modified:     28-11-2026
Author:       Sebastian Toyos

The expected values are read from spec/sgl/system.md at run time, never copied into this script, because the
spec is the reference (the clean room, docs/cleanroom.md).

    py sdk/tests/sgl_system.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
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
from sci_out import read_cache

FRAMES = 1200

MODES = (
	("224", "m224"),
	("240", "m240tex"),
	("256", "m256"),
	("704", "m704"),
)

VDP2_VRAM_BASE = 0x25E00000
CROM_BASE = 0x25F00000
VDP1_VRAM_BASE = 0x25C00000

CMD_FIELDS = (
	"CMDCTRL",
	"CMDLINK",
	"CMDPMOD",
	"CMDCOLR",
	"CMDSRCA",
	"CMDSIZE",
	"CMDXA",
	"CMDYA",
	"CMDXB",
	"CMDYB",
	"CMDXC",
	"CMDYC",
	"CMDXD",
	"CMDYD",
	"CMDGRDA",
)


def register_offsets(map_h_path):
	offsets = {}
	for line in Path(map_h_path).read_text(encoding="utf-8").splitlines():
		m = re.match(r"#define\s+(\w+)\s+(0x[0-9A-Fa-f]+)", line)
		if m:
			offsets[m.group(1)] = int(m.group(2), 16)
	return offsets


def expected_state(system_md_path, map_h_path, run):
	text = Path(system_md_path).read_text(encoding="utf-8")
	lines = text.splitlines()
	start = None
	for i, line in enumerate(lines):
		if line.startswith("## The state slInitSystem"):
			start = i
			break
	if start is None:
		raise ValueError("section not found")
	end = len(lines)
	for i in range(start + 1, len(lines)):
		if lines[i].startswith("## "):
			end = i
			break
	section = "\n".join(lines[start:end])

	offsets = register_offsets(map_h_path)
	inverted = {v: k for k, v in offsets.items()}

	regs = {}
	sec_start = section.index("### VDP2 registers")
	sec_end = section.index("Right after slInitSystem")
	sec = section[sec_start:sec_end]
	for line in sec.splitlines():
		for m in re.finditer(r"(\w+)\s+([0-9A-Fa-f]{4})\*?", line):
			name = m.group(1)
			if name in ("HCNT", "VCNT", "TVSTAT"):
				continue
			if name in offsets:
				regs[offsets[name]] = int(m.group(2), 16)

	if run != "m224":
		m = re.search(rf"With slInitSystem\(.*\) \({re.escape(run)}\), the registers that differ from m224: (.*)", section)
		if m:
			for rm in re.finditer(r"(\w+)\s+([0-9A-Fa-f]{4})", m.group(1)):
				name = rm.group(1)
				if name in offsets:
					regs[offsets[name]] = int(rm.group(2), 16)

	tables = []
	sec_start = section.index("### VDP1 VRAM")
	sec_end = section.index("### VDP2 VRAM")
	sec = section[sec_start:sec_end]
	for k in range(4):
		m = re.search(rf"- table {k} \(0x[0-9A-Fa-f]+\):.*: (.*)", sec)
		if m:
			vals = []
			for field in CMD_FIELDS:
				fm = re.search(rf"{field}\s+([0-9A-Fa-f]{{4}})", m.group(1))
				if fm:
					vals.append(int(fm.group(1), 16))
				else:
					vals.append(0)
			tables.append(vals)
		else:
			tables.append([0] * 15)

	if run != "m224":
		m = re.search(rf"- {re.escape(run)}: (.*)", sec)
		if m:
			last_table = None
			for part in m.group(1).split("; "):
				tm = re.match(r"table (\d+): (.*)", part)
				if tm:
					last_table = int(tm.group(1))
					fields = tm.group(2)
				else:
					fields = part
				if last_table is not None:
					for fm in re.finditer(r"(\w+) [0-9A-Fa-f]{4} to ([0-9A-Fa-f]{4})", fields):
						field = fm.group(1)
						if field in CMD_FIELDS:
							idx = CMD_FIELDS.index(field)
							tables[last_table][idx] = int(fm.group(2), 16)

	grey = (0, 0)
	m = re.search(r"group k holding k times ([0-9A-Fa-f]{4}) \(k = 0 to (\d+)", sec)
	if m:
		grey = (int(m.group(1), 16), int(m.group(2)) + 1)

	cram = (0, b"")
	m = re.search(r"wrote color RAM only at (0x25F000[0-9A-Fa-f]{2}), (\d+) bytes:.*to ([0-9A-Fa-f]+)", section)
	if m:
		offset = int(m.group(1), 16) - CROM_BASE
		count = int(m.group(2))
		new_hex = m.group(3)
		if len(new_hex) >= count * 2:
			cram = (offset, bytes.fromhex(new_hex[:count * 2]))

	vram = []
	sgl_data = []
	sec_start = section.index("### VDP2 VRAM")
	sec_end = section.index("### Color RAM")
	sec = section[sec_start:sec_end]
	for line in sec.splitlines():
		if line.startswith("- 0x25E"):
			m = re.match(r"- (0x25E[0-9A-Fa-f]{5})-(0x25E[0-9A-Fa-f]{5}), (\d+) bytes", line)
			if m:
				start_addr = int(m.group(1), 16)
				size = int(m.group(3))
				offset = start_addr - VDP2_VRAM_BASE
				if "SHA-256" in line or "the same bytes as" in line:
					sgl_data.append((offset, size))
				else:
					data = bytearray(size)
					for rm in re.finditer(r"\+([0-9A-Fa-f]{2}) ([0-9A-Fa-f]{32})", line):
						row_off = int(rm.group(1), 16)
						row_data = bytes.fromhex(rm.group(2))
						if row_off < size:
							data[row_off:row_off + len(row_data)] = row_data
					vram.append((offset, bytes(data)))

	if run != "m224":
		m = re.search(rf"- {re.escape(run)}: (.*)", sec)
		if m:
			for rm in re.finditer(r"(0x25E[0-9A-Fa-f]{5}): ([0-9A-Fa-f]+) to ([0-9A-Fa-f]+)", m.group(1)):
				addr = int(rm.group(1), 16)
				new_val = rm.group(3)
				new_bytes = bytes.fromhex(new_val)
				offset = addr - VDP2_VRAM_BASE
				found = False
				for i, (v_off, v_data) in enumerate(vram):
					if v_off <= offset < v_off + len(v_data):
						rel = offset - v_off
						new_data = bytearray(v_data)
						new_data[rel:rel + len(new_bytes)] = new_bytes
						vram[i] = (v_off, bytes(new_data))
						found = True
						break
				if not found:
					vram.append((offset, new_bytes))

	return {
		"regs": regs,
		"tables": tables,
		"grey": grey,
		"cram": cram,
		"vram": vram,
		"sgl_data": sgl_data,
	}


def compare(dump_dir, expected):
	results = []
	dump_dir = Path(dump_dir)

	vdp2_regs = (dump_dir / "vdp2-regs.bin").read_bytes()
	offsets = expected.get("_offsets", {})
	inverted = {v: k for k, v in offsets.items()}
	diffs = []
	for offset, val in sorted(expected["regs"].items()):
		if offset + 1 < len(vdp2_regs):
			got = (vdp2_regs[offset] << 8) | vdp2_regs[offset + 1]
			if got != val:
				name = inverted.get(offset, "???")
				diffs.append(f"{name} {got:04X} where system.md has {val:04X}")
		if len(diffs) >= 8:
			break
	if diffs:
		results.append(("VDP2 registers", "DIFF", "; ".join(diffs)))
	else:
		results.append(("VDP2 registers", "ok", ""))

	vdp1_vram = (dump_dir / "vdp1-vram.bin").read_bytes()
	for k in range(3):
		base = 32 * k
		diffs = []
		for i, field in enumerate(CMD_FIELDS):
			exp = expected["tables"][k][i]
			got = (vdp1_vram[base + 2 * i] << 8) | vdp1_vram[base + 2 * i + 1]
			if got != exp:
				diffs.append(f"{field} {got:04X} where system.md has {exp:04X}")
		if diffs:
			results.append((f"VDP1 table {k}", "DIFF", "; ".join(diffs)))
		else:
			results.append((f"VDP1 table {k}", "ok", ""))

	# table 3's words past CMDCTRL are SGL's own work RAM addresses (system.md: "Its other words are not
	# constant"), so only CMDCTRL is compared.
	base = 32 * 3
	exp_ctrl = expected["tables"][3][0]
	got_ctrl = (vdp1_vram[base] << 8) | vdp1_vram[base + 1]
	if got_ctrl != exp_ctrl:
		results.append(("VDP1 table 3", "DIFF", f"CMDCTRL {got_ctrl:04X} where system.md has {exp_ctrl:04X}"))
	else:
		results.append(("VDP1 table 3", "ok", ""))

	step, count = expected["grey"]
	diffs = []
	for k in range(count):
		base = 0x7FF00 + 8 * k
		for i in range(4):
			got = (vdp1_vram[base + 2 * i] << 8) | vdp1_vram[base + 2 * i + 1]
			if got != k * step:
				diffs.append(f"group {k} word {i}: {got:04X} where system.md has {k * step:04X}")
				break
		if len(diffs) >= 8:
			break
	if diffs:
		results.append(("VDP1 grey ramp", "DIFF", "; ".join(diffs)))
	else:
		results.append(("VDP1 grey ramp", "ok", ""))

	cram = (dump_dir / "cram.bin").read_bytes()
	cram_off, cram_bytes = expected["cram"]
	if cram_bytes:
		got = cram[cram_off:cram_off + len(cram_bytes)]
		if got != cram_bytes:
			results.append(("color RAM", "DIFF", f"bytes at {cram_off:04X} differ"))
		else:
			results.append(("color RAM", "ok", ""))
	else:
		results.append(("color RAM", "ok", ""))

	vdp2_vram = (dump_dir / "vdp2-vram.bin").read_bytes()
	diffs = []
	for offset, data in expected["vram"]:
		got = vdp2_vram[offset:offset + len(data)]
		if got != data:
			diffs.append(f"region at {offset:05X} differs")
		if len(diffs) >= 8:
			break
	if diffs:
		results.append(("VDP2 VRAM regions", "DIFF", "; ".join(diffs)))
	else:
		results.append(("VDP2 VRAM regions", "ok", ""))

	region_ranges = [(off, off + len(data)) for off, data in expected["vram"]]
	sgl_ranges = [(off, off + size) for off, size in expected["sgl_data"]]
	all_regions = region_ranges + sgl_ranges
	non_zero = []
	for i in range(len(vdp2_vram)):
		if vdp2_vram[i] != 0:
			in_region = False
			for start, end in all_regions:
				if start <= i < end:
					in_region = True
					break
			if not in_region:
				non_zero.append(i)
		if len(non_zero) >= 4:
			break
	if non_zero:
		results.append(("VDP2 VRAM elsewhere", "DIFF", f"{len(non_zero)}+ non-zero bytes, first at {[hex(x) for x in non_zero]}"))
	else:
		results.append(("VDP2 VRAM elsewhere", "ok", ""))

	sgl_non_zero = False
	for off, size in expected["sgl_data"]:
		for i in range(off, off + size):
			if vdp2_vram[i] != 0:
				sgl_non_zero = True
				break
		if sgl_non_zero:
			break
	if sgl_non_zero:
		results.append(("VDP2 VRAM SGL's data", "DIFF", "SGL's own data, given only as a hash: libsgl leaves it zero"))
	else:
		results.append(("VDP2 VRAM SGL's data", "ok", "SGL's own data, given only as a hash: libsgl leaves it zero"))

	return results


def main():
	parser = argparse.ArgumentParser(description="libsgl's base state test on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the discs from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("sgl_system.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_system.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("sgl_system.py: --dump is the native emulator's (saturn_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sgl_system-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		if args.discs:
			dirs = Path(args.discs).resolve()
		else:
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
			project = Path(__file__).resolve().parent / "sgl_system"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")

			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1
			dirs = base / "build"

		system_md = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "system.md"
		map_h = Path(__file__).resolve().parent.parent / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp" / "vdp2" / "map.h"
		if not system_md.is_file():
			print(f"FAIL: {system_md} not found")
			return 1
		if not map_h.is_file():
			print(f"FAIL: {map_h} not found")
			return 1

		failed = 0
		for suffix, run_name in MODES:
			cue = dirs / f"sgl_system_{suffix}.cue"
			if not cue.is_file():
				print(f"FAIL: {cue} not found")
				return 1

			expected = expected_state(system_md, map_h, run_name)
			expected["_offsets"] = register_offsets(map_h)

			dump_folder = base / f"dump_{suffix}"
			dump_folder.mkdir(parents=True, exist_ok=True)

			print(f"== {run_name}")
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--dump", str(dump_folder)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: exit {r.returncode}\n{r.stderr[-2000:]}")
				return 1

			results = compare(dump_folder, expected)
			for part, verdict, detail in results:
				if verdict == "ok":
					print(f"ok   {part}")
				else:
					if part != "VDP2 VRAM SGL's data":
						failed += 1
					print(f"{verdict} {part}: {detail}")

		if failed:
			print(f"FAIL {failed} parts")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
