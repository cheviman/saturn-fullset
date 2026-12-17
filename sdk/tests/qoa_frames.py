#!/usr/bin/env python3
"""
Name:         qoa_frames.py
Description:  libcodec's QOA decoder on files whose frames say a size it can't follow (issue #369): walks good files
              and malformed ones on the SH-2 (sdk/tests/qoa_frames, on the native emulator) and on this machine, and
              checks each against the specification's decoder and against the other.
Version:      0.1.2
Created:      30-11-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #369): a frame says where the next one is, so a size that isn't a multiple of 4 sent
the decoder to read a longword at an address the SH-2 can't (an address error: SH7604 hardware manual, table 4.6, p.
71). The malformed files are satasset's own with N bytes put after their first frame and added to its size. The bytes
are zeros: the reference (qoa_ref.py, written from the specification) says what each good file decodes to, and what a
frame 4 or 8 bytes longer does, which is the same samples. The disc catches the address error and says in which case
it was, so a failure is never a disc that just stopped.

The control builds the disc and the host's program with a copy of libcodec without the check, as it was before #369
(the copy is made here by taking the check out of the repository's qoa.c, and the test stops if it isn't there to
take out). On the SH-2 the first malformed file must then end in an address error; on the host, where the bytes are
read one at a time, every malformed file must be walked as if it were good. The control passes when both happen.

    py sdk/tests/qoa_frames.py <repository's build of the sdk> [--control unchecked] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, so the project is built as
the reference was. CMAKE in the environment overrides its CMAKE_COMMAND.
"""

import argparse
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from frt_perf import read_cache

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "tests"))
import qoa_ref  # noqa: E402

# A disc reaches main() near frame 855 with the US BIOS, and the cases take some tens of frames more.
FRAMES = 1380
VDP2_VRAM_SIZE = 0x80000

# The check the control takes out of qoa.c: these lines, as they are there.
CHECK = "\tif (frame_size % CODEC_QOA_ALIGN != 0) {\n\t\treturn CODEC_QOA_ERROR;\n\t}\n"

RATE = 22050
# Two whole frames and a third with a last slice that isn't whole.
SAMPLES = 2 * qoa_ref.FRAME_SAMPLES + 1234
# The frame header's last 16 bits are the frame's size (qoa_ref.py's description of the format).
SIZE_AT = qoa_ref.FILE_HEADER + 6

FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193


def wav_write(path, channels):
	"""A sound with something in every slice: two tones a channel, the second growing, at RATE."""
	data = bytearray()
	for n in range(SAMPLES):
		for c in range(channels):
			v = 9000 * math.sin(2 * math.pi * (440 + 110 * c) * n / RATE)
			v += 12000 * n / SAMPLES * math.sin(2 * math.pi * (1970 + 530 * c) * n / RATE)
			data += struct.pack("<h", int(v))
	fmt = struct.pack("<HHIIHH", 1, channels, RATE, RATE * channels * 2, channels * 2, 16)
	path.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<I", 16) + fmt
		+ b"data" + struct.pack("<I", len(data)) + bytes(data))


def longer(data, extra):
	"""The file with extra zero bytes after its first frame, which the frame's size counts."""
	size = struct.unpack(">H", data[SIZE_AT:SIZE_AT + 2])[0]
	end = qoa_ref.FILE_HEADER + size
	return data[:SIZE_AT] + struct.pack(">H", size + extra) + data[SIZE_AT + 2:end] + bytes(extra) + data[end:]


def longer_last(data, channels, extra):
	"""The file with extra zero bytes after its last frame, counted in that frame's size: no frame comes after."""
	last = qoa_ref.FILE_HEADER + 2 * qoa_ref.frame_size(channels, qoa_ref.FRAME_SAMPLES)
	size = struct.unpack(">H", data[last + 6:last + 8])[0]
	return data[:last + 6] + struct.pack(">H", size + extra) + data[last + 8:] + bytes(extra)


def fnv(samples):
	h = FNV_OFFSET
	for s in samples:
		v = s & 0xFFFF
		h = ((h ^ (v >> 8)) * FNV_PRIME) & 0xFFFFFFFF
		h = ((h ^ (v & 0xFF)) * FNV_PRIME) & 0xFFFFFFFF
	return h


def cases_make(satasset, folder):
	"""The cases: (name, file, what the walk must give: frames, samples, hash, error; whether it is malformed)."""
	cases = []
	for channels, name in ((1, "mono"), (2, "stereo")):
		wav = folder / f"{name}.wav"
		qoa = folder / f"{name}.qoa"
		wav_write(wav, channels)
		r = subprocess.run([str(satasset), "qoa", str(wav), str(qoa), str(folder / f"{name}.h"), "sound"],
			capture_output=True, text=True)
		if r.returncode:
			raise RuntimeError(f"satasset qoa {wav.name}: {r.stderr.strip()}")
		data = qoa.read_bytes()
		rate, got_channels, samples = qoa_ref.decode(data)
		if (rate, got_channels, len(samples)) != (RATE, channels, SAMPLES * channels):
			raise RuntimeError(f"{qoa.name}: {rate} Hz, {got_channels} channels, {len(samples)} samples")
		whole = (3, SAMPLES, fnv(samples), 0)
		nothing = (0, 0, FNV_OFFSET, 1)
		two = (2, 2 * qoa_ref.FRAME_SAMPLES, fnv(samples[:2 * qoa_ref.FRAME_SAMPLES * channels]), 1)
		cases.append((f"{name}, as satasset wrote it", data, whole, False))
		for extra in (4, 8):
			cases.append((f"{name}, its first frame {extra} bytes longer", longer(data, extra), whole, False))
		for extra in (1, 2, 3):
			cases.append((f"{name}, its first frame {extra} bytes longer", longer(data, extra), nothing, True))
		cases.append((f"{name}, its last frame 2 bytes longer", longer_last(data, channels, 2), two, True))
	return cases


def cases_write(folder, cases):
	"""cases.c and cases.h: the files as longwords, so each is 4-byte aligned whatever the compiler does."""
	source = ["/* Generated by qoa_frames.py */", '#include "cases.h"', ""]
	for n, (name, data, _, _) in enumerate(cases):
		padded = data + bytes(-len(data) % 4)
		words = struct.unpack(f">{len(padded) // 4}I", padded)
		source.append(f"/* {name} */")
		source.append(f"static const uint32_t _file{n}[{len(words)}] = {{")
		source += ["\t" + " ".join(f"0x{w:08X}," for w in words[i:i + 8]) for i in range(0, len(words), 8)]
		source.append("};")
	source.append("const case_t cases[CASES] = {")
	source += [f"\t{{ (const uint8_t *)_file{n}, {len(data)} }}," for n, (_, data, _, _) in enumerate(cases)]
	source.append("};")
	folder.mkdir(parents=True, exist_ok=True)
	(folder / "cases.c").write_text("\n".join(source) + "\n", newline="\n")
	(folder / "cases.h").write_text("/* Generated by qoa_frames.py */\n#ifndef CASES_H\n#define CASES_H\n\n"
		"#include <stdint.h>\n\ntypedef struct {\n\tconst uint8_t *file;\n\tuint32_t size;\n} case_t;\n\n"
		f"#define CASES {len(cases)}\nextern const case_t cases[CASES];\n\n#endif\n", newline="\n")


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))
	return r.stdout


def main():
	parser = argparse.ArgumentParser(description="libcodec's QOA decoder on malformed frame sizes (#369).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", choices=("unchecked",), help="a libcodec without the check, which must fail")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"qoa_frames: {e}")
		return 2
	print(f"emulator: {run}")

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
	project = sdk / "tests" / "qoa_frames"
	satasset = Path(entries["SATURN_HOST_TOOLS"]) / ("satasset.exe" if os.name == "nt" else "satasset")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-qoa-frames-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []
	try:
		from audio_codecs import read_header
		h = read_header(project / "qoa_frames_test.h", "QOAF")
		cases = cases_make(satasset, base)
		cases_write(base / "cases", cases)

		libcodec = sdk / "janus" / "libcodec"
		if args.control:
			copy = base / "libcodec"
			copy.mkdir(exist_ok=True)
			for name in ("qoa.c", "qoa.h", "qoa_sh2.sx"):
				shutil.copyfile(libcodec / name, copy / name)
			text = (copy / "qoa.c").read_text(encoding="utf-8")
			if text.count(CHECK) != 1:
				raise RuntimeError("the check isn't in qoa.c once, so there is nothing for the control to take out")
			(copy / "qoa.c").write_text(text.replace(CHECK, ""), encoding="utf-8", newline="\n")
			libcodec = copy

		# The host's walk.
		command([cmake, "-S", project / "host", "-B", base / "host", "-DCMAKE_BUILD_TYPE=Release",
			f"-DQOAF_LIBCODEC={libcodec.as_posix()}"])
		command([cmake, "--build", base / "host", "--config", "Release"])
		walk = base / "host" / "bin" / ("walk.exe" if os.name == "nt" else "walk")
		host = []
		for n, (_, data, _, _) in enumerate(cases):
			path = base / f"case{n}.qoa"
			path.write_bytes(data)
			host.append(tuple(int(v) for v in command([walk, path]).split()))

		# The disc.
		configure = [cmake, "-S", project, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", f"-DQOAF_CASES={(base / 'cases').as_posix()}",
			f"-DQOAF_LIBCODEC={libcodec.as_posix()}"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])
		dump = base / "dump"
		code, lines, stderr = framecheck.run_emulator(run, base / "build" / "qoa_frames.cue", FRAMES, base / "frame.png",
			None, dump)
		if code not in (0, 1):
			raise RuntimeError(f"{run.kind}, {FRAMES} frames (exit {code}): {stderr[-1000:]}")
		vram = (dump / "vdp2-vram.bin").read_bytes()
		if len(vram) != VDP2_VRAM_SIZE:
			raise RuntimeError(f"vdp2-vram.bin is {len(vram)} bytes")
		words = struct.unpack_from(f">{h['RECORD_WORDS']}I", vram, h["RECORD_OFFSET"])
		if words[h["W_MAGIC"]] != h["MAGIC"] or words[h["W_CASES"]] != len(cases):
			raise RuntimeError(f"no record of {len(cases)} cases: {words[:3]}")
		now = words[h["W_CASE_NOW"]]
		crashed = words[h["W_DONE"]] == h["CRASHED"]
		if not crashed and words[h["W_DONE"]] != h["DONE"]:
			raise RuntimeError(f"the disc was not done in {FRAMES} frames, in the case {now}")

		for n, (name, _, want, malformed) in enumerate(cases):
			got = tuple(words[h["W_CASE0"] + n * h["CASE_WORDS"]:][:h["CASE_WORDS"]])
			sh2 = "address error" if crashed and n == now else "not reached" if crashed and n > now else str(got)
			print(f"{name}: expected {want}, the host {host[n]}, the SH-2 {sh2}")
			if not malformed or not args.control:
				if host[n] != want:
					failures.append(f"{name}: the host gives {host[n]}, not {want}")
				if (not crashed or n < now) and got != want:
					failures.append(f"{name}: the SH-2 gives {got}, not {want}")
			elif host[n][3] != 0:
				# Without the check the host, which reads bytes, follows any size to the file's end.
				failures.append(f"control: {name}: the host without the check gives {host[n]}, an error")
		if args.control:
			first = next(n for n, c in enumerate(cases) if c[3])
			if not crashed or now != first:
				failures.append(f"control: the SH-2 without the check did not take an address error in '{cases[first][0]}'")
			else:
				print(f"ok: without the check, an address error on the SH-2 in '{cases[first][0]}', and no error on the host")
		elif crashed:
			failures.append(f"{cases[now][0]}: an address error on the SH-2")
	except (RuntimeError, OSError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
	for f in failures:
		print(f"FAIL: {f}")
	print("qoa_frames: " + ("checks failed" if failures else "passed"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
