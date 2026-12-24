#!/usr/bin/env python3
"""
Name:         video_codec.py
Description:  Checks and measures the Saturn's own video codec (#50, codec/video.h): encodes three clips with
              satvideo, checks what the files hold, decodes them on the native emulator (tests/video_codec) on one
              SH-2 and split between the two, checks every frame's hash against the PC's decoder, and prints each
              clip's rate, times, memory and SSIM, with Cinepak's SSIM at the same rate beside it. --table measures
              more rates on the PC alone. --build-only leaves the disc for a console.
Version:      0.2.0
Created:      22-12-2026
Modified:     24-12-2026 (0.2.0: the drive's warning, #985); 22-12-2026
Author:       Sebastian Toyos

The clips are made by ffmpeg, none downloaded: "fractal", a fractal being zoomed into, so the whole picture moves;
"cuts", flat areas, bars and boxes that move, cut every 0.8 s; "film", a soft still panned slowly with grain that
changes every frame. satvideo takes them as raw RGB24 frames (--raw), so what is compared is what it was given, and
both SSIMs are ffmpeg's in yuv420p against those frames.

Cinepak is only the yardstick (#50), never a supported format: ffmpeg's encoder, its quality setting searched for the
best that isn't over the clip's rate (tests/video.py).

The checks: the disc's hashes are the PC decoder's, frame by frame; the same clip encoded twice gives the same
bytes; satvideo fuzz decodes damaged copies with guards around the frames; a clip with sound carries whole QOA frames
whose samples add up, each chunk's ahead of its pictures; satvideo warns of a video past what a 2x drive reads, and of
no other (#985). The control, --control flip: a byte of the first clip is
flipped on the disc only, and the SH-2's frames must not be the PC's (or the decoder must refuse them).

    py sdk/tests/video_codec.py <repository's build of the sdk> [--table] [--build-only] [--control flip]
        [--keep FOLDER] [--jobs N] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

It needs ffmpeg on PATH; satvideo is taken from the build's SATURN_HOST_TOOLS.
"""

import argparse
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
import pieces
from audio_codecs import BYTES_A_KB, Run, disc_run, read_header
from frt_perf import CLOCK_HZ, read_cache
from video import cinepak_encode, quality

WIDTH, HEIGHT, FPS = 320, 224, 15
FORMATS = ("rgb555", "p8")
# The disc's videos: name, clip, format, the picture's KB a second.
DISC = [("FRA_RGB", "fractal", "rgb555", 200), ("FRA_P8", "fractal", "p8", 200), ("CUT_RGB", "cuts", "rgb555", 200),
	("CUT_P8", "cuts", "p8", 200), ("FLM_RGB", "film", "rgb555", 200), ("FLM_P8", "film", "p8", 200)]
TABLE_RATES = (200, 170, 150, 100)

FRACTAL = "mandelbrot=size=640x448:rate=30:start_scale=0.2:end_scale=0.002:end_pts=120"
STILL = "mandelbrot=size=900x640:rate=1:start_scale=0.012:end_scale=0.012:inner=period"
SCALE = f"scale={WIDTH}:{HEIGHT}:flags=lanczos"
# Frames fuzzed and rounds.
FUZZ_ROUNDS = 200
FUZZ_SEED = 1


def make_clips(ffmpeg, folder):
	"""The three clips as raw RGB24 frames: {name: path}."""
	raw = {name: folder / f"{name}.raw" for name in ("fractal", "cuts", "film")}
	out = ["-f", "rawvideo", "-pix_fmt", "rgb24"]
	Run.out(ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", FRACTAL, "-t", 2, "-vf", f"fps={FPS},{SCALE}", *out,
		raw["fractal"])

	sources = []
	for source in ("smptebars=size=640x448:rate=30", "color=c=0x203060:size=640x448:rate=30",
			"color=c=0xf0c020:size=120x120:rate=30", "color=c=0xc03030:size=200x90:rate=30",
			"testsrc2=size=640x448:rate=30",
			"color=c=0xd8d0b8:size=640x448:rate=30,drawgrid=w=64:h=64:t=4:c=0x605040",
			"color=c=0x108050:size=100x60:rate=30"):
		sources += ["-f", "lavfi", "-t", 0.8, "-i", source]
	Run.out(ffmpeg, "-v", "error", "-y", *sources, "-filter_complex",
		"[1][2]overlay=x='40+200*t':y=80[a];[a][3]overlay=x=300:y='40+150*t'[b];[5][6]overlay=x='500-250*t':y=200[c];"
		f"[0][b][4][c]concat=n=4:v=1,fps={FPS},{SCALE},format=rgb24", *out, raw["cuts"])

	still = folder / "still.png"
	Run.out(ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", STILL, "-frames:v", 1, still)
	Run.out(ffmpeg, "-v", "error", "-y", "-loop", 1, "-framerate", FPS, "-i", still, "-t", 2, "-vf",
		"boxblur=2:1,hue=s=0.55,eq=contrast=0.85:gamma=1.15,crop=640:448:x='n*3':y='n*1',"
		f"{SCALE},noise=alls=7:allf=t:all_seed=1234,format=rgb24", *out, raw["film"])
	return raw


def raw_input(path):
	return ["-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{WIDTH}x{HEIGHT}", "-r", FPS, "-i", path]


def encode(satvideo, raw, out, fmt, rate):
	Run.out(satvideo, "encode", raw, out, "--raw", "--format", fmt, "--rate", rate)


def measure(ffmpeg, satvideo, folder, name, clip, raw, fmt, rate):
	"""Encodes, decodes on the PC and measures: a setting's figures."""
	file = folder / f"{name}.svid"
	encode(satvideo, raw, file, fmt, rate)
	frames_raw, hashes = folder / f"{name}.rgb", folder / f"{name}.hashes"
	Run.out(satvideo, "decode", file, "--rgb", frames_raw, "--hashes", hashes)
	digest = [int(line, 16) for line in hashes.read_text().split()]
	kbps = file.stat().st_size * FPS / len(digest) / BYTES_A_KB

	original = folder / f"{name}.original.mkv"
	ours = folder / f"{name}.ours.mkv"
	for source, target in ((raw, original), (frames_raw, ours)):
		Run.out(ffmpeg, "-v", "error", "-y", *raw_input(source), "-pix_fmt", "yuv420p", "-c:v", "ffv1", target)
	cinepak = folder / f"{name}.cinepak.avi"
	cinepak_kbits = cinepak_encode(ffmpeg, original, cinepak, len(digest), FPS, kbps * BYTES_A_KB * 8 / 1000)
	info = dict(line.split(" ", 1) for line in Run.out(satvideo, "info", file).splitlines())
	frames_raw.unlink()
	return {"name": name, "clip": clip, "format": fmt, "file": file, "hashes": digest, "kb": kbps,
		"ssim": quality(ffmpeg, ours, original)[0], "cinepak": quality(ffmpeg, cinepak, original)[0],
		"cinepak_kb": cinepak_kbits * 1000 / 8 / BYTES_A_KB, "sectors": int(info["sectors_max"])}


def chunks_of(data):
	"""A video file's chunks: (first frame, frames, sound bytes, video bytes)."""
	at, sectors = 2048, struct.unpack_from(">H", data, 36)[0]
	while sectors:
		magic, first, frames, _, size, next_sectors, sound_at, sound_size, video_at, video_size = struct.unpack_from(
			">4sIHHHHIIII", data, at)
		if magic != b"SVCK" or size != sectors:
			raise RuntimeError(f"a chunk at {at} is not one")
		yield first, frames, data[at + sound_at:at + sound_at + sound_size], data[at + video_at:at + video_at + video_size]
		at += sectors * 2048
		sectors = next_sectors


def sound_check(ffmpeg, satvideo, folder):
	"""A clip with sound: its chunks' sound is whole QOA frames, all of it, never behind the pictures."""
	movie = folder / "sound.mkv"
	Run.out(ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=size=320x224:rate=15:duration=2", "-f", "lavfi",
		"-i", "sine=frequency=440:sample_rate=44100:duration=2", "-ac", 2, "-c:v", "ffv1", "-c:a", "pcm_s16le", movie)
	file = folder / "sound.svid"
	Run.out(satvideo, "encode", movie, file)
	data = file.read_bytes()
	channels, rate, samples, frames = struct.unpack_from(">HIII", data, 18)
	if (channels, rate, frames) != (2, 44100, 30):
		return [f"sound: {channels} channels at {rate} Hz, {frames} frames"]
	done = 0
	for first, count, sound, _ in chunks_of(data):
		at = 0
		while at < len(sound):
			head = sound[at:at + 8]
			if head[0] != channels or int.from_bytes(head[1:4], "big") != rate:
				return [f"sound: a QOA frame at chunk {first} is not the video's"]
			done += int.from_bytes(head[4:6], "big")
			at += int.from_bytes(head[6:8], "big")
		if at != len(sound) or done < min(samples, (first + count) * rate // FPS):
			return [f"sound: by frame {first + count} there are {done} samples"]
	return [] if done == samples else [f"sound: {done} samples of {samples}"]


def drive_check(ffmpeg, satvideo, folder):
	"""satvideo warns of a video whose picture and sound take all a 2x drive reads (#985): one that takes all of its
	rate, at 200 KB/s, and not at the default; nor at 200 without sound."""
	movie = folder / "drive.mkv"
	Run.out(ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i",
		"testsrc2=size=320x224:rate=15:duration=4,noise=alls=40:allf=t", "-f", "lavfi", "-i",
		"sine=frequency=440:sample_rate=44100:duration=4", "-ac", 2, "-c:v", "ffv1", "-c:a", "pcm_s16le", movie)
	fails = []
	for options, warns in (((), False), (("--rate", 200), True), (("--rate", 200, "--no-sound"), False)):
		r = subprocess.run([str(x) for x in (satvideo, "encode", movie, folder / "drive.svid", *options)],
			capture_output=True, text=True)
		what = "drive: " + (" ".join(map(str, options)) or "the default")
		if r.returncode:
			fails.append(f"{what}: exit {r.returncode}: {r.stderr.strip()}")
		elif ("a 2x drive reads" in r.stderr) != warns:
			fails.append(f"{what}: {'no warning' if warns else 'a warning: ' + r.stderr.strip()}")
		else:
			print(f"{what}: {r.stderr.strip() if warns else 'no warning'}")
	return fails


def main():
	parser = argparse.ArgumentParser(description="The Saturn's own video codec (issue #50).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--table", action="store_true", help="measure every rate and format on the PC, no disc")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop: for a console")
	parser.add_argument("--control", choices=["flip"], help="flip a byte of the first video on the disc: its frames "
		"must differ")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args()
	try:
		run = None if args.build_only or args.table else framecheck.resolve_run(args)
	except ValueError as e:
		print(f"video_codec: {e}")
		return 2
	if run is not None:
		print(f"emulator: {run}")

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
	satvideo = shutil.which("satvideo", path=entries["SATURN_HOST_TOOLS"])
	if ffmpeg is None or satvideo is None:
		print("video_codec: no ffmpeg on PATH, or no satvideo in the build's host tools")
		return 2

	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "video_codec"
	h = read_header(project / "video_codec_test.h", "VC")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-video-codec-"))
	failures = []
	try:
		clips_dir = base / "clips"
		(clips_dir / "CLIPS").mkdir(parents=True, exist_ok=True)
		raws = make_clips(ffmpeg, base)

		if args.table:
			settings = [(f"{clip}_{fmt}_{rate}", clip, fmt, rate) for clip in raws for fmt in FORMATS for rate in TABLE_RATES]
		else:
			settings = [(name, clip, fmt, rate) for name, clip, fmt, rate in DISC]
		figures = pieces.run("video settings", settings,
			lambda s: measure(ffmpeg, satvideo, base, s[0], s[1], raws[s[1]], s[2], s[3]), args.jobs)

		if args.table:
			print("clip     format  asked  KB/s  SSIM    Cinepak: KB/s  SSIM    largest chunk KB")
			for (_, _, _, rate), f in zip(settings, figures):
				print(f"{f['clip']:8s} {f['format']:6s} {rate:5d} {f['kb']:5.0f}  {f['ssim']:.4f}  {f['cinepak_kb']:13.0f}  "
					f"{f['cinepak']:.4f}  {f['sectors'] * 2:5d}")
			return 0

		# The same input gives the same bytes.
		again = base / "again.svid"
		name, clip, fmt, rate = DISC[0]
		encode(satvideo, raws[clip], again, fmt, rate)
		if again.read_bytes() != figures[0]["file"].read_bytes():
			failures.append(f"{name}: encoded twice, two different files")
		for f in figures[:2]:
			print(Run.out(satvideo, "fuzz", f["file"], FUZZ_ROUNDS, FUZZ_SEED).strip())
		failures += sound_check(ffmpeg, satvideo, base)
		failures += drive_check(ffmpeg, satvideo, base)

		lines = ["/* Written by video_codec.py */", "#ifndef CLIPS_H", "#define CLIPS_H", "", "#include <stdint.h>", "",
			"typedef struct { const char *name; const char *path; uint32_t frames; const uint32_t *hashes; } clip_t;", ""]
		for n, f in enumerate(figures):
			if len(f["hashes"]) > h["FRAMES_MAX"]:
				raise RuntimeError(f"{f['name']}: more frames than the record holds")
			lines.append(f"static const uint32_t _hashes_{n}[] = {{ " + ", ".join(f"0x{x:08X}UL" for x in f["hashes"]) + " };")
			shutil.copyfile(f["file"], clips_dir / "CLIPS" / f"{f['name']}.SVD")
		lines += ["", f"#define CLIPS {len(figures)}", "static const clip_t _clips[CLIPS] = {"]
		lines += [f'\t{{ "{f["name"]}", "CLIPS/{f["name"]}.SVD", {len(f["hashes"])}, _hashes_{n} }},'
			for n, f in enumerate(figures)]
		lines += ["};", "", "#endif", ""]
		(clips_dir / "clips.h").write_text("\n".join(lines), newline="\n")
		if args.control == "flip":
			path = clips_dir / "CLIPS" / f"{figures[0]['name']}.SVD"
			data = bytearray(path.read_bytes())
			data[len(data) // 2] ^= 0x10
			path.write_bytes(bytes(data))

		configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", f"-DVIDEO_CODEC_CLIPS={clips_dir.as_posix()}"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		cue = base / "build" / "video_codec.cue"
		if args.build_only:
			print(f"video_codec: {cue}")
			return 0

		words = disc_run(run, cue, base, h)
		ms = (8 << (2 * words[h["W_CLOCK_DIV"]])) * 1000.0 / CLOCK_HZ[words[h["W_CLOCK"]]]
		print("video    format  KB/s  1 SH-2: ms  longest  CPU %  2 SH-2: ms  longest  CPU % each  copy ms: CPU  DMA  "
			"RAM KB  VRAM KB  SSIM    Cinepak: KB/s  SSIM")
		for n, f in enumerate(figures):
			w = words[h["W_CLIP"] + n * h["CLIP_WORDS"]:][:h["CLIP_WORDS"]]
			flipped = args.control == "flip" and n == 0
			count = len(f["hashes"])
			same = w[h["C_OK"]] == 1 and w[h["C_WRONG"]] == 0 and list(w[h["C_HASHES"]:h["C_HASHES"] + count]) == f["hashes"]
			if flipped:
				if same:
					failures.append(f"{f['name']}: a byte flipped on the disc and the frames are still the PC's")
				else:
					print(f"ok: {f['name']} with a byte flipped on the disc: decoded {w[h['C_OK']]}, {w[h['C_FRAMES']]} frames, "
						f"{w[h['C_WRONG']]} not the PC's")
				continue
			if not same:
				failures.append(f"{f['name']}: decoded {w[h['C_OK']]}, {w[h['C_FRAMES']]} of {count} frames, "
					f"{w[h['C_WRONG']]} not the PC's from {w[h['C_FIRST_WRONG']]}")
				continue
			alone, split = (w[h[k]] * ms / count for k in ("C_ALONE", "C_SPLIT"))
			cpu, dma = (w[h[k]] * ms / count for k in ("C_COPY_CPU", "C_COPY_DMA"))
			pixel = 2 if f["format"] == "rgb555" else 1
			ram = (2 * WIDTH * HEIGHT * pixel + f["sectors"] * 2048) / BYTES_A_KB
			vram = 512 * 256 * pixel / BYTES_A_KB
			print(f"{f['name']:8s} {f['format']:6s} {f['kb']:5.0f}  {alone:10.1f}  {w[h['C_ALONE_LONGEST']] * ms:7.1f}  "
				f"{alone * FPS / 10:5.0f}  {split:10.1f}  {w[h['C_SPLIT_LONGEST']] * ms:7.1f}  {split * FPS / 10:10.0f}  "
				f"{cpu:12.1f}  {dma:3.1f}  {ram:6.0f}  {vram:7.0f}  {f['ssim']:.4f}  {f['cinepak_kb']:13.0f}  "
				f"{f['cinepak']:.4f}")
		if failures:
			print("\n".join(f"FAIL: {f}" for f in failures))
			print("video_codec: checks failed")
			return 1
		print("video_codec: passed")
		return 0
	except (RuntimeError, subprocess.CalledProcessError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
