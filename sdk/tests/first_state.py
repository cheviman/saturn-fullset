#!/usr/bin/env python3
"""
Name:         first_state.py
Description:  Janus's first state (#584): the base state's and the cell set's generators in --check mode, then
              sdk/tests/first_state's two discs built from the SDK's build and run on the native emulator: after
              first_state_set, VDP2 VRAM, VDP2's registers, VDP1 VRAM's command tables and grey tables, color RAM,
              VDP1's registers and the system clock must be what the disc's description says. The control disc
              changes one thing of each part after the init and asks for the 320 family's clock: every part of it
              must fail.
Version:      0.2.0
Created:      09-12-2026
Modified:     26-12-2026 (0.2.0: --events' window is where the program starts, not where the console's BIOS starts it,
              so it runs on chevoz's boot ROM too, cheviman/saturn-chevoz#335),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026
Author:       Sebastian Toyos

The expected state is computed here from the description's sources, not from a run: the base state's arrays as
first-state-base.inc holds them (gen_first_state_base.py checks them against spec/sgl/system.md first), the cell set
as first-state-cells.bin holds it, the disc's own words (first_state/first_state_test.h), and the rules the steps
follow, from the manuals: TVMD's LSMD, VRESO and HRESO fields (ST-058-R2 TVMD, p. 17), the clipping corner
(width - 1, height - 1) and the local origin (width / 2, height / 2) (ST-013-R3 7.1 to 7.3, p. 110-116), a command
table's words written only where its mask has a bit, the others left as the disc filled them.

Where each part is read:
- VDP2 VRAM, VDP2's registers, VDP1 VRAM and color RAM: the native's --dump at frame 1380, all of VDP2 VRAM, the 144
  register words but TVSTAT, HCNT and VCNT (read-only, ST-058-R2 16.1), VDP1's four command tables and its 32 grey
  tables, and the color RAM words the base state writes.
- VDP1's registers, which can't be read back: the native's --events over the 160 frames from 75 before the program's
  start (framecheck.py's program_start; 780 to 940 with the console's BIOS), the VDP1 register writes
  between the disc's two marks (reads of the SCU's VER around the init, interrupts masked between them), which must
  be the base state's six in order.
- The clock: the samples of the native's --audio from frame 1380 to frame 1680, 300 fields of 352 by 240 after the
  init, against the console's field in the 352 family on its own clock (478,660 cycles at 28.6364 MHz: ST-169-R1
  Table 1.1, sdk/tests/field_length, #197), within a tenth of a field. On the 320 mode's clock, the control's, each
  field is 6.6% longer, some 14,500 samples over the 300 (sgl_system.py's constants, #269).

The control changes the binary: its main is longer (nm -S), which is checked before any run is read.

    py sdk/tests/first_state.py <the SDK's build> [--keep <folder>] [--emulator ...] [--bios ...]

--bios may be chevoz's own boot ROM for the checks (chevoz-bootrom.bin): the parts that fail then say what it leaves
differently from the console's BIOS. The program's start needs janus (framecheck.py's find_janus).

The build is the one the libraries were built in (its CMakeCache.txt gives the toolchain, the generator and the
settings); the discs are built in a project of their own, in --keep's folder or a temporary one.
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
from sgl_system import AUDIO_HZ, CLOCK_352_HZ, FIELD_CYCLES_352, FIELD_TOLERANCE, wav_samples

HERE = Path(__file__).resolve().parent
SDK = HERE.parent
FIRST_STATE = SDK / "janus" / "libjanus" / "kernel" / "sys"
BASE_INC = FIRST_STATE / "first-state-base.inc"
CELLS_BIN = FIRST_STATE / "first-state-cells.bin"
GENERATORS = ("gen_first_state_base.py", "gen_first_state_cells.py")
TEST_H = HERE / "first_state" / "first_state_test.h"
VDP1_MAP_H = SDK / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp" / "vdp1" / "map.h"
VDP2_MAP_H = SDK / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp" / "vdp2" / "map.h"
DISCS = ("first_state", "first_state_control")

# The runs: the dump's frame, after the program's start (near frame 855 for an SDK disc on the console's BIOS,
# sdk-discs-boot-frames; far sooner on chevoz's boot ROM) and the init; the audio's second frame, 300 fields later.
FRAMES = 1380
AUDIO_LATE_FRAMES = 1680
# The --events window, which holds main's start, in frames around the program's: who starts the program says when.
EVENTS_BEFORE = 75
EVENTS_AFTER = 85

# The 352 family's field on its own clock, in --audio's samples (737.1).
FIELD_SAMPLES_352 = AUDIO_HZ * FIELD_CYCLES_352 / CLOCK_352_HZ

# The chips' places (the bus's cache-through addresses, Janus's vdp1/map.h, vdp2/map.h, vdp2/vram.h, vdp2/cram.h):
# VDP1 VRAM at 25C00000H, VDP2 VRAM at 25E00000H, color RAM at 25F00000H, VDP1's registers at 25D00000H.
VDP1_VRAM_BASE = 0x25C00000
VDP2_VRAM_BASE = 0x25E00000
CRAM_BASE = 0x25F00000
VDP1_REGS_BASE = 0x25D00000
VDP2_VRAM_BYTES = 0x80000
# --events prints addresses in 27 bits (sgl_system.py's ADDRESS_BITS); the mark is a read of the SCU's VER by the
# program, whose code runs from the IP's first read address, 06004000H, to high work RAM's end, 06100000H.
ADDRESS_BITS = 0x07FFFFFF
MARK_ADDRESS = 0x05FE00C8
PROGRAM_BASE = 0x06004000
HWRAM_END = 0x06100000
VDP1_REGS_EVENTS = VDP1_REGS_BASE & ADDRESS_BITS
VDP1_REGS_BYTES = 0x18

# VDP2's registers: 144 words; TVSTAT, HCNT and VCNT are the chip's own (ST-058-R2 16.1, read-only).
VDP2_REG_COUNT = 144
VDP2_READ_ONLY = ("TVSTAT", "HCNT", "VCNT")
# TVMD's fields (ST-058-R2 TVMD, p. 17).
TVMD_LSMD_SHIFT = 6
TVMD_VRESO_SHIFT = 4
TVMD_FIELDS = 0x00C0 | 0x0030 | 0x0007
# LSMD's code by the disc's FS_LSMD (vdp2_tvmd_interlace_t: none, single, double; p. 17: 00, 10, 11).
LSMD_CODES = (0x0, 0x2, 0x3)

# VDP1's command tables: 16 words each (32 bytes, ST-013-R3 5.4, p. 66), 15 of them a table's (CMDCTRL to CMDGRDA)
# and the 16th the dummy; CMDXA, CMDYA, CMDXC and CMDYC are words 6, 7, 10 and 11 (6.7, p. 105).
TABLE_WORDS = 16
TABLE_FIELDS = 15
CMD_XA, CMD_YA, CMD_XC, CMD_YC = 6, 7, 10, 11
SYSTEM_CLIP, USER_CLIP, LOCAL = 0, 1, 2


def parse_test_h(path):
	d = {}
	for m in re.finditer(r"^#define\s+(FS_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", path.read_text(encoding="utf-8"), re.M):
		d[m.group(1)] = int(m.group(2), 0)
	return d


def register_offsets(map_h):
	"""Register name -> offset from a Janus map.h's #define NAME 0x....UL lines."""
	return {m.group(1): int(m.group(2), 16)
		for m in re.finditer(r"^#define\s+([A-Z0-9]+)\s+0x([0-9A-Fa-f]+)UL\b", map_h.read_text(encoding="utf-8"), re.M)}


def array_body(text, name):
	m = re.search(rf"\b{name}\[[^\]]*\][^=]*= \{{(.*?)\n\}};", text, re.S)
	if m is None:
		raise ValueError(f"first-state-base.inc has no {name}")
	return m.group(1)


def hex_values(body, digits):
	return [int(v, 16) for v in re.findall(rf"0x([0-9A-F]{{{digits}}})\b", body)]


def base_state(text, vdp1_regs):
	"""The base state's arrays as first-state-base.inc holds them."""
	base = {"vdp2_regs": hex_values(array_body(text, "first_state_base_vdp2_regs"), 4)}
	blocks = []
	for m in re.finditer(r"\{ 0x([0-9A-F]{8}), (_first_state_base_vdp2_vram_\d+), (\d+) \}",
		array_body(text, "first_state_base_vdp2_vram")):
		data = bytes(hex_values(array_body(text, m.group(2)), 2))
		if len(data) != int(m.group(3)):
			raise ValueError(f"{m.group(2)} holds {len(data)} bytes, its block says {m.group(3)}")
		blocks.append((int(m.group(1), 16), data))
	base["vdp2_vram"] = blocks
	base["cmdt_masks"] = hex_values(re.search(r"first_state_base_vdp1_cmdt_masks\[[^=]*= \{([^}]*)\}", text).group(1), 4)
	base["cmdt"] = [hex_values(row, 4) for row in re.findall(r"\{([^{}]*)\}", array_body(text, "first_state_base_vdp1_cmdt"))]
	base["greys_address"] = int(re.search(r"first_state_base_vdp1_greys_address = 0x([0-9A-F]{8});", text).group(1), 16)
	base["greys"] = hex_values(array_body(text, "first_state_base_vdp1_greys"), 4)
	m = re.search(r"\{ 0x([0-9A-F]{8}), (_first_state_base_cram_words), (\d+) \}", array_body(text, "first_state_base_cram"))
	words = hex_values(array_body(text, m.group(2)), 4)
	base["cram"] = (int(m.group(1), 16), b"".join(w.to_bytes(2, "big") for w in words))
	base["vdp1_regs"] = [(vdp1_regs[name], int(value, 16))
		for name, value in re.findall(r"\{ ([A-Z]+), 0x([0-9A-F]{4}) \}", array_body(text, "first_state_base_vdp1_regs"))]
	return base


def expected_state(d, base, cells, vdp2_offsets):
	"""What the disc's description leaves, computed from its sources."""
	regs = list(base["vdp2_regs"])
	for k in (0, 1):
		regs[d[f"FS_REG{k}_OFFSET"] // 2] = d[f"FS_REG{k}_VALUE"]
	tvmd = vdp2_offsets["TVMD"] // 2
	regs[tvmd] = (regs[tvmd] & ~TVMD_FIELDS & 0xFFFF) | (LSMD_CODES[d["FS_LSMD"]] << TVMD_LSMD_SHIFT) | \
		(d["FS_VRESO"] << TVMD_VRESO_SHIFT) | d["FS_HRESO"]

	vram = bytearray(VDP2_VRAM_BYTES)
	for address, data in base["vdp2_vram"] + [(d["FS_CELLS_ADDRESS0"], cells), (d["FS_CELLS_ADDRESS1"], cells)]:
		at = address - VDP2_VRAM_BASE
		vram[at:at + len(data)] = data
	at = d["FS_CALL_ADDRESS"] - VDP2_VRAM_BASE
	vram[at:at + 2] = regs[tvmd].to_bytes(2, "big")

	tables = []
	for t in range(len(base["cmdt"])):
		for w in range(TABLE_WORDS):
			written = w < TABLE_FIELDS and (base["cmdt_masks"][t] >> w) & 1
			tables.append(base["cmdt"][t][w] if written else d["FS_FILL_MARK"] | (t * TABLE_WORDS + w))
	width, height = d["FS_WIDTH"], d["FS_HEIGHT"]
	for t in (SYSTEM_CLIP, USER_CLIP):
		tables[t * TABLE_WORDS + CMD_XC] = width - 1
		tables[t * TABLE_WORDS + CMD_YC] = height - 1
	tables[LOCAL * TABLE_WORDS + CMD_XA] = width // 2
	tables[LOCAL * TABLE_WORDS + CMD_YA] = height // 2

	return {"regs": regs, "vram": bytes(vram), "tables": tables, "greys": (base["greys_address"], base["greys"]),
		"cram": base["cram"], "vdp1_regs": base["vdp1_regs"]}


def words_of(data):
	return [int.from_bytes(data[k:k + 2], "big") for k in range(0, len(data) - 1, 2)]


def first_diffs(got, want, name_of, limit=4):
	diffs = [f"{name_of(k)} {g:04X} where it must be {w:04X}" for k, (g, w) in enumerate(zip(got, want)) if g != w]
	return diffs[:limit] + ([f"{len(diffs) - limit} more"] if len(diffs) > limit else [])


def compare(dump, events, samples, expected, vdp2_names):
	"""(part, ok, detail) for each part."""
	results = []

	regs = words_of((dump / "vdp2-regs.bin").read_bytes())[:VDP2_REG_COUNT]
	skip = {vdp2_names[name] // 2 for name in VDP2_READ_ONLY}
	got = [g for k, g in enumerate(regs) if k not in skip]
	want = [w for k, w in enumerate(expected["regs"]) if k not in skip]
	kept = [k for k in range(VDP2_REG_COUNT) if k not in skip]
	inverted = {v // 2: n for n, v in vdp2_names.items() if v < 2 * VDP2_REG_COUNT}
	diffs = first_diffs(got, want, lambda k: inverted.get(kept[k], f"{2 * kept[k]:03X}H"))
	results.append(("VDP2 registers", not diffs, "; ".join(diffs) or f"{len(kept)} words"))

	vram = (dump / "vdp2-vram.bin").read_bytes()
	bad = [k for k in range(VDP2_VRAM_BYTES) if vram[k] != expected["vram"][k]]
	detail = f"{len(bad)} bytes differ, the first at {VDP2_VRAM_BASE + bad[0]:08X}" if bad else f"{VDP2_VRAM_BYTES} bytes"
	results.append(("VDP2 VRAM", not bad, detail))

	vdp1 = (dump / "vdp1-vram.bin").read_bytes()
	tables = words_of(vdp1[:2 * len(expected["tables"])])
	diffs = first_diffs(tables, expected["tables"], lambda k: f"table {k // TABLE_WORDS} word {k % TABLE_WORDS}")
	results.append(("VDP1 command tables", not diffs, "; ".join(diffs) or f"{len(tables)} words"))

	address, greys = expected["greys"]
	at = address - VDP1_VRAM_BASE
	got = words_of(vdp1[at:at + 2 * len(greys)])
	diffs = first_diffs(got, greys, lambda k: f"grey table {k // 4} word {k % 4}")
	results.append(("VDP1 grey tables", not diffs, "; ".join(diffs) or f"{len(greys)} words"))

	address, data = expected["cram"]
	cram = (dump / "cram.bin").read_bytes()
	at = address - CRAM_BASE
	diffs = first_diffs(words_of(cram[at:at + len(data)]), words_of(data), lambda k: f"word at {address + 2 * k:08X}")
	results.append(("color RAM", not diffs, "; ".join(diffs) or f"{len(data) // 2} words"))

	if events is None:
		results.append(("VDP1 registers", False, "the marks aren't both in --events' window"))
	else:
		ok = events == expected["vdp1_regs"]
		shown = ", ".join(f"{o:02X}H {v:04X}" for o, v in events)
		results.append(("VDP1 registers", ok, f"{len(events)} writes between the marks: {shown}"))

	if samples is None:
		results.append(("the clock", False, "no --audio WAV"))
	else:
		want = (AUDIO_LATE_FRAMES - FRAMES) * FIELD_SAMPLES_352
		ok = abs(samples - want) <= FIELD_TOLERANCE
		results.append(("the clock", ok, f"{samples} samples over {AUDIO_LATE_FRAMES - FRAMES} fields, the 352 "
			f"family on its own clock {want:.1f} (within {FIELD_TOLERANCE:.1f})"))
	return results


def run_disc(run, cue, out):
	"""The two runs: to FRAMES with the dump, the audio and the events (the VDP1 register writes between the marks,
	as (offset, value), None when a mark isn't in the window), and to AUDIO_LATE_FRAMES with the audio. Returns
	(events, samples between the two)."""
	out.mkdir(parents=True, exist_ok=True)
	try:
		start = framecheck.program_start(run, cue, out / "trace.txt")
	except ValueError as e:
		raise RuntimeError(str(e)) from e
	events_from = max(0, start - EVENTS_BEFORE)
	print(f"the program starts in frame {start}")
	dump = out / "dump"
	framecheck.outputs_clear(out / "frame.png", dump)
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--png", str(out / "frame.png"), "--dump", str(dump),
		"--audio", str(out / "early.wav"), f"--events={events_from}-{start + EVENTS_AFTER}"]
	access = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) m=([0-9a-f]+) mc=(\d+)")
	marks, writes = 0, []
	with open(out / "stderr.txt", "w", encoding="utf-8") as err:
		proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=err, text=True, cwd=out)
		for line in proc.stdout:
			if marks >= 2 or not line.startswith("ev "):
				continue
			m = access.match(line)
			if m is None:
				continue
			kind, address, value, pc = m.group(1), int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16)
			if kind == "r" and address == MARK_ADDRESS and PROGRAM_BASE <= (pc & ADDRESS_BITS) < HWRAM_END:
				marks += 1
			elif marks == 1 and kind == "w" and VDP1_REGS_EVENTS <= address < VDP1_REGS_EVENTS + VDP1_REGS_BYTES:
				writes.append((address - VDP1_REGS_EVENTS, value & 0xFFFF))
		code = proc.wait()
	if code != 0 or not framecheck.outputs_written(out / "frame.png", dump):
		raise RuntimeError(f"the emulator exited {code} or wrote no dump: see {out / 'stderr.txt'}")

	late = out / "late.wav"
	late.unlink(missing_ok=True)
	r = subprocess.run([str(run.path), str(cue), str(AUDIO_LATE_FRAMES), run.bios, "--audio", str(late)],
		capture_output=True, text=True, cwd=out)
	if r.returncode != 0:
		raise RuntimeError(f"the emulator exited {r.returncode} on the late run: {r.stderr[-400:]}")
	early, late_n = wav_samples(out / "early.wav"), wav_samples(late)
	samples = None if early is None or late_n is None else late_n - early
	return (writes if marks >= 2 else None), samples


def main_size(nm, elf):
	"""main's size in the ELF, from nm -S, or None."""
	r = subprocess.run([nm, "-S", str(elf)], capture_output=True, text=True)
	for line in r.stdout.splitlines():
		parts = line.split()
		if len(parts) == 4 and parts[3] in ("main", "_main"):
			return int(parts[1], 16)
	return None


def build_discs(reference, base):
	cache = reference / "CMakeCache.txt"
	if not cache.is_file():
		raise RuntimeError(f"not found: {cache}")
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			raise RuntimeError(f"{name} not in CMakeCache.txt")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	configure = [cmake, "-S", str(HERE / "first_state"), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={Path(entries['CMAKE_HOME_DIRECTORY']).as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	for cmd in (configure, [cmake, "--build", str(base / "build")]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			raise RuntimeError(buildlog.command_failure(cmd, r))
	nm = read_cache(base / "build" / "CMakeCache.txt").get("CMAKE_NM")
	if not nm:
		raise RuntimeError("CMAKE_NM not in the discs' CMakeCache.txt")
	return base / "build", nm


def main(argv=None):
	parser = argparse.ArgumentParser(description="Janus's first state (#584).")
	parser.add_argument("reference", help="the SDK's build (build/sdk)")
	parser.add_argument("--keep", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	bad = 0
	for script in GENERATORS:
		r = subprocess.run([sys.executable, str(FIRST_STATE / script), "--check"], capture_output=True, text=True)
		print(("ok   " if r.returncode == 0 else "FAIL ") + f"{script} --check" +
			("" if r.returncode == 0 else ": " + (r.stdout + r.stderr).strip()[-400:]))
		bad += r.returncode != 0
	if bad:
		return 1

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"first_state.py: {e}")
		return 2
	if run.kind != "native":
		print("first_state.py: --dump and --events are the native emulator's (chevoz_headless)", file=sys.stderr)
		return 2
	print(f"emulator: {run}")

	d = parse_test_h(TEST_H)
	vdp1_names = register_offsets(VDP1_MAP_H)
	vdp2_names = register_offsets(VDP2_MAP_H)
	expected = expected_state(d, base_state(BASE_INC.read_text(encoding="utf-8"), vdp1_names), CELLS_BIN.read_bytes(),
		vdp2_names)

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-first_state-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		try:
			built, nm = build_discs(Path(args.reference).resolve(), base)
		except RuntimeError as e:
			print(f"FAIL: {e}")
			return 1

		sizes = [main_size(nm, next(built.rglob(f"{disc}.elf"), Path(disc))) for disc in DISCS]
		changed = None not in sizes and sizes[0] != sizes[1]
		print(("ok   " if changed else "FAIL ") + f"the control changes the binary: main {sizes[0]} and {sizes[1]} bytes")
		if not changed:
			return 1

		for disc in DISCS:
			control = disc.endswith("_control")
			try:
				events, samples = run_disc(run, built / f"{disc}.cue", base / disc)
			except RuntimeError as e:
				print(f"FAIL {disc}: {e}")
				return 1
			print(f"== {disc}" + (" (every part must fail)" if control else ""))
			for part, ok, detail in compare(base / disc / "dump", events, samples, expected, vdp2_names):
				right = ok != control
				print(("ok   " if right else "FAIL ") + f"{part}: " + ("" if ok else "DIFF ") + detail)
				bad += not right
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)

	print("PASS" if bad == 0 else f"FAIL: {bad} parts")
	return 0 if bad == 0 else 1


if __name__ == "__main__":
	sys.exit(main())
