#!/usr/bin/env python3
"""
Name:         fs_load.py
Description:  The fs_load test (#34) on the native emulator: writes the corpus (satasset's outputs of the
              samples' CC0 assets and hello's A.BIN) and the controls, builds the disc, runs it and checks
              every file's status, size, CRC and the controls' expected failures, and prints the results.
              --build-only leaves the disc for a console.
Version:      0.2.0
Created:      29-11-2026
Modified:     21-12-2026 (0.2.0: the disc's headers say LZ4, and a file packed as LZSA2 is refused, #34),
              16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.2: hello's build in the reference tree under its lock, buildtree.py, #612; the project links the
              tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #34): the reference is the file itself; the controls prove fs_load() fails
where it must (fs_load.h's enum); the record's bits say which check failed, so a single byte flip is visible
as one bit.
The first draft of this script was the local worker's, reviewed.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache
from compress import CORPUS, corpus_raw, crc8, read_header


# The frames the emulator runs: the SDK's discs leave the BIOS near frame 855; the rest is the loads.
FRAMES = 3180

# The frames to run when the disc did not finish at FRAMES: twice, up to this, then fail.
FRAMES_MAX = 24180

# The pack header's size (fs_pack.h's FS_PACK_HEADER_SIZE).
HEADER_SIZE = 16

# The offset of the unpacked size in the pack header (fs_pack.h's FS_PACK_OFFSET_SIZE), a big-endian 32-bit
# word.
SIZE_OFFSET = 8

# The offsets of the format and of the stream's CRC-8 in it (FS_PACK_OFFSET_FORMAT, FS_PACK_OFFSET_CRC), and the
# formats' numbers (FS_PACK_FORMAT_LZSA2, FS_PACK_FORMAT_LZ4): every packed file must say EXPECTED_FORMAT, named here
# apart from fs_pack.h's line, so a build that packs in another fails.
FORMAT_OFFSET = 4
CRC_OFFSET = 5
FORMAT_LZSA2 = 1
FORMAT_LZ4 = 2
EXPECTED_FORMAT = FORMAT_LZ4

# The start of a packed file (fs_pack.h's FS_PACK_MAGIC_ and FS_PACK_VERSION), and the disc's sector: every file
# starts one.
PACK_START = b"SPK\x01"
SECTOR_SIZE = 2048

# The controls that are packed files in the format in use (SIZE, LONG and FLIP); OTHER is the one in the other.
PACKED_CONTROLS = 3

# The status names, in fs_load.h's enum order.
STATUS_NAMES = [
	"FS_LOAD_OK",
	"FS_LOAD_NOT_FOUND",
	"FS_LOAD_READ_FAILED",
	"FS_LOAD_NO_MEMORY",
	"FS_LOAD_NOT_PACKED",
	"FS_LOAD_OTHER_FORMAT",
	"FS_LOAD_SIZE_MISMATCH",
	"FS_LOAD_BROKEN",
	"FS_LOAD_DESTINATION_TOO_SMALL",
]

# The controls, in fs_load_test.h's FSLOAD_CTL_ order: the file name and the expected status.
CONTROLS = [
	("SIZE", "FS_LOAD_SIZE_MISMATCH"),
	("LONG", "FS_LOAD_SIZE_MISMATCH"),
	("FLIP", "FS_LOAD_BROKEN"),
	("SMALL", "FS_LOAD_DESTINATION_TOO_SMALL"),
	("PLAIN", "FS_LOAD_NOT_PACKED"),
	("MISSING", "FS_LOAD_NOT_FOUND"),
	("OTHER", "FS_LOAD_OTHER_FORMAT"),
]

# The failed checks' bits, in fs_load_test.h's FSLOAD_B_ order (0x01..0x40).
BIT_NAMES = [
	"STATUS",
	"SIZE",
	"SIZE_CALL",
	"CRC",
	"BYTES",
	"GUARD",
	"PLAIN",
]


def corpus_folder_write(base, satasset, satpack, abin, repo, flip_xor):
	"""Writes the corpus files and the controls into base, and base/"corpus.h"; returns a list of dicts
	{"name", "size", "crc"} in CORPUS order."""
	raw_dir = base / "RAW"
	plain_dir = base / "PLAIN"
	ctl_dir = base / "CTL"
	raw_dir.mkdir(parents=True, exist_ok=True)
	plain_dir.mkdir(parents=True, exist_ok=True)
	ctl_dir.mkdir(parents=True, exist_ok=True)

	files = corpus_raw(base, satasset, abin, repo)
	results = []
	for entry, raw_bytes in files:
		name = entry["name"]
		raw_path = raw_dir / f"{name}.BIN"
		raw_path.write_bytes(raw_bytes)
		plain_path = plain_dir / f"{name}.BIN"
		plain_path.write_bytes(raw_bytes)
		results.append({"name": name, "size": len(raw_bytes), "crc": crc8(raw_bytes)})

	# The controls, from the first file's packed bytes.
	first_name = results[0]["name"]
	first_raw = raw_dir / f"{first_name}.BIN"
	packed_path = base / "packed0.bin"
	cmd = [str(satpack), "file", str(first_raw), str(packed_path)]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		raise RuntimeError(f"satpack file {first_raw}: {r.stderr}")
	p = packed_path.read_bytes()

	# SIZE: the header's unpacked size one byte more.
	size_bytes = p[:HEADER_SIZE]
	size_val = int.from_bytes(size_bytes[SIZE_OFFSET:SIZE_OFFSET + 4], "big")
	size_val += 1
	size_bytes = size_bytes[:SIZE_OFFSET] + size_val.to_bytes(4, "big") + size_bytes[SIZE_OFFSET + 4:]
	(ctl_dir / "SIZE.BIN").write_bytes(size_bytes + p[HEADER_SIZE:])

	# LONG: the file one byte longer than its header says.
	(ctl_dir / "LONG.BIN").write_bytes(p + b"\x00")

	# FLIP: the stream's middle byte inverted.
	flip_idx = HEADER_SIZE + (len(p) - HEADER_SIZE) // 2
	flipped = bytearray(p)
	flipped[flip_idx] ^= flip_xor
	(ctl_dir / "FLIP.BIN").write_bytes(bytes(flipped))

	# OTHER: the same file as an SDK that packed in LZSA2 wrote it (before 21-12-2026), whole and right.
	stream_path = base / "stream0.lzs"
	r = subprocess.run([str(satpack), "lzsa2", str(first_raw), str(stream_path)], capture_output=True, text=True)
	if r.returncode != 0:
		raise RuntimeError(f"satpack lzsa2 {first_raw}: {r.stderr}")
	stream = stream_path.read_bytes()
	other = bytearray(p[:HEADER_SIZE])
	other[FORMAT_OFFSET] = FORMAT_LZSA2
	other[CRC_OFFSET] = crc8(stream)
	other[SIZE_OFFSET + 4:SIZE_OFFSET + 8] = len(stream).to_bytes(4, "big")
	(ctl_dir / "OTHER.BIN").write_bytes(bytes(other) + stream)

	# corpus.h
	lines = []
	lines.append("/* Generated by fs_load.py */")
	lines.append("#ifndef CORPUS_H")
	lines.append("#define CORPUS_H")
	lines.append("#include <stdint.h>")
	lines.append(f"#define CORPUS_FILES {len(results)}")
	lines.append("typedef struct { const char *name; uint32_t size; uint8_t crc; } corpus_file_t;")
	lines.append("static const corpus_file_t corpus[CORPUS_FILES] = {")
	for r in results:
		lines.append(f'\t{{ "{r["name"]}", {r["size"]}, 0x{r["crc"]:02x} }},')
	lines.append("};")
	lines.append("#endif /* CORPUS_H */")
	(base / "corpus.h").write_text("\n".join(lines) + "\n", newline="\n")

	return results


def parse_record(dump, h, n):
	"""The record main.c writes (fs_load_test.h's layout) from a VDP2 VRAM dump."""
	offset = h["FSLOAD_RECORD_OFFSET"]
	words_count = h["FSLOAD_RECORD_WORDS"]
	if len(dump) < offset + words_count * 4:
		raise ValueError("dump too short")
	words = []
	for i in range(words_count):
		words.append(int.from_bytes(dump[offset + i * 4: offset + (i + 1) * 4], "big"))

	if words[h["FSLOAD_W_MAGIC"]] != h["FSLOAD_MAGIC"]:
		raise ValueError("bad magic")
	if words[h["FSLOAD_W_DONE"]] != h["FSLOAD_DONE"]:
		raise ValueError("did not finish")

	files = words[h["FSLOAD_W_FILES"]]
	failures = words[h["FSLOAD_W_FAILURES"]]
	ctl = [words[h["FSLOAD_W_CTL"] + c] for c in range(h["FSLOAD_CTLS"])]
	file_list = []
	for f in range(n):
		f_base = h["FSLOAD_W_FILE0"] + f * h["FSLOAD_FILE_WORDS"]
		file_list.append({
			"status": words[f_base + h["FSLOAD_F_STATUS"]],
			"size": words[f_base + h["FSLOAD_F_SIZE"]],
			"size_status": words[f_base + h["FSLOAD_F_SIZE_STATUS"]],
			"size_size": words[f_base + h["FSLOAD_F_SIZE_SIZE"]],
			"crc": words[f_base + h["FSLOAD_F_CRC"]],
			"bits": words[f_base + h["FSLOAD_F_BITS"]],
		})

	return {"files": files, "failures": failures, "ctl": ctl, "file": file_list}


def status_name(v):
	"""The name of a fs_load_status_t value, or "? <v>" if out of range."""
	if 0 <= v < len(STATUS_NAMES):
		return STATUS_NAMES[v]
	return f"? {v}"


def main():
	parser = argparse.ArgumentParser(description="The fs_load test (#34) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fs-load-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		# a. Read the reference's CMakeCache.txt
		cache = Path(args.reference).resolve() / "CMakeCache.txt"
		if not cache.is_file():
			print(f"FAIL: {cache} not found")
			return 1
		entries = read_cache(cache)
		for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_HOST_TOOLS"):
			if not entries.get(name):
				print(f"FAIL: {name} not in CMakeCache.txt")
				return 1
		sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
		repo = sdk.parent
		tools = Path(entries["SATURN_HOST_TOOLS"])
		suffix = ".exe" if os.name == "nt" else ""
		satasset = tools / f"satasset{suffix}"
		satpack = tools / f"satpack{suffix}"

		# b. Build the reference's hello sample disc
		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		ref_build = Path(args.reference).resolve()
		cmd = [cmake, "--build", str(ref_build), "--target", "hello_disc"]
		# One build at a time in the reference tree, held until hello's A.BIN is copied out of it (#612).
		with buildtree.lock(ref_build):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {buildlog.command_failure(cmd, r)}")
				return 1
			abin = ref_build / "samples" / "hello" / "hello.cd" / "A.BIN"
			if not abin.is_file():
				print(f"FAIL: {abin} not found")
				return 1
			abin = Path(shutil.copy2(abin, base / "hello-A.BIN"))

		# c. Write the corpus and the controls
		h = read_header(sdk / "tests" / "fs_load" / "fs_load_test.h", "FSLOAD")
		corpus = corpus_folder_write(base / "corpus", satasset, satpack, abin, repo, h["FSLOAD_FLIP_XOR"])
		for c in corpus:
			print(f"corpus: {c['name']} {c['size']} bytes")

		# d. Configure and build the project
		project = Path(__file__).resolve().parent / "fs_load"
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
			f"-DFSLOAD_CORPUS={(base / 'corpus').as_posix()}"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

		for cmd in (configure, [cmake, "--build", str(base / "build"), "--target", "fs_load_disc"]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {buildlog.command_failure(cmd, r)}")
				return 1

		cue = base / "build" / "fs_load.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		# The disc itself: every file the build packed says EXPECTED_FORMAT in its header, and OTHER alone LZSA2.
		iso = cue.with_suffix(".iso").read_bytes()
		formats = [iso[at + FORMAT_OFFSET] for at in range(0, len(iso), SECTOR_SIZE) if iso[at:at + 4] == PACK_START]
		wanted = [EXPECTED_FORMAT] * (len(corpus) + PACKED_CONTROLS) + [FORMAT_LZSA2]
		if sorted(formats) != sorted(wanted):
			print(f"FAIL: the disc's packed files say formats {sorted(formats)}, not {sorted(wanted)}")
			return 1
		print(f"ok: the disc's {len(formats)} packed files: {formats.count(FORMAT_LZ4)} LZ4, "
			f"{formats.count(FORMAT_LZSA2)} LZSA2 (OTHER)")

		if args.build_only:
			print(f"disc: {cue}")
			return 0

		# e. Run the emulator: the native, whose --dump writes VDP2 VRAM
		try:
			run = framecheck.resolve_run(args)
		except ValueError as e:
			print(f"fs_load.py: {e}")
			return 2
		if run.kind != "native":
			print("fs_load.py: the record is read from the native emulator's dump; htmlsaturn stays as it is", file=sys.stderr)
			return 2
		print(f"emulator: {run}")

		frames = FRAMES
		run_dir = base / "run"
		run_dir.mkdir(parents=True, exist_ok=True)
		dump_dir = run_dir / "dump"
		dump_dir.mkdir(parents=True, exist_ok=True)
		dump_path = dump_dir / "vdp2-vram.bin"

		while True:
			code, lines, stderr = framecheck.run_emulator(run, cue, frames, run_dir / "frame.png", None, dump_dir)
			if code != 0:
				print(f"FAIL: emulator exit {code}\n{stderr[-4096:]}")
				return 1
			if not dump_path.is_file():
				print(f"FAIL: {dump_path} not found")
				return 1
			try:
				rec = parse_record(dump_path.read_bytes(), h, len(corpus))
				break
			except ValueError as e:
				if "did not finish" in str(e) and frames * 2 <= FRAMES_MAX:
					frames *= 2
					continue
				print(f"FAIL: {e}")
				return 1

		# f. Checks
		failed = False

		if rec["files"] != len(corpus):
			print(f"FAIL: files {rec['files']} != {len(corpus)}")
			failed = True
		else:
			print("ok: file count")

		bits_ok = True
		for f_idx, f_entry in enumerate(rec["file"]):
			if f_entry["bits"] != 0:
				bits = [BIT_NAMES[i] for i in range(len(BIT_NAMES)) if f_entry["bits"] & (1 << i)]
				print(f"FAIL: {corpus[f_idx]['name']} status {status_name(f_entry['status'])} bits {', '.join(bits)}")
				bits_ok = False
		if bits_ok:
			print("ok: all bits zero")
		else:
			failed = True

		size_crc_ok = True
		for f_idx, f_entry in enumerate(rec["file"]):
			c = corpus[f_idx]
			if f_entry["size"] != c["size"] or f_entry["crc"] != c["crc"]:
				print(f"FAIL: {c['name']} size {f_entry['size']} != {c['size']}, crc {f_entry['crc']} != {c['crc']}")
				size_crc_ok = False
		if size_crc_ok:
			print("ok: sizes and CRCs")
		else:
			failed = True

		ctl_ok = True
		for c_idx, (ctl_name, expected) in enumerate(CONTROLS):
			got = status_name(rec["ctl"][c_idx])
			if got == expected:
				print(f"ok: control {ctl_name} {got}")
			else:
				print(f"FAIL: control {ctl_name} gave {got}, expected {expected}")
				ctl_ok = False
		if ctl_ok:
			print("ok: all controls")
		else:
			failed = True

		if rec["failures"] != 0:
			print(f"FAIL: failures {rec['failures']}")
			failed = True
		else:
			print("ok: no failures")

		# g. Result
		if failed:
			return 1
		print("fs_load: every file loads as it is, the controls fail where they must")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
