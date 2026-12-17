#!/usr/bin/env python3
"""
Name:         split.py
Description:  Runs libmic3d's test discs that have a MIC3D_SPLIT twin, and their twins, on the native and
              checks the twins' dumps against the masters': vdp1-vram.bin, cram.bin, vdp2-regs.bin and the frame png byte for
              byte, vdp2-vram.bin but for the frame-time record (frame_time.h's FRAME_TIME_RECORD_OFFSET,
              FRAME_TIME_WORDS longwords). A twin draws the same frame with each mesh's points split between
              the master and the slave; it must leave what its master-only disc leaves.
Version:      0.2.1
Created:      27-11-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: each pair a piece, in threads, --jobs, #612)
Author:       Sebastian Toyos

Why it is built this way: CMakeLists.txt builds, for each disc of main.c, each subdivision disc and
mic3d_insert (#375), a twin <disc>_split with MIC3D_SPLIT. The check runs each pair into its own dump folder and compares the dumps. The frame-time record
is excluded from the vdp2-vram.bin comparison because it holds each disc's own times (the master's and the
slave's ticks for the last frame). The sound RAM is not compared: mic3d_pool0 stops on libmic3d's assert, and
the 68000's driver state in sound RAM depends on when the master gets there. The times are read from the two
records and printed as info. A disc that stops on an assert shows its registers and its calls' addresses under it
(#25), which are each program's own, so a crash's screen is compared up to them: what failed and on which SH-2. After
them the master's own crash may say that the slave failed too, with the slave's failure and its title, and then the
slave's calls: the line and the title are compared as well (#407), the calls aren't. The script's own controls,
built from the first crash screen of the run, are three pairs that must differ: another first failure, the second
failure in one twin only, and another title for it. Each pair is a piece run in a thread, in its own two folders, and
the pairs print in their order (#612).

    py sdk/tests/mic3d/split.py <the SDK's build folder> [--out FOLDER] [emulator options]
"""

import argparse
import re
import shutil
import struct
import sys
import tempfile
from pathlib import Path

# framecheck is in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck
import pieces

# The twins are the build's own: every <disc>_split.cue beside its <disc>.cue (CMakeLists.txt's foreach makes them),
# so a disc added to the foreach is checked with no list kept here.
SPLIT_SUFFIX = "_split"

# As mic3d.py, its FRAMES.
FRAMES = 1080

# The files to compare, and the offsets to skip in vdp2-vram.bin (the frame-time record).
COMPARE_FILES = ["vdp1-vram.bin", "cram.bin", "vdp2-regs.bin", "frame.png", "vdp2-vram.bin"]


def read_frame_time_header(header):
	"""FRAME_TIME_RECORD_OFFSET and FRAME_TIME_WORDS from frame_time.h."""
	text = header.read_text(encoding="utf-8", errors="replace")
	offset = None
	words = None
	for line in text.splitlines():
		line = line.strip()
		if line.startswith("//") or line.startswith("/*"):
			continue
		if line.startswith("#define FRAME_TIME_RECORD_OFFSET"):
			val = line.split("#define FRAME_TIME_RECORD_OFFSET")[1].strip()
			if val.startswith("0x") or val.startswith("0X"):
				offset = int(val, 16)
			else:
				offset = int(val)
		elif line.startswith("#define FRAME_TIME_WORDS"):
			val = line.split("#define FRAME_TIME_WORDS")[1].strip()
			words = int(val)
	if offset is None or words is None:
		raise ValueError("FRAME_TIME_RECORD_OFFSET or FRAME_TIME_WORDS not in frame_time.h")
	return offset, words


# Where a crash's screen says the CPU (kernel/crash/crash.c): the lines after it are its registers and its calls.
CRASH_CPU = ("On the master SH-2:", "On the slave SH-2:")
# The master's own crash, when the slave had failed too (crash.c's _text_put): the slave's title follows, and then its
# calls.
CRASH_SECOND = "The slave SH-2 failed too:"
# A call's line starts with its address, after "near " or "pr? " (crash.c's _frames_put); "..." ends a list cut short.
CRASH_FRAME_RE = re.compile(r"^(?:near |pr\? )?[0-9A-F]{8}(?: |$)")
CRASH_MORE = "..."
# The controls' first failures and the slave's title: two of crash.c's, one of them not the screen's.
CONTROL_TITLES = ("Exception occurred: Illegal instruction", "Exception occurred: CPU address error")


def crash_lines(folder):
	"""A dump's crash screen, its lines, or None when the disc goes on."""
	vram = folder / "vdp2-vram.bin"
	lines = chipcheck.dbgio_text(vram.read_bytes()) if vram.is_file() else []
	return lines if any(line in CRASH_CPU for line in lines) else None


def crash_compared(lines):
	"""What of a crash's screen the twins must share: up to the CPU, and the second CPU's failure with its title. The
	registers and the calls are each program's own. None when there is no crash."""
	if lines is None:
		return None
	cpu = next(i for (i, line) in enumerate(lines) if line in CRASH_CPU)
	compared = lines[:cpu + 1]
	if CRASH_SECOND in lines[cpu + 1:]:
		at = lines.index(CRASH_SECOND, cpu + 1)
		compared.append(CRASH_SECOND)
		for line in lines[at + 1:]:
			if not line or line == CRASH_MORE or CRASH_FRAME_RE.match(line):
				break
			compared.append(line)
	return compared


def check_controls(lines):
	"""The comparison's controls, on a crash screen of the run: three pairs that crash_compared must tell apart, and
	the screen against itself, which it must not. The number of them that failed."""
	cpu = next(i for (i, line) in enumerate(lines) if line in CRASH_CPU)
	other = next(t for t in CONTROL_TITLES if t != lines[0])
	second = [CRASH_SECOND, CONTROL_TITLES[1], "06004000 ?"]
	second_other = [CRASH_SECOND, CONTROL_TITLES[0], "06004000 ?"]
	plain = lines[:lines.index(CRASH_SECOND, cpu + 1)] if CRASH_SECOND in lines[cpu + 1:] else list(lines)
	while plain and not plain[-1]:
		plain.pop()
	pairs = [
		("another first failure", plain, [other] + plain[1:], True),
		("the slave's failure in one twin only", plain, plain + second, True),
		("another title for the slave's failure", plain + second, plain + second_other, True),
		("the same screen", plain + second, plain + second, False),
	]
	bad = 0
	for (what, a, b, differ) in pairs:
		told = crash_compared(a) != crash_compared(b)
		if told == differ:
			print(f"ok   control: {what}: {'told apart' if differ else 'the same'}, as it must")
		else:
			print(f"FAIL control: {what}: {'the same' if differ else 'told apart'}")
			bad += 1
	return bad


def without_page(vram):
	"""The VRAM with the crash's page (chipcheck's DBGIO_PAGE) out."""
	end = chipcheck.DBGIO_PAGE + chipcheck.DBGIO_PAGE_SIZE
	return vram[:chipcheck.DBGIO_PAGE] + bytes(chipcheck.DBGIO_PAGE_SIZE) + vram[end:]


def compare_dumps(dir_a, dir_b, vram2_skip):
	"""Compare the two dump folders. Returns (ok, diff_msg, times_a, times_b). times are (master_us, slave_us)
	from each folder's vdp2-vram.bin frame-time record."""
	vram2_offset, vram2_words = vram2_skip
	crash_a, crash_b = crash_compared(crash_lines(dir_a)), crash_compared(crash_lines(dir_b))
	if crash_a != crash_b:
		return False, f"the crash's screen differs: {crash_a} and {crash_b}", None, None
	for fname in COMPARE_FILES:
		if crash_a is not None and fname == "frame.png":
			continue
		pa = dir_a / fname
		pb = dir_b / fname
		if not pa.is_file():
			return False, f"{fname} missing in master dump", None, None
		if not pb.is_file():
			return False, f"{fname} missing in split dump", None, None
		da = pa.read_bytes()
		db = pb.read_bytes()
		if fname == "vdp2-vram.bin":
			# Skip the frame-time record.
			if len(da) != len(db):
				return False, f"{fname} differs in size ({len(da)} vs {len(db)})", None, None
			# Mask out the record region.
			sa = bytearray(da)
			sb = bytearray(db)
			for i in range(vram2_words * 4):
				sa[vram2_offset + i] = 0
				sb[vram2_offset + i] = 0
			da = bytes(sa)
			db = bytes(sb)
			if crash_a is not None:
				da, db = without_page(da), without_page(db)
		if da != db:
			# Find the first differing byte.
			first = 0
			for i in range(min(len(da), len(db))):
				if da[i] != db[i]:
					first = i
					break
			else:
				first = min(len(da), len(db))
			return False, f"{fname} differs at 0x{first:05X}", None, None

	# Read the times from the two records.
	times_a = None
	times_b = None
	try:
		va = (dir_a / "vdp2-vram.bin").read_bytes()
		ra = struct.unpack(f">{vram2_words}I", va[vram2_offset:vram2_offset + vram2_words * 4])
		times_a = (ra[1], ra[3])  # FRAME_TIME_W_MASTER_US, FRAME_TIME_W_SLAVE_US
	except Exception:
		pass
	try:
		vb = (dir_b / "vdp2-vram.bin").read_bytes()
		rb = struct.unpack(f">{vram2_words}I", vb[vram2_offset:vram2_offset + vram2_words * 4])
		times_b = (rb[1], rb[3])
	except Exception:
		pass
	return True, None, times_a, times_b


def main():
	parser = argparse.ArgumentParser(description="libmic3d's split twins: the dumps against the masters' dumps.")
	parser.add_argument("build", help="the SDK's build folder")
	parser.add_argument("--out", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"split: {e}")
		return 2
	print(f"emulator: {run}")

	build = Path(args.build).resolve()
	if not build.is_dir():
		print(f"not found: {build}")
		return 2

	# The cues are in the build's tests/mic3d (the CMake build dir for the sdk2 target).
	mic3d_dir = build / "tests" / "mic3d"
	if not mic3d_dir.is_dir():
		print(f"not found: {mic3d_dir}")
		return 2

	script_dir = Path(__file__).resolve().parent
	header = script_dir / "frame_time.h"
	if not header.is_file():
		print(f"not found: {header}")
		return 1
	try:
		vram2_skip = read_frame_time_header(header)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	base = Path(args.out).resolve() if args.out else Path(tempfile.mkdtemp(prefix="janus-split-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		discs = sorted(c.stem[:-len(SPLIT_SUFFIX)] for c in mic3d_dir.glob("*" + SPLIT_SUFFIX + ".cue"))
		if not discs:
			print(f"split: no twin (*{SPLIT_SUFFIX}.cue) in {mic3d_dir}")
			return 2

		# A pair is a piece (#612): its two runs in its own two folders. A return out of the loop is a pieces.Stop.
		def one(disc):
			cue_a = mic3d_dir / f"{disc}.cue"
			cue_b = mic3d_dir / f"{disc}{SPLIT_SUFFIX}.cue"
			if not cue_a.is_file():
				print(f"split: not found: {cue_a}")
				raise pieces.Stop(2)
			if not cue_b.is_file():
				print(f"split: not found: {cue_b}")
				raise pieces.Stop(2)

			dir_a = base / f"{disc}_master"
			dir_b = base / f"{disc}_split"
			dir_a.mkdir(parents=True, exist_ok=True)
			dir_b.mkdir(parents=True, exist_ok=True)

			png_a = dir_a / "frame.png"
			png_b = dir_b / "frame.png"

			code_a, lines_a, stderr_a = framecheck.run_emulator(run, cue_a, FRAMES, png_a, None, dir_a, extra_args=[])
			if code_a not in (0, 1):
				print(f"FAIL: {disc} master: {run.kind} on {cue_a.name}, {FRAMES} frames (exit {code_a})")
				raise pieces.Stop(1)

			code_b, lines_b, stderr_b = framecheck.run_emulator(run, cue_b, FRAMES, png_b, None, dir_b, extra_args=[])
			if code_b not in (0, 1):
				print(f"FAIL: {disc} split: {run.kind} on {cue_b.name}, {FRAMES} frames (exit {code_b})")
				raise pieces.Stop(1)

			ok, diff_msg, times_a, times_b = compare_dumps(dir_a, dir_b, vram2_skip)
			if ok:
				ta = f"alone {times_a[0]} us" if times_a else "alone ?"
				tb = f"split {times_b[0]} us, slave {times_b[1]} us" if times_b else "split ?, slave ?"
				print(f"ok   {disc}: the same as {disc}_split ({ta} | {tb})")
			else:
				print(f"FAIL {disc}: {diff_msg}")
			return (not ok), crash_lines(dir_a)

		try:
			results = pieces.run("split pairs", discs, one, args.jobs)
		except pieces.Stop as stop:
			return stop.code
		bad = sum(failed for failed, _ in results)
		# The first crash screen in the discs' order, as the loop kept it.
		screen = next((lines for _, lines in results if lines), None)
		if screen is None:
			print("FAIL control: no disc stopped on a crash, and the controls are built from one's screen")
			bad += 1
		else:
			bad += check_controls(screen)
		if bad:
			print(f"split: {bad} of {len(discs)} discs and the controls failed")
			return 1
		print("split: passed")
		return 0
	finally:
		if not args.out:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
