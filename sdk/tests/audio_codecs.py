#!/usr/bin/env python3
"""
Name:         audio_codecs.py
Description:  Measures the audio codecs a Saturn could play (issue #50): encodes a sound with each candidate at each
              lowered setting, decodes it on this machine and on the native emulator with the same decoders, checks
              that both give the same samples, and prints the table: bit rate, CPU for each second of sound, RAM, and
              the quality against the original. --build-only leaves the discs for a console.
Version:      0.2.0
Created:      30-11-2026
Modified:     22-12-2026 (0.2.0: --setting, a disc of some settings, for a console, #50), 16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.2: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #50): each disc's samples are checked by a hash of them all against the host's
decoder, and QOA's are checked against the format's reference decoder too (satasset's --wav), so a decoder that is
fast and wrong fails. libcodec's SH-2 assembly and its C are two discs that must give the same samples. The quality is
the signal to noise ratio and the noise to mask ratio (codecs/host/quality.c), of the sound as it is heard, at the
SCSP's rate, against the original.

Its controls: the same sound against itself has no noise; a tone with noise beside it has a better noise to mask ratio
than the same tone with the same noise far from it, at the same signal to noise ratio; and --control flip flips a byte
of a QOA clip on the disc only, which must give another hash and nothing else.

The times are the native's until the console's run. The 68000's are the native's too, with nothing else reading
sound RAM: no slot plays while it decodes.

    py sdk/tests/audio_codecs.py <repository's build of the sdk> [--third-party FOLDER] [--fetch] [--music WAV]...
        [--seconds N] [--disc NAME]... [--setting NAME]... [--build-only] [--control flip] [--keep FOLDER]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

It needs ffmpeg on PATH, for its Vorbis and FLAC encoders. The candidates' decoders are not in the repository:
--fetch clones them, at the commits below, into the third-party folder (default: build/third-party/codecs). Without
--music the sound is one made here, which any machine can measure; real music gives the numbers that matter, and
only the first file goes on the discs, cut to --seconds.
"""

import argparse
import math
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from frt_perf import CLOCK_HZ, read_cache

# The decoders' sources: folder, repository, branch and commit.
THIRD_PARTY = [
	("tremor", "https://gitlab.xiph.org/xiph/tremor.git", "820fb3237ea81af44c9cc468c8b4e20128e3e5ad"),
	("ogg", "https://gitlab.xiph.org/xiph/ogg.git", "be05b13e98b048f0b5a0f5fa8ce514d56db5f822"),
	("dr_libs", "https://github.com/mackron/dr_libs.git", "dfbebc36e7a17a0f9511798c1bd77d96f0e74413"),
]

# The settings: name, kind, rate, channels, and the encoder's options. QOA has none: 3.2 bits a sample and its frames'
# headers, 6.4625 bits a second for each Hz of stereo, so 39,600 Hz is 256 kbps, the issue's target. The Vorbis ones
# go down from it.
SETTINGS = {
	"Q44S": ("qoa", 44100, 2, []),
	"Q39S": ("qoa", 39600, 2, []),
	"Q32S": ("qoa", 32000, 2, []),
	"Q44M": ("qoa", 44100, 1, []),
	"Q32M": ("qoa", 32000, 1, []),
	"Q22M": ("qoa", 22050, 1, []),
	"V256": ("ogg", 44100, 2, ["-c:a", "libvorbis", "-b:a", "256k"]),
	# The issue's 256 kbps itself (#50, 05-12-2026): libvorbis asked 256k gives 285 kbps over the four tracks' 10 s
	# (docs/decisions.md), and asked 236k 257, beside QOA's Q39S at 256.
	"V236": ("ogg", 44100, 2, ["-c:a", "libvorbis", "-b:a", "236k"]),
	"V128": ("ogg", 44100, 2, ["-c:a", "libvorbis", "-b:a", "128k"]),
	"V32S": ("ogg", 32000, 2, ["-c:a", "libvorbis", "-q:a", "1"]),
	"V32M": ("ogg", 32000, 1, ["-c:a", "libvorbis", "-q:a", "2"]),
	"V22M": ("ogg", 22050, 1, ["-c:a", "libvorbis", "-q:a", "0"]),
	"F44S": ("flac", 44100, 2, ["-c:a", "flac", "-compression_level", "8"]),
}

QOA_SETTINGS = [n for n, s in SETTINGS.items() if s[0] == "qoa"]
# The 68000's: one channel only, what could be within its reach.
M68K_SETTINGS = [n for n in QOA_SETTINGS if SETTINGS[n][2] == 1]
VORBIS_SETTINGS = [n for n, s in SETTINGS.items() if s[0] == "ogg"]
# Each disc (codecs/CMakeLists.txt), its clips, and the host's decoder of the same sources. "none" decodes nothing:
# its size is what every disc has besides its decoder.
DISCS = {
	"none": ([], None),
	"qoa": (QOA_SETTINGS, "qoa"),
	"qoa_c": (QOA_SETTINGS, "qoa_c"),
	"qoa_m68k": (M68K_SETTINGS, "qoa"),
	"vorbis": (VORBIS_SETTINGS, "vorbis"),
	"flac": (["F44S"], "flac"),
}

# The QOA disc's last clip: the sound saturn_add_asset links into it (codecs/CMakeLists.txt), at this setting.
LINKED = "LINK"
LINKED_AS = "Q22M"

# A disc reaches main() near frame 855; decoding runs from there. Twice as many each time it isn't done, up to this.
FRAMES = 3180
FRAMES_MAX = 24180

VDP2_VRAM_SIZE = 0x80000
SECONDS = 3
BYTES_A_KB = 1024.0

# The sound made here: 48 kHz, as the sources the issue talks of.
MADE_RATE = 48000
MADE_SECONDS = 4
MADE_SEED = 50


def read_header(path, prefix):
	"""A test header's <prefix>_ defines, values resolved and the names without the prefix."""
	raw = {}
	for line in path.read_text(encoding="utf-8").splitlines():
		match = re.match(rf"#define\s+({prefix}_\w+)\s+(.+)", re.sub(r"//.*|/\*.*?\*/", "", line))
		if match:
			raw[match.group(1)] = match.group(2).strip()

	def resolve(name):
		value = re.sub(r"(?<=[0-9A-Fa-f])UL\b", "", raw[name])
		value = re.sub(rf"{prefix}_\w+", lambda m: str(resolve(m.group(0))), value)
		# The header is the repository's own, and only numbers, parentheses and arithmetic ever reach eval.
		if not re.fullmatch(r"[0-9A-Fa-fxX()+\-* ]+", value):
			raise ValueError(f"not an integer expression: {name} = {raw[name]}")
		return int(eval(value, {"__builtins__": {}}, {}))

	return {name[len(prefix) + 1:]: resolve(name) for name in raw}


def wav_write(path, rate, channels, samples):
	data = struct.pack(f"<{len(samples)}h", *samples)
	fmt = struct.pack("<HHIIHH", 1, channels, rate, rate * channels * 2, channels * 2, 16)
	path.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<I", 16) + fmt + b"data"
		+ struct.pack("<I", len(data)) + data)


def made_sound(path):
	"""Chords of four decaying notes with their overtones, a bass, and noise hits, across the two channels: nothing
	any codec is made for, and every sample the same on every machine."""
	rng = random.Random(MADE_SEED)
	count = MADE_RATE * MADE_SECONDS
	left = [0.0] * count
	right = [0.0] * count
	beat = MADE_RATE // 4
	for b in range(count // beat):
		start = b * beat
		root = 110.0 * 2 ** (rng.choice([0, 3, 5, 7, 10]) / 12)
		for note, pan in ((1.0, 0.5), (1.26, 0.2), (1.5, 0.8), (2.0, 0.35)):
			for overtone in range(1, 8):
				hz = root * note * 2 * overtone
				if hz > MADE_RATE * 0.45:
					break
				step = 2 * math.pi * hz / MADE_RATE
				level = 0.09 / overtone
				for i in range(min(beat * 2, count - start)):
					v = level * math.exp(-i / (MADE_RATE * 0.25 / overtone)) * math.sin(step * i)
					left[start + i] += v * (1 - pan)
					right[start + i] += v * pan
		for i in range(min(beat, count - start)):
			v = 0.25 * math.exp(-i / 900.0) * rng.uniform(-1, 1) if b % 2 else 0.35 * math.exp(-i / 4000.0) * math.sin(
				2 * math.pi * 55 * i / MADE_RATE)
			left[start + i] += v
			right[start + i] += v
	peak = max(max(map(abs, left)), max(map(abs, right)))
	samples = []
	for a, b in zip(left, right):
		samples += [round(a / peak * 30000), round(b / peak * 30000)]
	wav_write(path, MADE_RATE, 2, samples)


class Run:
	"""A command that must work: its stdout, or a RuntimeError with what it said."""

	@staticmethod
	def out(*cmd):
		cmd = [str(c) for c in cmd]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			raise RuntimeError(f"{' '.join(cmd)}: exit {r.returncode}: {(r.stdout + r.stderr).strip()[-1500:]}")
		return r.stdout


def fetch(folder, sources):
	"""Clones each source (THIRD_PARTY's entries) at its commit into folder, unless it is there."""
	for name, url, commit in sources:
		path = folder / name
		if (path / ".git").exists():
			continue
		path.mkdir(parents=True, exist_ok=True)
		Run.out("git", "-C", path, "init", "-q")
		Run.out("git", "-C", path, "fetch", "-q", "--depth", "1", url, commit)
		Run.out("git", "-C", path, "checkout", "-q", "FETCH_HEAD")
		print(f"fetched {name} at {commit}")


def third_party_check(folder, sources):
	"""Each source must be in folder at its commit: the figures of any other would be another decoder's."""
	for name, _, commit in sources:
		if not (folder / name).is_dir():
			raise RuntimeError(f"no {name} in {folder}: run with --fetch")
		head = Run.out("git", "-C", folder / name, "rev-parse", "HEAD").strip()
		if head != commit:
			raise RuntimeError(f"{folder / name} is at {head}, not at {commit}")


def third_party_options(folder):
	"""The CMake options that say where the sources are."""
	third_party_check(folder, THIRD_PARTY)
	return [f"-DCODECS_TREMOR={(folder / 'tremor').as_posix()}",
		f"-DCODECS_OGG={(folder / 'ogg').as_posix()}", f"-DCODECS_DR_LIBS={(folder / 'dr_libs').as_posix()}"]


class Encoder:
	def __init__(self, satasset, host, ffmpeg):
		self.satasset, self.host, self.ffmpeg = satasset, host, ffmpeg

	def encode(self, name, original, folder):
		"""Encodes original at a setting. Returns the file."""
		kind, rate, channels, options = SETTINGS[name]
		folder.mkdir(parents=True, exist_ok=True)
		# Every candidate gets the same lowered sound: satasset's resampler's and mix's.
		lowered = folder / f"{rate}-{channels}.wav"
		base = folder / f"{rate}-{channels}"
		if not lowered.is_file():
			Run.out(self.satasset, "qoa", original, f"{base}.qoa", f"{base}.h", "sound", "--rate", rate, "--channels",
				channels, "--wav", f"{base}.dec.wav", "--pcm", lowered)
		encoded = folder / f"{name}.{kind}"
		if kind == "qoa":
			shutil.copyfile(f"{base}.qoa", encoded)
		else:
			Run.out(self.ffmpeg, "-v", "error", "-y", "-i", lowered, *options, encoded)
		return encoded

	def decode(self, decoder, encoded, wav):
		"""The host's decoder: (rate, channels, samples, hash, heap)."""
		words = Run.out(self.host / f"decode_{decoder}", encoded, wav).split()
		return int(words[0]), int(words[1]), int(words[2]), int(words[3], 16), int(words[4])

	def quality(self, original, decoded):
		"""(SNR dB, noise to mask ratio dB, disturbed frames %)."""
		return tuple(float(v) for v in Run.out(self.host / "quality", original, decoded).split())


def quality_controls(encoder, folder, made):
	"""The measure's own controls. Returns the failures."""
	failures = []
	snr, nmr, disturbed = encoder.quality(made, made)
	if snr < 900 or nmr > -900 or disturbed != 0:
		failures.append(f"a sound against itself: SNR {snr}, NMR {nmr}, {disturbed}% disturbed")
	# A 1 kHz tone, and the same tone with the same small second tone beside it (1.05 kHz) and far from it (5 kHz):
	# the tone hides the first and not the second.
	rate = 44100
	tone = [0.5 * math.sin(2 * math.pi * 1000 * i / rate) for i in range(rate)]
	paths = {}
	for name, hz in (("tone", None), ("near", 1050), ("far", 5000)):
		extra = [0.004 * math.sin(2 * math.pi * hz * i / rate) if hz else 0.0 for i in range(rate)]
		paths[name] = folder / f"control-{name}.wav"
		wav_write(paths[name], rate, 1, [round((a + b) * 32767) for a, b in zip(tone, extra)])
	near = encoder.quality(paths["tone"], paths["near"])
	far = encoder.quality(paths["tone"], paths["far"])
	print(f"info: the measure's control: noise beside a tone, SNR {near[0]:.1f} dB, NMR {near[1]:.1f} dB, "
		f"{near[2]:.0f}% disturbed; the same far from it, SNR {far[0]:.1f} dB, NMR {far[1]:.1f} dB, {far[2]:.0f}%")
	if abs(near[0] - far[0]) > 0.5 or near[2] != 0 or far[2] != 100 or far[1] < near[1] + 10:
		failures.append("the noise to mask ratio doesn't tell noise a tone hides from noise it doesn't")
	return failures


def clips_write(folder, disc, clips):
	"""<folder>/<disc>/clips.h and CLIPS/ for a disc: clips is [(name, encoded, hash)], encoded None for
	the sound linked into the program."""
	base = folder / disc
	(base / "CLIPS").mkdir(parents=True, exist_ok=True)
	lines = ["/* Written by audio_codecs.py */", "#ifndef CLIPS_H", "#define CLIPS_H", "", "#include <stdint.h>", "",
		"typedef struct { const char *name; const char *path; uint32_t hash; } clip_t;", "",
		f"#define CLIPS {len(clips)}", "static const clip_t _clips[CLIPS] = {"]
	for name, encoded, digest in clips:
		if encoded is None:
			lines.append(f'\t{{ "{name}", 0, 0x{digest:08X}UL }},')
			continue
		target = f"{name}.{encoded.suffix[1:].upper()[:3]}"
		shutil.copyfile(encoded, base / "CLIPS" / target)
		lines.append(f'\t{{ "{name}", "CLIPS/{target}", 0x{digest:08X}UL }},')
	lines += ["};", "", "#endif", ""]
	(base / "clips.h").write_text("\n".join(lines), newline="\n")


def disc_run(run, cue, folder, h):
	"""Runs a disc until its record is done. h has its header's names without their prefix. Returns the record's
	words."""
	frames = FRAMES
	while True:
		dump = folder / f"{cue.stem}.dump"
		code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / f"{cue.stem}.png", None, dump, extra_args=[])
		if code not in (0, 1):
			raise RuntimeError(f"{run.kind} on {cue.name}, {frames} frames (exit {code}): {stderr[-1000:]}")
		vram = (dump / "vdp2-vram.bin").read_bytes()
		if len(vram) != VDP2_VRAM_SIZE:
			raise RuntimeError(f"vdp2-vram.bin is {len(vram)} bytes")
		count = h["RECORD_WORDS"]
		offset = h["RECORD_OFFSET"]
		words = struct.unpack(f">{count}I", vram[offset:offset + 4 * count])
		if words[h["W_MAGIC"]] == h["MAGIC"] and words[h["W_DONE"]] == h["DONE"]:
			return words
		frames *= 2
		if frames > FRAMES_MAX:
			raise RuntimeError(f"{cue.name} was not done in {frames // 2} frames")


def program_size(size_tool, elf):
	"""The program's bytes in memory: code, constants, data and cleared memory."""
	return int(Run.out(size_tool, elf).splitlines()[1].split()[3])


def main():
	parser = argparse.ArgumentParser(description="The audio codecs a Saturn could play (issue #50).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--third-party", metavar="FOLDER", help="the decoders' sources (default: build/third-party/codecs)")
	parser.add_argument("--fetch", action="store_true", help="clone the decoders' sources first")
	parser.add_argument("--music", metavar="WAV", action="append", default=[],
		help="measure this sound (any file satasset takes); the first one goes on the discs")
	parser.add_argument("--seconds", type=float, default=SECONDS, help=f"of the first sound, on the discs (default {SECONDS})")
	parser.add_argument("--disc", action="append", choices=[d for d in DISCS if d != "none"], help="only these discs")
	parser.add_argument("--setting", action="append", choices=list(SETTINGS),
		help="a disc that has any of these runs only those it has (a console's disc of one setting)")
	parser.add_argument("--build-only", action="store_true", help="build the discs and stop: for a console")
	parser.add_argument("--control", choices=["flip"], help="flip a byte of a QOA clip on the disc: its hash must be another")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = None if args.build_only else framecheck.resolve_run(args)
	except ValueError as e:
		print(f"codecs: {e}")
		return 2
	if run is not None:
		print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	ffmpeg = shutil.which("ffmpeg")
	if ffmpeg is None:
		print("codecs: no ffmpeg on PATH: it encodes the Vorbis and FLAC clips")
		return 2
	satasset = shutil.which("satasset", path=entries["SATURN_HOST_TOOLS"])
	if satasset is None:
		print(f"FAIL: no satasset in {entries['SATURN_HOST_TOOLS']}")
		return 1

	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "codecs"
	h = read_header(project / "codecs_test.h", "CODECS")
	third_party = Path(args.third_party).resolve() if args.third_party else sdk.parent / "build" / "third-party" / "codecs"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-codecs-"))
	base.mkdir(parents=True, exist_ok=True)
	discs = args.disc or [d for d in DISCS if d != "none"]
	if args.control:
		if args.setting:
			print("codecs: --control takes every setting, not --setting")
			return 2
		discs = ["qoa"]
	# Each disc's settings: all of its own, or those of them --setting names.
	settings = {d: [n for n in DISCS[d][0] if n in (args.setting or [])] or DISCS[d][0] for d in DISCS}
	failures = []
	try:
		if args.fetch:
			fetch(third_party, THIRD_PARTY)
		options = third_party_options(third_party)

		# The host's decoders and the quality measure, with this machine's compiler.
		for cmd in ([cmake, "-S", str(project / "host"), "-B", str(base / "host"), "-DCMAKE_BUILD_TYPE=Release", *options],
				[cmake, "--build", str(base / "host"), "--config", "Release"]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		encoder = Encoder(satasset, base / "host" / "bin", ffmpeg)

		made = base / "made.wav"
		made_sound(made)
		failures += quality_controls(encoder, base, made)

		# The discs' sound: the first one's first seconds, from a whole WAV of it.
		sounds = [Path(m).resolve() for m in args.music] or [made]
		clip = base / "clip.wav"
		Run.out(ffmpeg, "-v", "error", "-y", "-i", sounds[0], "-t", args.seconds, "-c:a", "pcm_s16le", clip)

		wanted = [n for n in SETTINGS if any(n in settings[d] for d in discs)]
		encoded = {}
		expected = {}
		for name in wanted:
			encoded[name] = encoder.encode(name, clip, base / "clips")
		for disc in discs:
			names, decoder = settings[disc], DISCS[disc][1]
			clips = []
			for name in names:
				wav = base / "clips" / f"{name}.{decoder}.wav"
				info = encoder.decode(decoder, encoded[name], wav)
				expected[(disc, name)] = info
				clips.append((name, encoded[name], info[3]))
				# QOA's samples are the format's reference decoder's, which satasset wrote.
				if SETTINGS[name][0] == "qoa":
					reference = base / "clips" / f"{SETTINGS[name][1]}-{SETTINGS[name][2]}.dec.wav"
					if wav.read_bytes() != reference.read_bytes():
						failures.append(f"{name}: libcodec's samples ({decoder}) are not the reference decoder's")
			# The linked sound is one of the settings: it goes where that one does.
			if disc == "qoa" and LINKED_AS in names:
				clips.append((LINKED, None, expected[(disc, LINKED_AS)][3]))
			clips_write(base / "discs-clips", disc, clips)
		shutil.copyfile(clip, base / "discs-clips" / "linked.wav")
		# "none" has a clip too, so its program keeps all of main.c and run_sh2.c: its decoder refuses any file.
		empty = base / "none.txt"
		empty.write_text("no sound\n", newline="\n")
		clips_write(base / "discs-clips", "none", [("NONE", empty, 0)])
		if args.control == "flip":
			path = base / "discs-clips" / "qoa" / "CLIPS" / "Q44S.QOA"
			data = bytearray(path.read_bytes())
			# In the fourth slice of the first frame, past the file's header, the frame's and the two predictors: a
			# residual of the left channel, so its samples change from there on (codecs' qoa.h has the sizes).
			at = 8 + 8 + 2 * 16 + 2 * 8 + 4
			data[at] ^= 0x10
			path.write_bytes(bytes(data))

		configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
			f"-DCODECS_CLIPS={(base / 'discs-clips').as_posix()}", f"-DCODECS_DISCS={';'.join(['none'] + discs)}", *options]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
				"SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		if args.build_only:
			print("\n".join(f"codecs: {base / 'build' / f'codecs_{d}.cue'}" for d in discs))
			return 1 if failures else 0

		size_tool = shutil.which("sh2eb-elf-size", path=str(Path(entries["SATURN_TOOLCHAIN"]) / "bin"))
		if size_tool is None:
			raise RuntimeError(f"no sh2eb-elf-size in {entries['SATURN_TOOLCHAIN']}/bin")
		base_size = program_size(size_tool, base / "build" / "codecs_none.elf")

		# Each setting's quality, over every sound, decoded by the host's decoder of its kind.
		quality = {}
		for name in wanted:
			decoder = {"qoa": "qoa", "ogg": "vorbis", "flac": "flac"}[SETTINGS[name][0]]
			figures = []
			for i, sound in enumerate(sounds):
				folder = base / f"sound{i}"
				wav = folder / f"{name}.wav"
				file = encoder.encode(name, sound, folder)
				info = encoder.decode(decoder, file, wav)
				snr, nmr, disturbed = encoder.quality(sound, wav)
				figures.append((file.stat().st_size * 8 * info[0] / info[2] / 1000, snr, nmr, disturbed))
			quality[name] = [sum(f[k] for f in figures) / len(figures) for k in range(4)]

		print(f"the sounds: {', '.join(s.name for s in sounds)}; on the discs, the first one's first {args.seconds} s")
		print("disc       clip   kHz ch  kbps   ms/s   CPU %  start ms  piece ms  program KB  heap KB  stack KB  SNR dB  NMR dB  disturbed %")
		for disc in discs:
			words = disc_run(run, base / "build" / f"codecs_{disc}.cue", base, h)
			div = 8 << (2 * words[h["W_CLOCK_DIV"]])
			ms = div * 1000.0 / CLOCK_HZ[words[h["W_CLOCK"]]]
			size = program_size(size_tool, base / "build" / f"codecs_{disc}.elf") - base_size
			linked = disc == "qoa" and LINKED_AS in settings[disc]
			if disc == "qoa":
				# The linked sound is the disc's, not the decoder's. The program links it whether a clip reads it or not.
				size -= (base / "build" / "codecs_qoa.assets" / "linked.qoa").stat().st_size
			for n, clip_name in enumerate(settings[disc] + ([LINKED] if linked else [])):
				name = LINKED_AS if clip_name == LINKED else clip_name
				w = words[h["W_CLIP"] + n * h["CLIP_WORDS"]:][:h["CLIP_WORDS"]]
				rate, channels, samples, digest, _ = expected[(disc, name)]
				got = (w[h["C_RATE"]], w[h["C_CHANNELS"]], w[h["C_SAMPLES"]])
				if w[h["C_OK"]] != 1:
					failures.append(f"{disc} {clip_name}: the disc could not decode it")
					continue
				flipped = args.control == "flip" and name == "Q44S"
				if got != (rate, channels, samples) or (w[h["C_HASH"]] == digest) == flipped:
					failures.append(f"{disc} {clip_name}: rate, channels, samples {got} and hash {w[h['C_HASH']]:08X}; the "
						f"host's {(rate, channels, samples)} and {digest:08X}" + (", with a byte flipped on the disc" if flipped else ""))
				start = w[h["C_START"]]
				cost = w[h["C_DECODE"]] * ms / ((samples - (h["PIECE"] if start else 0)) / rate)
				kbps, snr, nmr, disturbed = quality[name]
				print(f"{disc:10s} {clip_name:5s} {rate / 1000:4.1f} {channels:2d} {kbps:5.0f} {cost:6.1f} {cost / 10:6.1f}% "
					f"{start * ms:9.1f} {w[h['C_PIECE']] * ms:9.2f} {size / BYTES_A_KB:10.1f} {w[h['C_HEAP']] / BYTES_A_KB:8.1f} "
					f"{w[h['C_STACK']] / BYTES_A_KB:8.1f} {snr:9.1f} {nmr:7.1f} {disturbed:9.1f}")
		if failures:
			print("\n".join(f"FAIL: {f}" for f in failures))
			print("codecs: checks failed")
			return 1
		if args.control:
			print("ok: the flipped byte changes its clip's hash, and no other's")
		print("codecs: passed")
		return 0
	except RuntimeError as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
