#!/usr/bin/env python3
# Name:         framecheck.py
# Description:  Checks a frame against expected.json, the same way on every emulator (#154): the whole frame against
#               a reference PNG (its pixels of alpha 0 left undecided, #120) and/or named regions, in 5 bits a
#               channel. The emulator only runs the disc and writes the frame, the dump and the input steps; the
#               check is here once, so htmlsaturn's frame.mjs and the native chevoz_headless are judged alike.
#               Every run starts with no frame and no dump from an earlier one (#405).
# Version:      0.1.4
# Created:      22-11-2026
# Modified:     10-12-2026 (0.1.4: the PNG reader loaded once under a lock, whole before any thread sees it, #612),
#               06-12-2026
# Author:       Sebastian Toyos

import argparse
import configparser
import importlib.util
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import threading
import zlib
from pathlib import Path

import chipcheck

# The PNG reader is the asset sample's (sdk/samples/asset/make_expected.py), as emu/tests/compare/frame_png.py's:
# one reader of the format, so the frames, the reference PNGs and the sample's picture are read alike.
# Loaded once, under a lock, and published only once it has run: the slow checks call read_rgba from threads (#612),
# and a module published before its code ran had no read_png yet for the thread that came second (modes.py on Linux,
# the join of round s484c).
_make_expected_module = None
_make_expected_lock = threading.Lock()

def _get_make_expected():
	global _make_expected_module
	with _make_expected_lock:
		if _make_expected_module is None:
			path = Path(__file__).resolve().parent.parent / "samples" / "asset" / "make_expected.py"
			spec = importlib.util.spec_from_file_location("make_expected", path)
			module = importlib.util.module_from_spec(spec)
			spec.loader.exec_module(module)
			_make_expected_module = module
	return _make_expected_module

def read_rgba(path):
	"""
	Reads a PNG as (w, h, rgba), rgba a bytes object of w*h*4, RGBA row after row.
	Uses the reader from sdk/samples/asset/make_expected.py, which returns rows of 3 or 4 values;
	3-value rows (colour type 2) get alpha 255, as frame.mjs's readPng does.
	"""
	mod = _get_make_expected()
	w, h, rows = mod.read_png(path)
	rgba = bytearray(w * h * 4)
	for y in range(h):
		row = rows[y]
		for x in range(w):
			p = row[x]
			i = (y * w + x) * 4
			rgba[i] = p[0]
			rgba[i + 1] = p[1]
			rgba[i + 2] = p[2]
			rgba[i + 3] = p[3] if len(p) > 3 else 255
	return w, h, bytes(rgba)

def write_rgba_png(path, w, h, rgba):
	"""
	Writes an 8-bit RGBA PNG (colour type 6), each row led by filter byte 0, IDAT = zlib.compress of
	the raw rows, chunks built with chipcheck._chunk, as chipcheck.write_png does.
	"""
	ihdr = w.to_bytes(4, "big") + h.to_bytes(4, "big") + bytes([8, 6, 0, 0, 0])
	raw = bytearray()
	for y in range(h):
		raw.append(0)
		start = y * w * 4
		raw.extend(rgba[start:start + w * 4])
	idat = zlib.compress(bytes(raw))
	data = b"\x89PNG\r\n\x1a\n"
	data += chipcheck._chunk(b"IHDR", ihdr)
	data += chipcheck._chunk(b"IDAT", idat)
	data += chipcheck._chunk(b"IEND", b"")
	with open(path, "wb") as f:
		f.write(data)

def scale_rgba(w, h, rgba, n):
	"""
	Every pixel repeated n times across and n times down (frame.mjs's --scale).
	"""
	sw, sh = w * n, h * n
	out = bytearray(sw * sh * 4)
	for y in range(h):
		for x in range(w):
			src = (y * w + x) * 4
			sr, sg, sb, sa = rgba[src], rgba[src + 1], rgba[src + 2], rgba[src + 3]
			for dy in range(n):
				for dx in range(n):
					dst = ((y * n + dy) * sw + (x * n + dx)) * 4
					out[dst] = sr
					out[dst + 1] = sg
					out[dst + 2] = sb
					out[dst + 3] = sa
	return bytes(out)

def load_expected(expected_path):
	"""
	Validates expected.json and returns (expected, regions, ref).
	ref is None without "png"; with it, ref = (rw, rh, rgba, png_path).
	"""
	with open(expected_path, "r", encoding="utf-8") as f:
		expected = json.load(f)

	if not (isinstance(expected.get("frames"), (int, float)) and not isinstance(expected.get("frames"), bool) and float(expected["frames"]).is_integer()) or expected["frames"] < 1:
		raise ValueError(expected_path + ": 'frames' must be a positive integer")

	has_png = "png" in expected
	if not has_png and (not isinstance(expected.get("regions"), list) or len(expected["regions"]) == 0):
		raise ValueError(expected_path + ": 'regions' must be a non-empty list")

	regions = expected["regions"] if isinstance(expected.get("regions"), list) else []
	for r in regions:
		if not r.get("name"):
			raise ValueError(expected_path + ": region missing 'name'")
		has_rgb = "rgb555" in r
		has_allowed = "allowed" in r
		if has_rgb == has_allowed:
			raise ValueError(expected_path + ": region '" + r["name"] + "' must have either 'rgb555' or 'allowed'")
		if has_allowed:
			if not isinstance(r["allowed"], list) or len(r["allowed"]) == 0:
				raise ValueError(expected_path + ": region '" + r["name"] + "' 'allowed' must be a non-empty list")
			for c in r["allowed"]:
				if not isinstance(c, list) or len(c) != 3:
					raise ValueError(expected_path + ": region '" + r["name"] + "' 'allowed' entries must be [r,g,b]")
			if "atLeast" in r:
				al = r["atLeast"]
				if not al or not isinstance(al.get("rgb555"), list) or len(al["rgb555"]) != 3:
					raise ValueError(expected_path + ": region '" + r["name"] + "' 'atLeast.rgb555' must be [r,g,b]")
				if not (isinstance(al.get("count"), (int, float)) and not isinstance(al.get("count"), bool) and float(al["count"]).is_integer()) or al["count"] < 0:
					raise ValueError(expected_path + ": region '" + r["name"] + "' 'atLeast.count' must be a non-negative integer")

	ref = None
	if has_png:
		if not isinstance(expected["png"], str) or len(expected["png"]) == 0:
			raise ValueError(expected_path + ": 'png' must be a path")
		png_path = os.path.normpath(os.path.join(os.path.dirname(expected_path), expected["png"]))
		rw, rh, rgba = read_rgba(png_path)
		ref = (rw, rh, rgba, png_path)

	return expected, regions, ref

def check_input(input_path, frames):
	"""
	Validates the input steps file and returns the list of steps.
	"""
	with open(input_path, "r", encoding="utf-8") as f:
		steps = json.load(f)

	if not isinstance(steps, list) or len(steps) == 0:
		raise ValueError(input_path + ": must be a non-empty list")
	for i, s in enumerate(steps):
		if not isinstance(s, dict):
			s = {}   # frame.mjs reads s.frame of a non-object as undefined: the same message
		if not (isinstance(s.get("frame"), (int, float)) and not isinstance(s.get("frame"), bool) and float(s["frame"]).is_integer()) or s["frame"] < 0 or s["frame"] >= frames:
			raise ValueError(input_path + ": step " + str(i) + " 'frame' must be an integer between 0 and " + str(frames - 1))
		if not s.get("set") or not isinstance(s["set"], dict) or isinstance(s["set"], list) or len(s["set"]) == 0:
			raise ValueError(input_path + ": step " + str(i) + " 'set' must be a non-empty object")
	return steps

def check_frame(w, h, rgba, regions, ref):
	"""
	Compares the frame against the reference PNG and the named regions, in 5 bits per channel.
	Returns (all_ok, lines).
	"""
	all_ok = True
	lines = []

	if ref is not None:
		rw, rh, ref_rgba, expected_png_path = ref
		if rw != w or rh != h:
			lines.append("FAIL frame: " + expected_png_path + " is " + str(rw) + "x" + str(rh) + ", the frame is " + str(w) + "x" + str(h))
			all_ok = False
		else:
			diff = 0
			decided = 0
			first = []
			for y in range(h):
				for x in range(w):
					i = (y * w + x) * 4
					if ref_rgba[i + 3] == 0:
						continue
					decided += 1
					got = [rgba[i] >> 3, rgba[i + 1] >> 3, rgba[i + 2] >> 3]
					want = [ref_rgba[i] >> 3, ref_rgba[i + 1] >> 3, ref_rgba[i + 2] >> 3]
					if got[0] != want[0] or got[1] != want[1] or got[2] != want[2]:
						if len(first) < 8:
							first.append("     (" + str(x) + "," + str(y) + ") = [" + ",".join(str(v) for v in got) + "], expected [" + ",".join(str(v) for v in want) + "]")
						diff += 1
			undecided = ", " + str(w * h - decided) + " undecided" if decided < w * h else ""
			if diff == 0:
				lines.append("ok   frame (" + expected_png_path + undecided + ")")
			else:
				lines.append("FAIL frame: " + str(diff) + " of " + str(decided) + " pixels differ from " + expected_png_path + undecided)
				lines.extend(first)
				all_ok = False

	for r in regions:
		if r["x"] < 0 or r["y"] < 0 or r["x"] + r["w"] > w or r["y"] + r["h"] > h:
			lines.append("FAIL " + r["name"] + ": region " + str(r["x"]) + "," + str(r["y"]) + " " + str(r["w"]) + "x" + str(r["h"]) + " outside the " + str(w) + "x" + str(h) + " frame")
			all_ok = False
			continue
		if "rgb555" in r:
			diff = 0
			first = None
			for y in range(r["y"], r["y"] + r["h"]):
				for x in range(r["x"], r["x"] + r["w"]):
					i = (y * w + x) * 4
					got = [rgba[i] >> 3, rgba[i + 1] >> 3, rgba[i + 2] >> 3]
					if got[0] != r["rgb555"][0] or got[1] != r["rgb555"][1] or got[2] != r["rgb555"][2]:
						if first is None:
							first = {"x": x, "y": y, "got": got}
						diff += 1
			if diff == 0:
				lines.append("ok   " + r["name"])
			else:
				lines.append("FAIL " + r["name"] + ": " + str(diff) + " of " + str(r["w"] * r["h"]) + " pixels differ; first at (" + str(first["x"]) + "," + str(first["y"]) + ") = [" + ",".join(str(v) for v in first["got"]) + "] (5-bit), expected [" + ",".join(str(v) for v in r["rgb555"]) + "]")
				all_ok = False
		else:
			allowed_set = set()
			for c in r["allowed"]:
				allowed_set.add(str(c[0]) + "," + str(c[1]) + "," + str(c[2]))
			outside = 0
			first_outside = None
			at_least_count = 0
			if "atLeast" in r:
				target = r["atLeast"]["rgb555"]
				for y in range(r["y"], r["y"] + r["h"]):
					for x in range(r["x"], r["x"] + r["w"]):
						i = (y * w + x) * 4
						if (rgba[i] >> 3) == target[0] and (rgba[i + 1] >> 3) == target[1] and (rgba[i + 2] >> 3) == target[2]:
							at_least_count += 1
			for y in range(r["y"], r["y"] + r["h"]):
				for x in range(r["x"], r["x"] + r["w"]):
					i = (y * w + x) * 4
					got = [rgba[i] >> 3, rgba[i + 1] >> 3, rgba[i + 2] >> 3]
					key = str(got[0]) + "," + str(got[1]) + "," + str(got[2])
					if key not in allowed_set:
						if first_outside is None:
							first_outside = {"x": x, "y": y, "got": got}
						outside += 1
			reasons = []
			if outside > 0:
				reasons.append(str(outside) + " pixels outside the allowed colours; first at (" + str(first_outside["x"]) + "," + str(first_outside["y"]) + ") = [" + ",".join(str(v) for v in first_outside["got"]) + "]")
			if "atLeast" in r and at_least_count < r["atLeast"]["count"]:
				reasons.append(str(at_least_count) + " pixels of [" + ",".join(str(v) for v in r["atLeast"]["rgb555"]) + "], at least " + str(r["atLeast"]["count"]) + " expected")
			if len(reasons) == 0:
				lines.append("ok   " + r["name"])
			else:
				lines.append("FAIL " + r["name"] + ": " + "; ".join(reasons))
				all_ok = False

	return all_ok, lines


# ============================================================================
#   WHICH EMULATOR, WHICH BIOS: emulator.ini, and the command line over it.
# ============================================================================
# The parameters that are the same for every test on a machine (where the emulators and the BIOS files are) live in
# an INI file, so each test's command line only says what is its own; a command-line option overrides the file. INI
# and not YAML or JSON (Sebas, 22-11-2026): comments for the paths, configparser in Python's standard library on the
# three platforms, and a dozen lines to read it in C++; it is what emulators keep their settings in.
_REPO = pathlib.Path(__file__).resolve().parent.parent.parent
DEFAULT_CONFIG = pathlib.Path(__file__).resolve().parent / "emulator.ini"
EMULATORS = ("native", "htmlsaturn")
# frame.mjs's default BIOS was us; the regions' files are htmlsaturn's headless.mjs's BIOSES table, the dumps both
# emulators are measured with.
DEFAULT_BIOS = "us"
BIOS_FILES = {
	"us": "Bios Saturn 1.01a (U) [!].bin",
	"eur": "Sega Saturn BIOS (EUR).bin",
	"jp": "Bios Saturn 1.00 (J) [!].bin",
}


class Run:
	"""What a test runs on: kind is "native" (path the chevoz_headless executable) or "htmlsaturn" (path the
	checkout), bios the BIOS file, cdblock_firmware the CD block's SH-1 firmware the native runs its board with
	(#465), None for its high-level CD block."""
	def __init__(self, kind, path, bios, cdblock_firmware=None):
		self.kind, self.path, self.bios, self.cdblock_firmware = kind, path, bios, cdblock_firmware

	def __repr__(self):
		board = ", CD block firmware %s" % self.cdblock_firmware if self.cdblock_firmware else ""
		return "%s %s, BIOS %s%s" % (self.kind, self.path, self.bios, board)


def add_emulator_args(parser):
	"""The options every frame-checked test takes: they override emulator.ini."""
	parser.add_argument("--emulator", metavar="native|htmlsaturn|PATH",
		help="the emulator: native or htmlsaturn (its path from the config), or a path: chevoz_headless, or "
		"htmlsaturn's checkout folder (default: the config's [emulator] use)")
	parser.add_argument("--config", metavar="INI", help="the parameters file (default: %s)" % DEFAULT_CONFIG.name)
	parser.add_argument("--bios", metavar="us|eur|jp|PATH", help="the BIOS (default: the config's [bios] default, else us)")
	parser.add_argument("--bios-dir", metavar="DIR", help="where us, eur and jp are (default: the config's [bios] dir; "
		"for htmlsaturn, its bios folder)")
	parser.add_argument("--cdblock-firmware", metavar="FILE", help="the native's CD block on its SH-1 board with this "
		"firmware (#465); 'none' for the high-level CD block (default: the config's [cdblock] firmware, else none)")


def _config_path(value):
	"""A path from the config: relative ones are from the repository's root, as the README's commands are."""
	p = pathlib.Path(value)
	return p if p.is_absolute() else _REPO / p


def resolve_run(args):
	"""The Run for these options and the config; raises ValueError with what is missing."""
	ini = configparser.ConfigParser()
	config = pathlib.Path(args.config) if args.config else DEFAULT_CONFIG
	if args.config and not config.is_file():
		raise ValueError("%s: no such config" % config)
	if config.is_file():
		ini.read(config, encoding="utf-8")
	get = lambda section, key: ini.get(section, key, fallback="").strip() or None

	choice = args.emulator or get("emulator", "use")
	if choice is None:
		raise ValueError("no emulator: give --emulator, or [emulator] use in %s (see emulator.example.ini)" % config)
	if choice in EMULATORS:
		where = get("emulator", choice)
		if where is None:
			raise ValueError("--emulator %s: no [emulator] %s in %s" % (choice, choice, config))
		kind, path = choice, _config_path(where)
	else:
		path = pathlib.Path(choice)
		kind = "htmlsaturn" if path.is_dir() else "native"
	if kind == "htmlsaturn" and not (path / "headless.mjs").is_file():
		raise ValueError("%s: not an htmlsaturn checkout (no headless.mjs)" % path)
	if kind == "native" and not path.is_file():
		raise ValueError("%s: no such chevoz_headless" % path)

	bios = args.bios or get("bios", "default") or DEFAULT_BIOS
	if bios in BIOS_FILES:
		bios_dir = args.bios_dir or get("bios", "dir")
		if bios_dir is None and kind == "htmlsaturn":
			bios_dir = path / "bios"
		if bios_dir is None:
			raise ValueError("--bios %s: no BIOS folder: give --bios-dir, or [bios] dir in %s" % (bios, config))
		bios = str(_config_path(bios_dir) / BIOS_FILES[bios])
	if not pathlib.Path(bios).is_file():
		raise ValueError("%s: no such BIOS" % bios)

	firmware = getattr(args, "cdblock_firmware", None) or get("cdblock", "firmware")
	if firmware == "none":
		firmware = None
	if firmware is not None:
		if kind != "native":
			raise ValueError("--cdblock-firmware: the CD block's SH-1 board is the native's (#465), not %s's" % kind)
		firmware = str(_config_path(firmware))
	return Run(kind, path, bios, firmware)


# ============================================================================
#   RUN AND CHECK
# ============================================================================
def run_emulator(run, cue, frames, out_png, input_path=None, dump_dir=None, extra_args=None):
	"""Runs the disc `frames` frames and writes the frame, the dump and the input steps. Both emulators take the
	same arguments after their own: <disc.cue> <frames> <bios> --png <file> [--input <file>] [--dump <dir>], print
	the input and dump lines and, with no frame to check, a FAIL line on stdout, and exit 0 (the frame written), 1
	(no frame) or 2 (a usage or load error). extra_args go after those, for an option one emulator has and the
	other doesn't (the native's --smem and --smem-file, #151). Returns (code, stdout lines, stderr). The frame and the
	dump's files of an earlier run are deleted first, and an exit 0 without them is 1 with a FAIL line (#405): an
	output that extra_args names (the native's --audio) is the caller's to delete."""
	if run.kind == "native":
		cmd = [str(run.path)]
	else:
		node = shutil.which("node")
		if node is None:
			return 2, [], "node is not on PATH\n"
		cmd = [node, str(pathlib.Path(__file__).resolve().parent / "frame.mjs"), str(run.path)]
	cmd += [str(cue), str(frames), run.bios, "--png", str(out_png)]
	if input_path:
		cmd += ["--input", str(input_path)]
	if dump_dir:
		cmd += ["--dump", str(dump_dir)]
	if getattr(run, "cdblock_firmware", None):
		cmd += ["--cdblock-firmware", run.cdblock_firmware]
	if extra_args:
		cmd += [str(a) for a in extra_args]
	outputs_clear(out_png, dump_dir)
	proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
	code, lines = proc.returncode, proc.stdout.splitlines()
	# Exit 0 says the frame was written (and the dump before it): an emulator that ends with 0 and leaves none is a
	# failure of its own, not a pass on nothing (#405).
	if code == 0 and not outputs_written(out_png, dump_dir):
		code = 1
		lines.append("FAIL the emulator ended with 0 and wrote no frame or no dump")
	return code, lines, proc.stderr


def outputs_clear(png, dump_dir=None):
	"""What an earlier run left goes before a run, so that one that writes nothing can't be judged by it (#405, as
	#374 did for game2d's scripts): the frame, and the files in the dump's folder, which are the emulator's. The folder
	itself stays, with any folder inside it."""
	if png:
		Path(png).unlink(missing_ok=True)
	if dump_dir and Path(dump_dir).is_dir():
		for entry in Path(dump_dir).iterdir():
			if entry.is_file():
				entry.unlink()


def outputs_written(png, dump_dir=None):
	"""The frame is there, and the dump's folder has a file, when the run was asked for them."""
	if png and not Path(png).is_file():
		return False
	return not dump_dir or (Path(dump_dir).is_dir() and any(e.is_file() for e in Path(dump_dir).iterdir()))


def check_disc(run, cue, expected_path, out_png=None, scale=None, input_path=None, dump_dir=None, extra_args=None):
	"""frame.mjs's whole job on either emulator: reads expected.json (and the input file), runs the disc, checks
	the frame. Prints every line as frame.mjs did; returns (code, FAIL lines, stderr), code 0 everything matches, 1
	the frame or a region differs or there is no frame, 2 a usage or load error. extra_args go to the emulator as
	run_emulator takes them (the native's --smem, #38)."""
	try:
		expected, regions, ref = load_expected(expected_path)
		if input_path:
			check_input(input_path, expected["frames"])
	except (OSError, ValueError) as e:
		return 2, [], "framecheck: %s\n" % e
	frames = expected["frames"]
	if out_png is None:
		out_png = os.path.join(os.path.dirname(cue), pathlib.Path(cue).stem + ".f%d.png" % frames)
	code, lines, stderr = run_emulator(run, cue, frames, out_png, input_path, dump_dir, extra_args)
	for line in lines:
		print(line)
	fail_lines = [l for l in lines if l.startswith("FAIL")]
	if code != 0:
		return code, fail_lines, stderr

	w, h, rgba = read_rgba(out_png)
	scaled = None
	if scale:
		scaled = re.sub(r"\.png$", ".x%d.png" % scale, str(out_png))
		write_rgba_png(scaled, w * scale, h * scale, scale_rgba(w, h, rgba, scale))
	all_ok, check_lines = check_frame(w, h, rgba, regions, ref)
	for line in check_lines:
		print(line)
	fail_lines += [l for l in check_lines if l.startswith("FAIL")]
	frame_line = "frame %dx%d, %d frames, png %s" % (w, h, frames, out_png)
	if scaled:
		frame_line += ", scaled " + scaled
	print(frame_line)
	return (0 if all_ok else 1), fail_lines, stderr


def main():
	parser = argparse.ArgumentParser(description="Run a disc on an emulator and check its frame against expected.json.")
	parser.add_argument("cue", help="the disc: its image (.cue), or on the native a disc folder (<name>.cd, #70)")
	parser.add_argument("expected", help="expected.json")
	parser.add_argument("out_png", nargs="?", help="where the frame goes (default: <disc>.f<frames>.png beside the disc)")
	add_emulator_args(parser)
	parser.add_argument("--scale", type=int, choices=range(2, 9), metavar="N", help="also write the frame N times larger (2 to 8)")
	parser.add_argument("--input", metavar="FILE.json", help="input steps: [{frame, set: {bus field: value}}]")
	parser.add_argument("--dump", metavar="DIR", help="write the chips' memories at the last frame there")
	args = parser.parse_args()
	try:
		run = resolve_run(args)
	except ValueError as e:
		sys.stderr.write("framecheck: %s\n" % e)
		return 2
	code, _, stderr = check_disc(run, args.cue, args.expected, args.out_png, args.scale, args.input, args.dump)
	if code == 2:
		sys.stderr.write(stderr)
	return code


if __name__ == "__main__":
	sys.exit(main())
