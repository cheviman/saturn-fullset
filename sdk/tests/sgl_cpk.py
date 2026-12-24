#!/usr/bin/env python3
"""
Name:         sgl_cpk.py
Description:  SGL's Cinepak movies on libsgl give what spec/sgl/records/cpk.txt says, on movies made again (#936)
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_cpk.py <build> [--keep FOLDER] [--cc gcc] [--no-controls] [--emulator native|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR]

It needs ffmpeg on PATH, with its cinepak encoder and its film_cpk muxer: 8.0.1 is the record's, and the movies' SHA-256
are checked against the record's, so another version that encodes differently says so instead of failing in the pictures.

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_cpk, a project outside sdk/, in a
temporary folder (or --keep's). The record is the reference, printed by Sega's CPK on the native: each part of main.c
makes one of its six programs' calls and prints its lines. A line must be equal but for:

- the V-blank a play starts at (its state 4, or its first picture where the state is 4 already), which is when the disc's
  first sectors have come and, with sound, the driver's buffer is filled: up to START later than the record's, whose
  emulator read the disc with no wait. From there on, a picture's and a state's V-blank is within VBLANKS
  (VBLANKS_SOUND in the movie with sound);
- the record's "slot" lines, the words of SGL's sound driver: ours has its own, and what is looked at is the pan and the
  attenuation the two calls give (SLOTS);
- ten frames after a second CPK_Start SGL's movie was still at state 3; ours starts again as the first time, and may be
  at 4 (//? why SGL's waits, and whether it plays then, isn't measured: cinepak.md, CPK_Start);
- THREE.CPK's pictures from the third on: SGL draws them with another strip's codebooks (cinepak.md, CPK_Task), and ours
  leaves them undecoded, as its work area has room for two strips;
- ODD.CPK, where the record stops at SGL's address error: it is NOSND.CPK with odd chunks, so its pictures must be
  NOSND.CPK's.

The controls are the same parts without one function each, whose lines must differ.

Before the discs, codec/cinepak.h's decoder on the PC (--cc) against ffmpeg's: the same red and blue in every pixel, and
a green that is ffmpeg's or one less (codec/cinepak.h: ours rounds as the record's pictures do).
"""

import argparse
import hashlib
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

ROOT = Path(__file__).resolve().parents[2]
RECORD = ROOT / "spec" / "sgl" / "records" / "cpk.txt"

# The record's movies: ffmpeg's options and whether their chunks are padded to 4 bytes.
VIDEO = ("-f", "lavfi", "-i", "testsrc2=size=160x112:rate=15:duration=2")
SOUND = ("-f", "lavfi", "-i", "sine=frequency=440:sample_rate=22050:duration=2")
CODEC = ("-threads", "1", "-c:v", "cinepak")
TWO = ("-min_strips", "2", "-max_strips", "2")
MOVIES = {
	"NOSND.CPK": ((*VIDEO, *CODEC, *TWO), True),
	"SND.CPK": ((*VIDEO, *SOUND, *CODEC, *TWO, "-c:a", "pcm_s16be_planar", "-ac", "1"), True),
	"ONE.CPK": ((*VIDEO, *CODEC, "-min_strips", "1", "-max_strips", "1", "-g", "8"), True),
	"THREE.CPK": ((*VIDEO, *CODEC), True),
	"ODD.CPK": ((*VIDEO, *CODEC, *TWO), False),
}
WIDTH, HEIGHT, PICTURES = 160, 112, 30
STRIPS_MAX = 3

# The record's sections, by the start of their first line, and the part of main.c that makes each.
SECTIONS = ("[15 bits]", "[lines of 512 bytes", "[a movie with sound", "[speeds, ", "[ring sizes;", "[one strip;")
SOUND_PART = 3
START = 30
VBLANKS = 2
VBLANKS_SOUND = 4
# What ours prints for the record's two "slot" lines: SGL's DISDL 7 and 3 are 0 and -24 dB, 64 steps of TL.
SLOTS = ("slot 0: pan 0, attenuation 0", "slot 0: pan 5, attenuation 64")
AGAIN = "10 frames later: state -> 3"
AGAIN_OURS = ("10 frames later: state -> 4",)
CONTROLS = {"CPK_VblIn": 1, "CPK_CompleteDisp": 1, "CPK_SetColor": 2, "CPK_Stop": 2, "CPK_Pause": 3, "CPK_SetVolume": 3,
	"CPK_SetPan": 3, "CPK_SetSpeed": 4}

FRAMES = 6000
DISCS_AT_ONCE = 4
TIMED = re.compile(r"^( (?:state|frame) \d+ at )(\d+)(.*)$")
ANCHOR = re.compile(r"^ (?:state 4|frame 0) at ")

# The PC's program: every picture of a movie at 4 bytes a pixel (80 BB GG RR), one after another.
HOST = r"""
#include <stdio.h>
#include <stdlib.h>
#include "cinepak.h"
static uint32_t be(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
int main(int count, char **args)
{
	static uint8_t file[1 << 20];
	static uint32_t codebooks[CODEC_CINEPAK_MEMORY_SIZE(3, CODEC_CINEPAK_RGB888) / 4], pixels[160 * 112];
	codec_cinepak_t decoder;
	FILE *in = fopen(args[1], "rb"), *out = fopen(args[2], "wb");
	(void)count;
	if (in == NULL || out == NULL || fread(file, 1, sizeof(file), in) == 0) return 2;
	codec_cinepak_init(&decoder, codebooks, 3, CODEC_CINEPAK_RGB888);
	for (uint32_t i = 0; i < be(&file[60]); i++) {
		const uint8_t *entry = &file[64 + (16 * i)];
		if (be(&entry[8]) == 0xFFFFFFFFu) continue;
		if (!codec_cinepak_decode(&decoder, &file[be(&file[4]) + be(entry)], be(&entry[4]), pixels, 640, 160, 112)) return 3;
		fwrite(pixels, 4, 160 * 112, out);
	}
	return fclose(out) != 0;
}
"""


def padded_picture(picture):
	"""The picture with zeros after each chunk's data, so that its size is a multiple of 4."""
	at, strips = 12, b""
	for _ in range(struct.unpack_from(">H", picture, 8)[0]):
		size = struct.unpack_from(">H", picture, at + 2)[0]
		strip, place, body = picture[at:at + size], 12, b""
		while place < size:
			chunk = struct.unpack_from(">H", strip, place + 2)[0]
			data = strip[place + 4:place + chunk]
			data += b"\0" * (-len(data) % 4)
			body += strip[place:place + 2] + struct.pack(">H", len(data) + 4) + data
			place += chunk
		strips += strip[:2] + struct.pack(">H", len(body) + 12) + strip[4:12] + body
		at += size
	return picture[:1] + (12 + len(strips)).to_bytes(3, "big") + picture[4:12] + strips


def padded(movie):
	"""The FILM file with every picture padded, and its table's places and sizes."""
	base, count = struct.unpack_from(">I", movie, 4)[0], struct.unpack_from(">I", movie, 60)[0]
	header, data = bytearray(movie[:base]), b""
	for i in range(count):
		offset, size, time = struct.unpack_from(">III", movie, 64 + 16 * i)
		piece = movie[base + offset:base + offset + size]
		if time != 0xFFFFFFFF:
			piece = padded_picture(piece)
		struct.pack_into(">II", header, 64 + 16 * i, len(data), len(piece))
		data += piece
	return bytes(header) + data


def make_movies(folder, plain, record):
	"""The record's movies in folder, and in plain those ffmpeg can read back: it takes a padded picture, whose size is
	its sample's whole, for one without FILM's 2 more bytes of header, and refuses it. Raises ProjectError when one isn't
	the record's, byte by byte."""
	ffmpeg = shutil.which("ffmpeg")
	if ffmpeg is None:
		raise sci_project.ProjectError("FAIL: ffmpeg isn't on PATH, and the movies are made with it")
	folder.mkdir(parents=True, exist_ok=True)
	plain.mkdir(parents=True, exist_ok=True)
	for name, (options, pad) in MOVIES.items():
		subprocess.run([ffmpeg, "-v", "error", "-y", *options, "-f", "film_cpk", str(plain / name)], check=True)
		movie = (plain / name).read_bytes()
		movie = padded(movie) if pad else movie
		(folder / name).write_bytes(movie)
		if f"{name}  {hashlib.sha256(movie).hexdigest()}" not in re.sub(r" +", "  ", record):
			raise sci_project.ProjectError(f"FAIL: {name} isn't the record's, byte by byte: this ffmpeg encodes differently")


def host_check(cc, folder, files):
	"""Our decoder's pictures on the PC against ffmpeg's: (ok, line) for each movie."""
	source, program = folder / "host.c", folder / "host.exe"
	source.write_text(HOST, encoding="utf-8", newline="\n")
	codec = ROOT / "sdk" / "janus" / "libcodec"
	subprocess.run([cc, "-O2", "-Wall", "-Werror", f"-I{codec}", str(source), str(codec / "cinepak.c"), "-o", str(program)],
		check=True)
	found = []
	for name in ("ONE.CPK", "THREE.CPK", "ODD.CPK"):
		out = folder / "ours.bin"
		r = subprocess.run([str(program), str(files / name), str(out)])
		if r.returncode != 0:
			found.append((False, f"{name} on the PC: a picture wasn't decoded"))
			continue
		ours = out.read_bytes()
		theirs = subprocess.run([shutil.which("ffmpeg"), "-v", "error", "-i", str(files / name), "-f", "rawvideo", "-pix_fmt",
			"rgb24", "-fps_mode", "passthrough", "-"], check=True, capture_output=True).stdout
		if len(theirs) != WIDTH * HEIGHT * PICTURES * 3:
			found.append((False, f"{name} on the PC: {len(theirs)} bytes of pictures from ffmpeg"))
			continue
		pixels = [struct.unpack("<I", ours[i:i + 4])[0] for i in range(0, len(ours), 4)]
		green = other = 0
		for i, pixel in enumerate(pixels):
			r_, g_, b_ = theirs[3 * i:3 * i + 3]
			less = g_ - ((pixel >> 8) & 0xFF)
			green += less == 1
			other += (pixel & 0xFF) != r_ or ((pixel >> 16) & 0xFF) != b_ or less not in (0, 1)
		ok = 3 * len(pixels) == len(theirs) and green != 0 and other == 0
		found.append((ok, f"{name} on the PC: {len(pixels)} pixels, {green} with ffmpeg's green less one, {other} different"))
	return found


def expected(record):
	"""{part: the record's lines}, with ODD.CPK's play as NOSND.CPK's and ours for the slot's lines."""
	lines = [line for line in record.splitlines() if not line.startswith("#")]
	starts = [next(i for i, line in enumerate(lines) if line.startswith(title)) for title in SECTIONS]
	parts = {k + 1: lines[start + 1:end] for k, (start, end) in enumerate(zip(starts, [*starts[1:], len(lines)]))}
	slots = iter(SLOTS)
	parts[SOUND_PART] = [next(slots) if line.startswith("  slot 0:") else line for line in parts[SOUND_PART]]

	first = parts[1]
	whole = first[first.index("state after CPK_Start -> 2") + 1:first.index("time at the end -> 30") + 1]
	strips = parts[6]
	odd = strips.index("ODD.CPK created")
	parts[6] = strips[:strips.index(" state 3 at 0", odd)] + whole
	third = strips.index("THREE.CPK created")
	for i in range(third, odd):
		m = re.match(r"^ frame (\d+) at ", parts[6][i])
		if m and int(m.group(1)) >= 2:
			parts[6][i] = re.sub(r"crc=\w+", "crc=*", parts[6][i])
	return parts


def differences(part, want, got):
	"""The pairs of lines that differ, as (the record's, ours)."""
	most = VBLANKS_SOUND if part == SOUND_PART else VBLANKS
	wrong = []
	start = (0, 0)
	for k in range(max(len(want), len(got))):
		w = want[k] if k < len(want) else "(none)"
		g = got[k] if k < len(got) else "(none)"
		if w.endswith("crc=*"):
			w, g = w[:-1], re.sub(r"crc=\w+", "crc=", g)
		a, b = TIMED.match(w), TIMED.match(g)
		if a and b:
			at = (int(a.group(2)), int(b.group(2)))
			far = abs((at[0] - start[0]) - (at[1] - start[1])) > most
			if ANCHOR.match(w) and at[0] <= 3 and (far or start == (0, 0)):
				# The play's start, or its first picture where the drive's wait is after the state: a pause's end with sound.
				start = at
				far = not -most <= at[1] - at[0] <= START
			if (a.group(1), a.group(3)) != (b.group(1), b.group(3)) or far:
				wrong.append((w, g))
		else:
			start = (0, 0)
			if w != g and not (w == AGAIN and g in AGAIN_OURS):
				wrong.append((w, g))
	return wrong


def main():
	parser = argparse.ArgumentParser(description="libsgl's Cinepak movies against spec/'s record (#936).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	parser.add_argument("--cc", default="gcc", help="the PC's C compiler")
	parser.add_argument("--no-controls", action="store_true", help="the six parts alone")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_cpk: {e}")
		return 2

	discs = {f"sgl_cpk_{part}": (part, "none") for part in range(1, len(SECTIONS) + 1)}
	if not args.no_controls:
		discs.update({f"sgl_cpk_no_{name[4:].lower()}": (part, name) for name, part in CONTROLS.items()})
	record = RECORD.read_text(encoding="utf-8")
	want = expected(record)
	base = None
	failed = 0
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-cpk-")
		files = base / "files"
		make_movies(files, base / "plain", record)
		for ok, line in host_check(args.cc, base, base / "plain"):
			failed += not ok
			print(f"{'ok  ' if ok else 'FAIL'} {line}", flush=True)
		listed = ";".join(f"{disc}={part}={control}" for disc, (part, control) in discs.items())
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_cpk", base,
			[f"-DSGL_CPK_DISCS={listed}", f"-DSGL_CPK_FILES={files.as_posix()}"])
		with ThreadPoolExecutor(max_workers=DISCS_AT_ONCE) as pool:
			printed = dict(zip(discs, pool.map(
				lambda disc: sci_project.run_disc(run, base, disc, FRAMES, until="end"), discs)))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	except subprocess.CalledProcessError as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	for disc, (part, control) in discs.items():
		lines = printed[disc]
		got = lines[lines.index("start") + 1:] if "start" in lines else []
		ended = "end" in got
		if ended:
			got = got[:got.index("end")]
		wrong = differences(part, want[part], got)
		equal = ended and not wrong
		if control == "none":
			failed += not equal
			print(f"{'ok  ' if equal else 'FAIL'} {disc}, {SECTIONS[part - 1]}: "
				f"{len(want[part]) - len(wrong)} of {len(want[part])} lines")
			if not equal:
				print(f"     {len(got)} lines printed, {'' if ended else 'no '}end")
				for w, g in wrong[:12]:
					print(f"     the record: {w}\n     libsgl:     {g}")
		else:
			failed += equal
			print(f"{'FAIL' if equal else 'ok  '} {disc}: without {control} "
				f"{'the lines are the same' if equal else f'{len(wrong)} lines differ' + ('' if ended else ', no end')}")
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
