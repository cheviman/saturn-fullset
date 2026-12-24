#!/usr/bin/env python3
"""
Name:         asset_use.py
Description:  USE, a sound's use (issue #50): saturn_add_asset() and saturn_qoa_file() give the same bytes by USE and
              by FORMAT, RATE and CHANNELS written by hand, for a WAV, an MP3, an Ogg, a FLAC and an MP4's sound; what
              they make is the table's rate, channels and bits; RATE and CHANNELS given win; a wrong name is refused,
              and a sound that needs ffmpeg says so where there is none; a WAV with a loop that has to be converted keeps
              it (#986). Only the assets are built, no program.
Version:      0.2.0
Created:      22-12-2026
Modified:     24-12-2026 (0.2.0: the looped WAVs built and their loops checked, #986); 22-12-2026
Author:       Sebastian Toyos

The expected rate, channels and bits are the table's (docs/decisions.md, "A setting for each use"), written here and
not read from the CMake files.

    py sdk/tests/asset_use.py <repository's build of the sdk> [--keep FOLDER]

It needs ffmpeg on PATH, to make the MP3, the Ogg, the FLAC and the MP4.
"""

import argparse
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
from frt_perf import read_cache

# The table: USE's name, the FORMAT and what it makes of a 48 kHz stereo source.
USES = {
	"menu": ("qoa", 44100, 2),
	"game": ("qoa", 39600, 2),
	"voice": ("qoa", 32000, 1),
	"effect": ("pcm", 44100, 1),
}
SOURCES = ("wav", "mp3", "ogg", "flac", "mp4")
SOURCE_RATE = 48000
# The same by hand. effect has no rate of its own: a sound keeps its own, at most the SCSP's.
BY_HAND = {
	"menu": "FORMAT qoa RATE 44100 CHANNELS 2",
	"game": "FORMAT qoa RATE 39600 CHANNELS 2",
	"voice": "FORMAT qoa RATE 32000 CHANNELS 1",
	"effect": "FORMAT pcm CHANNELS 1",
}


# The looped WAVs (#986), stereo so pcm converts them: name, rate, saturn_add_asset's extra words, and the rate and the
# loop's length each must come to. The loop is LOOP_LENGTH samples, 5 turns of the sine; at 44100 Hz it would be 918.75
# samples, so a 48 kHz one goes to the nearest rate it is whole at, 918 of them, 44064 Hz.
LOOP_FIRST, LOOP_LENGTH, LOOP_AFTER = 400, 1000, 300
LOOPED = (
	("same", 22050, "", 22050, LOOP_LENGTH),
	("fast", 48000, "", 48000 * 918 / LOOP_LENGTH, 918),
	("half", 44100, "RATE 22050", 22050, LOOP_LENGTH // 2),
	("slow", 48000, "RATE 11025", 48000 * 229 / LOOP_LENGTH, 229),
)
# How far a sample may be from the sine, in 16-bit steps, away from where the sound starts and is cut dead: the two
# roundings to 16 bits and the resampler's band (tools/tests/satasset_rate.py).
LOOP_NEAR = 2
# How much later than its place the loop may start: as far as the resampler looks (tools/asset/audio.h).
LOOP_LATER = 96


def loop_level(at):
	"""The looped WAVs' sound mixed to mono, `at` samples of the source from its first."""
	return 9000 * math.sin(2 * math.pi * 5 * at / LOOP_LENGTH)


def looped_write(path, rate):
	"""A stereo WAV, the sine at two levels, with a smpl chunk's loop and more sound after its end, which isn't its."""
	data = bytearray()
	end = LOOP_FIRST + LOOP_LENGTH
	for i in range(end + LOOP_AFTER):
		level = loop_level(i) if i < end else 0
		data += struct.pack("<hh", round(level * 4 / 3), round(level * 2 / 3))
	smpl = struct.pack("<9I", 0, 0, 0, 60, 0, 0, 0, 1, 0) + struct.pack("<6I", 0, 0, LOOP_FIRST, end - 1, 0, 0)
	body = (b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 2, rate, rate * 4, 4, 16) + b"data" + struct.pack("<I", len(data))
		+ data + b"smpl" + struct.pack("<I", len(smpl)) + smpl)
	path.write_bytes(b"RIFF" + struct.pack("<I", len(body)) + body)


def loop_wrong(header, words, rate, exact, length):
	"""What is wrong with a looped asset, or None: its loop's length and rate, so its pitch; where it starts; the first
	sample of the loop again at its end; and the sound, from the start of the loop on."""
	first, count = header.get("LOOP_START"), header["SAMPLES"]
	if first is None:
		return "no LOOP_START"
	samples = [w - 0x10000 if w & 0x8000 else w for w in words]
	if len(samples) != count or header["RATE"] != round(exact):
		return f"{header}, {len(samples)} samples written"
	if count - 1 - first != length:
		return f"a loop of {count - 1 - first} samples, not {length}"
	place = LOOP_FIRST * exact / rate
	if not place <= first <= place + LOOP_LATER + 1:
		return f"the loop starts at {first}, not from {place:.1f}"
	if samples[-1] != samples[first]:
		return "its last sample isn't the loop's first"
	worst = max(abs(samples[i] - loop_level(i * rate / exact)) for i in range(first, count))
	return f"{worst:.1f} steps from the sound" if worst > LOOP_NEAR else None


def wav_write(path, rate, channels, frames):
	data = bytearray()
	for i in range(frames):
		for c in range(channels):
			# A triangle wave, one per channel: no two samples' rounding to argue about.
			phase = (i * (3 + 2 * c)) % 200
			data += struct.pack("<h", (phase if phase < 100 else 200 - phase) * 240 - 12000)
	fmt = struct.pack("<HHIIHH", 1, channels, rate, rate * channels * 2, channels * 2, 16)
	path.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<I", 16) + fmt + b"data"
		+ struct.pack("<I", len(data)) + data)


def make_sources(folder, ffmpeg):
	wav_write(folder / "in.wav", SOURCE_RATE, 2, SOURCE_RATE // 2)
	# A mono 16-bit WAV at a slot's rate, which pcm takes as it is.
	wav_write(folder / "mono.wav", 22050, 1, 11025)
	for name, rate, *_ in LOOPED:
		looped_write(folder / f"loop_{name}.wav", rate)
	for name, options in (("mp3", ["-c:a", "libmp3lame", "-b:a", "192k"]), ("ogg", ["-c:a", "libvorbis"]),
			("flac", ["-c:a", "flac"])):
		subprocess.run([ffmpeg, "-v", "error", "-y", "-i", folder / "in.wav", *options, folder / f"in.{name}"], check=True)
	subprocess.run([ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc=size=64x64:rate=10", "-i",
		folder / "in.wav", "-shortest", "-c:v", "mpeg4", "-c:a", "aac", folder / "in.mp4"], check=True)


def project_write(folder, bad):
	"""The test's project: two programs with the same assets, one by USE (use_u) and one by hand (use_h)."""
	lines = ["cmake_minimum_required(VERSION 3.21)", "project(use LANGUAGES C CXX ASM)",
		"add_subdirectory(\"${SATURN_SDK}\" sdk)", "foreach(_p IN ITEMS use_u use_h)",
		"\tsaturn_add_disc(${_p} SOURCES main.c IP_TITLE \"ASSET USE\")", "endforeach()"]
	for use in USES:
		for source in SOURCES:
			lines.append(f"saturn_add_asset(use_u in.{source} USE {use} NAME {use}_{source})")
			lines.append(f"saturn_add_asset(use_h in.{source} {BY_HAND[use]} NAME {use}_{source})")
	# RATE and CHANNELS given win over USE; a WAV pcm takes as it is stays as it is.
	lines += ["saturn_add_asset(use_u in.wav USE menu RATE 22050 CHANNELS 1 NAME won)",
		"saturn_add_asset(use_h in.wav FORMAT qoa RATE 22050 CHANNELS 1 NAME won)",
		"saturn_add_asset(use_u mono.wav USE effect NAME asis)", "saturn_add_asset(use_h mono.wav FORMAT pcm NAME asis)",
		"saturn_add_asset(use_u in.mp3 USE effect RATE 11025 NAME low)",
		"saturn_add_asset(use_h in.mp3 FORMAT pcm RATE 11025 CHANNELS 1 NAME low)",
		"saturn_qoa_file(_u in.ogg NAME BYUSE.QOA USE voice)",
		"saturn_qoa_file(_h in.ogg NAME BYHAND.QOA RATE 32000 CHANNELS 1)",
		"add_custom_target(files DEPENDS \"${_u}\" \"${_h}\")"]
	for name, _, words, _, _ in LOOPED:
		lines += [f"saturn_add_asset(use_u loop_{name}.wav USE effect {words})",
			f"saturn_add_asset(use_h loop_{name}.wav FORMAT pcm CHANNELS 1 {words})"]
	if bad:
		lines.append(bad)
	(folder / "CMakeLists.txt").write_text("\n".join(lines) + "\n", newline="\n")
	(folder / "main.c").write_text("void\nmain(void)\n{\n}\n", newline="\n")


def targets():
	names = []
	for program in ("use_u", "use_h"):
		for use, (kind, _, _) in USES.items():
			ext = "qoa" if kind == "qoa" else "c"
			names += [f"{program}.assets/{use}_{source}.{ext}" for source in SOURCES]
		names += [f"{program}.assets/won.qoa", f"{program}.assets/asis.c", f"{program}.assets/low.c"]
		names += [f"{program}.assets/loop_{name}.c" for name, *_ in LOOPED]
	return names + ["files"]


def defines(path):
	return {m.group(1): m.group(2) for m in
		re.finditer(r"#define \w+?_(RATE|CHANNELS|BITS|SAMPLES|LOOP_START) (\d+)", path.read_text())}


def main():
	parser = argparse.ArgumentParser(description="USE, a sound's use (issue #50).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	args = parser.parse_args()

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_HOST_TOOLS"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	ffmpeg = shutil.which("ffmpeg")
	satasset = shutil.which("satasset", path=entries["SATURN_HOST_TOOLS"])
	if ffmpeg is None:
		print("asset_use: no ffmpeg on PATH: it makes the test's sounds")
		return 2
	if satasset is None:
		print(f"FAIL: no satasset in {entries['SATURN_HOST_TOOLS']}")
		return 1

	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-use-"))
	project = base / "project"
	build = base / "build"
	project.mkdir(parents=True, exist_ok=True)
	failures = []
	try:
		make_sources(project, ffmpeg)

		configure = [cmake, "-S", str(project), "-B", str(build), "-G", entries["CMAKE_GENERATOR"], "--toolchain",
			entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}", "-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
				"SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")

		# A wrong name, a FORMAT the use isn't, and a use with no file to stream: each stops the configure, saying so.
		for bad, said in (("saturn_add_asset(use_u in.wav USE cutscene NAME bad)", "USE 'cutscene' isn't one of"),
				("saturn_add_asset(use_u in.wav USE menu FORMAT pcm NAME bad)", "USE menu is FORMAT qoa, not pcm"),
				("saturn_qoa_file(_b in.wav NAME BAD.QOA USE effect)", "USE effect is PCM in sound RAM")):
			project_write(project, bad)
			r = subprocess.run(configure, capture_output=True, text=True)
			if r.returncode == 0 or said not in " ".join((r.stdout + r.stderr).split()):
				failures.append(f"{bad}: exit {r.returncode}, and no '{said}': {(r.stdout + r.stderr)[-600:]}")
			else:
				print(f"ok: refused: {bad}")

		project_write(project, "")
		for cmd in (configure, [cmake, "--build", str(build), "--target", *targets()]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		def same(by_use, by_hand, what):
			a, b = by_use.read_bytes(), by_hand.read_bytes()
			if a != b:
				failures.append(f"{what}: USE ({len(a)} bytes) and by hand ({len(b)}) differ")

		u, h = build / "use_u.assets", build / "use_h.assets"
		for use, (kind, rate, channels) in USES.items():
			for source in SOURCES:
				stem = f"{use}_{source}"
				same(u / f"{stem}.{'qoa' if kind == 'qoa' else 'c'}", h / f"{stem}.{'qoa' if kind == 'qoa' else 'c'}", stem)
				same(u / f"{stem}.h", h / f"{stem}.h", f"{stem}.h")
				got = defines(u / f"{stem}.h")
				want = {"RATE": rate, "CHANNELS": channels} if kind == "qoa" else {"RATE": rate, "BITS": 16}
				if any(int(got.get(k, -1)) != v for k, v in want.items()):
					failures.append(f"{stem}: {got}, not the table's {want}")
		same(u / "won.qoa", h / "won.qoa", "RATE and CHANNELS over USE menu")
		if (u / "won.qoa").read_bytes() == (u / "menu_wav.qoa").read_bytes():
			failures.append("RATE and CHANNELS given didn't win over USE menu")
		if (u / "menu_wav.qoa").read_bytes() == (u / "game_wav.qoa").read_bytes():
			failures.append("menu and game give the same bytes")
		same(u / "asis.c", h / "asis.c", "a mono 16-bit WAV with USE effect and with FORMAT pcm")
		same(u / "low.c", h / "low.c", "an MP3 with USE effect RATE 11025")
		if int(defines(u / "low.h").get("RATE", -1)) != 11025:
			failures.append(f"RATE 11025 with USE effect: {defines(u / 'low.h')}")
		same(build / "qoa" / "BYUSE.QOA", build / "qoa" / "BYHAND.QOA", "saturn_qoa_file USE voice")
		print(f"ok: {len(USES) * len(SOURCES)} uses and sources, and 4 more, compared by USE and by hand")

		# Without ffmpeg: what needs it says so, by name; a stereo WAV doesn't need it. PATH is an empty folder, and the
		# current folder too, which cmd.exe searches first.
		empty = base / "empty"
		empty.mkdir(exist_ok=True)
		env = dict(os.environ, PATH=str(empty))
		for label, args_ in (("qoa", ["qoa", project / "in.mp3", base / "x.qoa", base / "x.h", "x"]),
				("pcm", ["pcm", project / "in.mp4", base / "x.c", base / "x.h", "x", "--channels", "1"])):
			r = subprocess.run([satasset, *map(str, args_)], capture_output=True, text=True, env=env, cwd=empty)
			if r.returncode != 1 or "there is no ffmpeg on PATH" not in r.stderr:
				failures.append(f"{label} without ffmpeg: exit {r.returncode}: {r.stderr.strip()}")
			else:
				print(f"ok: {label} without ffmpeg: {r.stderr.strip()}")
		r = subprocess.run([satasset, "pcm", str(project / "in.wav"), str(base / "y.c"), str(base / "y.h"), "y",
			"--channels", "1"], capture_output=True, text=True, env=env, cwd=empty)
		if r.returncode:
			failures.append(f"a stereo WAV to pcm without ffmpeg: exit {r.returncode}: {r.stderr.strip()}")

		# A WAV with a loop that has to be converted keeps it, at the new rate if the rate changed (#986). The control: the
		# same asset with its loop said to start a sample later must be told apart.
		for name, rate, _, exact, length in LOOPED:
			same(u / f"loop_{name}.c", h / f"loop_{name}.c", f"loop_{name}")
			header = {k: int(v) for k, v in defines(u / f"loop_{name}.h").items()}
			words = [int(w, 16) for w in re.findall(r"0x([0-9A-F]{4})", (u / f"loop_{name}.c").read_text())]
			wrong = loop_wrong(header, words, rate, exact, length)
			if wrong:
				failures.append(f"loop_{name}: {wrong}")
			elif loop_wrong({**header, "LOOP_START": header["LOOP_START"] + 1}, words, rate, exact, length) is None:
				failures.append(f"loop_{name}: the control, its loop a sample later, passes")
			else:
				print(f"ok: loop_{name}: {LOOP_LENGTH} samples at {rate} Hz, {length} at {exact:g}, from {header['LOOP_START']}")

		if failures:
			print("\n".join(f"FAIL: {f}" for f in failures))
			print("asset_use: checks failed")
			return 1
		print("asset_use: passed")
		return 0
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
