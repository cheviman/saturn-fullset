#!/usr/bin/env python3
"""
Name:         video.py
Description:  Measures a modern standard video decoder on the SH-2 (issue #50): encodes a clip as H.264 baseline at
              lower and lower settings, decodes it on the native emulator with h264bsd (Android's decoder), checks
              every frame against ffmpeg's decoder, and prints each setting's CPU, RAM and quality, with Cinepak's
              quality at the same rate beside it. --build-only leaves the disc for a console. The settings' clips
              are encoded in threads and come out in the settings' order (#612).
Version:      0.2.0
Created:      30-11-2026
Modified:     09-12-2026 (0.2.0: the clips encoded in threads, --jobs, x264 in one thread so its stream repeats, #612;
              the tree's Janus, #622)
Author:       Sebastian Toyos

Why it is built this way (issue #50): H.264 decodes to the same bits in every decoder, so ffmpeg's frames are the
reference: the disc's hash of all its frames must be theirs, and a fast decoder that is wrong fails. The time is the
decoder's alone: showing a frame would add its colour conversion and its copy. Each clip is one I frame and then P
frames, so the start with the first frame is timed apart from the rest. The quality is ffmpeg's SSIM and PSNR against
the original scaled to that size.

Cinepak is the issue's yardstick for quality, what the games of the time had at the same rate from the drive, never
a supported format: it is encoded and measured here, and no disc decodes it. ffmpeg's Cinepak encoder doesn't hold
the rate it is asked for, so its quality setting is searched for the best one that doesn't go over the H.264 clip's
rate; where even its lowest is over it, the rate shown says so.

The control: --control flip flips a byte in the middle of the first clip, on the disc only: its hash must not be
ffmpeg's, or its decoder must refuse it.

    py sdk/tests/video.py <repository's build of the sdk> [--third-party FOLDER] [--fetch] [--movie FILE]
        [--start SECONDS] [--seconds N] [--build-only] [--control flip] [--keep FOLDER] [--jobs N]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

It needs ffmpeg on PATH, with libx264. --fetch clones h264bsd at the commit below into the third-party folder
(default: build/third-party/video). Without --movie the clip is made by ffmpeg: a fractal being zoomed into, so the
whole picture moves in every frame.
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
import pieces
from audio_codecs import BYTES_A_KB, Run, disc_run, fetch, read_header, third_party_check
from frt_perf import CLOCK_HZ, read_cache

# Android's baseline decoder (Apache 2.0), apart from Android.
THIRD_PARTY = [("h264bsd", "https://github.com/oneam/h264bsd.git", "42bcb5d753ad86d84903354bf3c68423c28adb7b")]

# The settings: name, width and height (whole macroblocks, 16 pixels), frames a second, kbps, and x264's tuning.
# "fastdecode" is x264's own: no deblocking and no weighted prediction, the two costliest parts of the decoder that a
# baseline stream can leave out. 300 KB/s from the drive less 32 KB/s of sound leaves 2,100 kbps for the video.
SETTINGS = [
	("B320", 320, 224, 15, 800, []),
	("F320", 320, 224, 15, 800, ["-tune", "fastdecode"]),
	("F176", 176, 128, 15, 300, ["-tune", "fastdecode"]),
	("F160", 160, 112, 10, 150, ["-tune", "fastdecode"]),
	("F096", 96, 64, 10, 60, ["-tune", "fastdecode"]),
]
SECONDS = 2
# The clip made here, at a size and rate above every setting's.
MADE = "mandelbrot=size=640x448:rate=30:start_scale=0.2:end_scale=0.002:end_pts=120"


# x264's threads: one, so that its stream is the same on every run (main(), #612).
X264_THREADS = 1

# ffmpeg's Cinepak quality setting (-q:v, lower is better), from the best to the one that gave its least rate here.
CINEPAK_Q_BEST = 1
CINEPAK_Q_WORST = 1024


def cinepak_encode(ffmpeg, original, path, frames, rate, kbps):
	"""The Cinepak file of the best quality that isn't over kbps. Returns its rate in kbps."""
	def encode(q):
		Run.out(ffmpeg, "-v", "error", "-y", "-i", original, "-c:v", "cinepak", "-q:v", q, path)
		return path.stat().st_size * 8 * rate / frames / 1000

	low, high = CINEPAK_Q_BEST, CINEPAK_Q_WORST
	while low < high:
		middle = (low + high) // 2
		if encode(middle) > kbps:
			low = middle + 1
		else:
			high = middle
	return encode(low)


def ffmpeg_frames(ffmpeg, path, h):
	"""(frames' count, hash) of a clip's frames as ffmpeg decodes them."""
	data = subprocess.run([ffmpeg, "-v", "error", "-i", str(path), "-f", "rawvideo", "-pix_fmt", "yuv420p", "-"],
		capture_output=True, check=True).stdout
	digest = h["FNV_OFFSET"]
	prime = h["FNV_PRIME"]
	for b in data:
		digest = ((digest ^ b) * prime) & 0xFFFFFFFF
	return len(data), digest


def quality(ffmpeg, path, original):
	"""(SSIM, PSNR dB) of a clip against the original scaled to its size and rate."""
	figures = []
	for name, pattern in (("ssim", r"All:([\d.]+)"), ("psnr", r"average:([\d.]+|inf)")):
		r = subprocess.run([ffmpeg, "-i", str(path), "-i", str(original), "-lavfi", f"[0:v][1:v]{name}", "-f", "null", "-"],
			capture_output=True, text=True)
		match = re.search(pattern, r.stderr)
		if r.returncode or match is None:
			raise RuntimeError(f"ffmpeg's {name} of {path}: {r.stderr[-800:]}")
		figures.append(float(match.group(1)))
	return figures


def main():
	parser = argparse.ArgumentParser(description="A modern video decoder on the SH-2 (issue #50).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--third-party", metavar="FOLDER", help="h264bsd's checkout is in it (default: build/third-party/video)")
	parser.add_argument("--fetch", action="store_true", help="clone h264bsd first")
	parser.add_argument("--movie", metavar="FILE", help="measure this one, any file ffmpeg reads (default: one made here)")
	parser.add_argument("--start", type=float, default=0, help="where in the movie to start, in seconds")
	parser.add_argument("--seconds", type=float, default=SECONDS, help=f"the clip's length (default {SECONDS})")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop: for a console")
	parser.add_argument("--control", choices=["flip"], help="flip a byte of the first clip on the disc: its frames must differ")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args()
	try:
		run = None if args.build_only else framecheck.resolve_run(args)
	except ValueError as e:
		print(f"video: {e}")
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
	if ffmpeg is None:
		print("video: no ffmpeg on PATH")
		return 2

	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "video"
	h = read_header(project / "video_test.h", "VIDEO")
	third_party = Path(args.third_party).resolve() if args.third_party else sdk.parent / "build" / "third-party" / "video"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-video-"))
	failures = []
	try:
		if args.fetch:
			fetch(third_party, THIRD_PARTY)
		third_party_check(third_party, THIRD_PARTY)

		clips_dir = base / "clips"
		(clips_dir / "CLIPS").mkdir(parents=True, exist_ok=True)
		source = (["-ss", args.start, "-i", args.movie] if args.movie else ["-f", "lavfi", "-i", MADE]) + ["-t", args.seconds]

		# A setting is a piece (#612): its files are named by it, and ffmpeg's output for the same input and options
		# doesn't depend on what else runs (x264's threads are as many as the machine's cores, not as the load).
		def encode_setting(setting):
			name, width, height, rate, kbps, tuning = setting
			original = base / f"{name}.original.mkv"
			encoded = clips_dir / "CLIPS" / f"{name}.264"
			cinepak = base / f"{name}.cinepak.avi"
			# The original at the setting's size and rate, lossless: what every figure is against.
			Run.out(ffmpeg, "-v", "error", "-y", *source, "-an", "-vf", f"fps={rate},scale={width}:{height}:flags=lanczos",
				"-pix_fmt", "yuv420p", "-c:v", "ffv1", original)
			# One I frame, no B frames, one reference frame: what baseline has and what takes the least memory.
			# x264 in one thread (X264_THREADS): with its own threads and the rate limits its stream differed from one
			# run to the next, the frames too, alone or beside other encodes (measured 09-12-2026, ffmpeg 8.0.1: two
			# runs in series, two different streams; with one thread, six runs, two in series and four at once, the
			# same bytes). The settings are encoded at once in threads instead (#612).
			Run.out(ffmpeg, "-v", "error", "-y", "-i", original, "-c:v", "libx264", "-threads", X264_THREADS,
				"-profile:v", "baseline", "-preset", "veryslow", *tuning, "-refs", "1", "-g", "9999", "-b:v", f"{kbps}k",
				"-maxrate", f"{kbps * 2}k", "-bufsize", f"{kbps * 2}k", "-f", "h264", encoded)
			size, digest = ffmpeg_frames(ffmpeg, encoded, h)
			frames = size // (width * height * 3 // 2)
			encoded_kbps = encoded.stat().st_size * 8 * rate / frames / 1000
			cinepak_kbps = cinepak_encode(ffmpeg, original, cinepak, frames, rate, encoded_kbps)
			return {"name": name, "rate": rate, "width": width, "height": height, "frames": frames, "hash": digest,
				"kbps": encoded_kbps, "quality": quality(ffmpeg, encoded, original),
				"cinepak": quality(ffmpeg, cinepak, original), "cinepak_kbps": cinepak_kbps}

		clips = pieces.run("video clips", SETTINGS, encode_setting, args.jobs)

		lines = ["/* Written by video.py */", "#ifndef CLIPS_H", "#define CLIPS_H", "", "#include <stdint.h>", "",
			"typedef struct { const char *name; const char *path; uint32_t rate; uint32_t hash; } clip_t;", "",
			f"#define CLIPS {len(clips)}", "static const clip_t _clips[CLIPS] = {"]
		lines += [f'\t{{ "{c["name"]}", "CLIPS/{c["name"]}.264", {c["rate"]}, 0x{c["hash"]:08X}UL }},' for c in clips]
		lines += ["};", "", "#endif", ""]
		(clips_dir / "clips.h").write_text("\n".join(lines), newline="\n")
		if args.control == "flip":
			path = clips_dir / "CLIPS" / f"{clips[0]['name']}.264"
			data = bytearray(path.read_bytes())
			data[len(data) // 2] ^= 0x10
			path.write_bytes(bytes(data))

		configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
			f"-DVIDEO_CLIPS={clips_dir.as_posix()}", f"-DVIDEO_H264BSD={(third_party / 'h264bsd').as_posix()}"]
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
		cue = base / "build" / "video.cue"
		if args.build_only:
			print(f"video: {cue}")
			return 0

		words = disc_run(run, cue, base, h)
		ms = (8 << (2 * words[h["W_CLOCK_DIV"]])) * 1000.0 / CLOCK_HZ[words[h["W_CLOCK"]]]
		print(f"the clip: {Path(args.movie).name if args.movie else 'made here'}, {args.seconds} s; every frame after the first")
		print("clip   size     fps  kbps  frame ms  longest ms  CPU %   start ms  heap KB  stack KB  SSIM    PSNR dB  "
			"Cinepak: kbps  SSIM    PSNR dB")
		for n, clip in enumerate(clips):
			w = words[h["W_CLIP"] + n * h["CLIP_WORDS"]:][:h["CLIP_WORDS"]]
			flipped = args.control == "flip" and n == 0
			same = w[h["C_OK"]] == 1 and w[h["C_HASH"]] == clip["hash"] and w[h["C_FRAMES"]] == clip["frames"] and (
				w[h["C_WIDTH"]], w[h["C_HEIGHT"]]) == (clip["width"], clip["height"])
			if same == flipped:
				failures.append(f"{clip['name']}: decoded {w[h['C_OK']]}, {w[h['C_WIDTH']]}x{w[h['C_HEIGHT']]}, "
					f"{w[h['C_FRAMES']]} frames, hash {w[h['C_HASH']]:08X}; ffmpeg's {clip['width']}x{clip['height']}, "
					f"{clip['frames']} and {clip['hash']:08X}" + (", with a byte flipped on the disc" if flipped else ""))
				continue
			if flipped:
				print(f"ok: {clip['name']} with a byte flipped on the disc doesn't give ffmpeg's frames")
				continue
			frame = w[h["C_DECODE"]] * ms / (w[h["C_FRAMES"]] - 1)
			print(f"{clip['name']}  {clip['width']:3d}x{clip['height']:3d}  {clip['rate']:2d}  {clip['kbps']:5.0f}  "
				f"{frame:8.1f}  {w[h['C_LONGEST']] * ms:10.1f}  {frame * clip['rate'] / 10:5.0f}%  "
				f"{w[h['C_START']] * ms:8.1f}  {w[h['C_HEAP']] / BYTES_A_KB:7.1f}  {w[h['C_STACK']] / BYTES_A_KB:8.1f}  "
				f"{clip['quality'][0]:.4f}  {clip['quality'][1]:6.2f}  {clip['cinepak_kbps']:13.0f}  "
				f"{clip['cinepak'][0]:.4f}  {clip['cinepak'][1]:6.2f}")
		if failures:
			print("\n".join(f"FAIL: {f}" for f in failures))
			print("video: checks failed")
			return 1
		print("video: passed")
		return 0
	except (RuntimeError, subprocess.CalledProcessError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
