#!/usr/bin/env python3
"""
Name:         host_names_test.py
Description:  The host tools on paths no ANSI code page writes (#1094): satasset, satdsp, satscsp, satpack, satsym and satvideo
              run under a folder named in Japanese with an 'ñ', and each gives the exit code, the messages and the files
              it gives under a plain folder. satdisc's own case is in satdisc_test.py.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

usage: host_names_test.py <folder of the built host tools>
The reference is the same run under a plain folder. Only Windows can fail it (utf8.manifest); Linux and macOS take a
path's bytes as they are. satvideo's run through ffmpeg needs ffmpeg on PATH.
"""

import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

FOLDERS = ("plain", "\u30bb\u30fc\u30d6 \u00f1 \u6e2c\u8a66")
SAMPLE_PNG = Path(__file__).resolve().parents[2] / "sdk" / "samples" / "ember_tide" / "player.png"


def inputs(d):
	shutil.copy(SAMPLE_PNG, d / "\u7d75.png")
	# A model that names its materials' file, so a path read from a file's text is opened too.
	(d / "m.obj").write_text("mtllib \u8272.mtl\nv 0 0 0\nv 10 0 0\nv 10 10 0\nv 0 10 0\nusemtl red\nf 1 2 3 4\n",
		encoding="utf-8", newline="\n")
	(d / "\u8272.mtl").write_text("newmtl red\nKd 1 0 0\n", encoding="utf-8", newline="\n")
	pcm = bytes(8820)
	(d / "s.wav").write_bytes(b"RIFF" + struct.pack("<I", 36 + len(pcm)) + b"WAVEfmt " +
		struct.pack("<IHHIIHH", 16, 1, 1, 44100, 88200, 2, 16) + b"data" + struct.pack("<I", len(pcm)) + pcm)
	(d / "p.dsp").write_text("END\n", encoding="utf-8", newline="\n")
	(d / "p.scsp").write_text("nop\n", encoding="utf-8", newline="\n")
	# Not an ELF: satsym's answer tells a file it read from one it couldn't open.
	(d / "a.elf").write_bytes(b"not an ELF " * 8)
	(d / "v.raw").write_bytes(bytes(32 * 16 * 3 * 4))


def commands(d):
	yield "satasset", "sprite16", d / "\u7d75.png", d / "p.c", d / "p.h", "p"
	yield "satasset", "mesh", d / "m.obj", d / "m.c", d / "m.h", "m"
	yield "satasset", "pcm", d / "s.wav", d / "s.c", d / "s.h", "s"
	yield "satdsp", "bin", d / "p.dsp", d / "p.bin"
	yield "satscsp", "asm", d / "p.scsp", d / "d.c", d / "d.h", "d"
	yield "satpack", "lz4", d / "\u7d75.png", d / "o.lz4"
	yield "satsym", "size", d / "a.elf"
	yield "satvideo", "encode", d / "v.raw", d / "raw.svid", "--raw", "--size", "32x16", "--no-sound"
	yield "satvideo", "info", d / "raw.svid"
	if shutil.which("ffmpeg"):
		yield "satvideo", "encode", d / "s.wav.mkv", d / "ff.svid", "--size", "32x16", "--no-sound"


def plain(data, d, folder):
	"""A run's bytes with its folder taken out, however a tool wrote it."""
	for path in (str(d), d.as_posix()):
		data = data.replace(path.encode(), b"<d>")
	return data.replace(folder.encode(), b"<folder>").replace(b"\r\n", b"\n")


def run(tools, root, folder):
	d = root / folder
	d.mkdir()
	inputs(d)
	if shutil.which("ffmpeg"):
		subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc=size=32x16:rate=15:duration=0.3", "-c:v",
			"ffv1", str(d / "s.wav.mkv")], check=True)
	results = []
	for tool, *args in commands(d):
		program = tools / (tool + (".exe" if os.name == "nt" else ""))
		res = subprocess.run([str(program), *map(str, args)], capture_output=True)
		results.append((f"{tool} {args[0]}", res.returncode, plain(res.stdout + res.stderr, d, folder)))
	files = {p.name: plain(p.read_bytes(), d, folder) for p in d.iterdir() if p.suffix != ".mkv"}
	return results, files


def main():
	if len(sys.argv) != 2:
		print(f"usage: {sys.argv[0]} <folder of the built host tools>")
		return 1
	tools = Path(sys.argv[1]).resolve()
	with tempfile.TemporaryDirectory() as tmp:
		(plain_runs, plain_files), (runs, files) = (run(tools, Path(tmp), folder) for folder in FOLDERS)
	failures = []
	for (name, code, said), (_, code_there, said_there) in zip(plain_runs, runs):
		# satsym is given what isn't an ELF, and refuses it in both folders.
		if code != (1 if name.startswith("satsym") else 0):
			failures.append(f"{name} exited {code} under {FOLDERS[0]!a}: {said[-200:]!r}")
		if (code, said) != (code_there, said_there):
			failures.append(f"{name} under {FOLDERS[1]!a} exited {code_there}, not {code}: {said_there[-200:]!r}")
	for name in sorted(set(plain_files) | set(files)):
		if plain_files.get(name) != files.get(name):
			failures.append(f"{name!a} under {FOLDERS[1]!a} {'differs' if name in files and name in plain_files else 'is missing'}")
	for f in failures:
		print(f.encode("ascii", "backslashreplace").decode())
	if failures:
		return 1
	print(f"ok: {len(runs)} runs of the host tools give the same under a folder outside the ANSI code page (#1094)"
		+ ("" if shutil.which("ffmpeg") else " (ffmpeg not installed: satvideo's run through it left out)"))
	return 0


if __name__ == "__main__":
	sys.exit(main())
