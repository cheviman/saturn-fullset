#!/usr/bin/env python3
"""
Name:         blend_sample.py
Description:  The test of sdk/samples/blend (#79): builds the sample's disc against a reference build of the SDK,
              runs it on the native emulator and checks the blended screen against the expected frame computed
              from the VDP1 and CPU blend rules.
Version:      0.1.2
Created:      03-12-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: the tree's Janus, buildtree.janus_args, #622)
Author:       Sebastian Toyos

The reference for the screen is frame()'s model: the texture drawn by the VDP1 as a normal sprite, the CPU box of
0xBDEF, and the flare at (fx, fy) blended into the frame buffer once a frame.

Two controls, in both of which the start must still be right and the checks that move the flare must find the screen
wrong. --control takes as reference a build of the SDK before #79, whose vdp1_sync_interval_set(-2) calls the render
callback twice a frame: the second blend adds the flare to itself everywhere but over the grey box, which the callback
draws again first, so the start can't tell. --control-clamp builds the sample with the example's own clamp.
"""

import argparse
import json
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


def texture() -> list:
	"""The 64x64 texture, row by row, 4096 ints: a radial gradient from white to transparent, 16-bit 555."""
	out = []
	for y in range(64):
		for x in range(64):
			dx = 2 * x - 63
			dy = 2 * y - 63
			d2 = dx * dx + dy * dy
			if d2 >= 4096:
				out.append(0)
				continue
			level = ((4096 - d2) * 31) // 4096
			if level == 0:
				out.append(0)
				continue
			white = (level * level) // 31
			out.append(0x8000 | (white << 10) | (level << 5) | white)
	return out


def frame(fx: int, fy: int) -> list:
	"""The expected screen: 240 lists of 320 tuples (r, g, b) in 5 bits per channel.
	Frame buffer 512x256 of 16-bit dots, all 0.
	VDP1 normal sprite: texture at screen x 160-33+u, y 120-33+v, skip texels that are 0.
	CPU: box of 0xBDEF at x, y in 0..63.
	CPU flare at (fx, fy): for texel s != 0, at dot (fx+u, fy+v) if fy+v < 256 and fx+u < 512:
	  d = fb dot; if d has bit 15 clear, fb = s; else fb = 0x8000 | per channel min(31, s channel + d channel).
	Displayed: dot 0 is black (0,0,0), else ((d>>0)&31, (d>>5)&31, (d>>10)&31).
	"""
	# Frame buffer 512x256
	fb = [[0] * 512 for _ in range(256)]

	# VDP1 normal sprite
	tex = texture()
	for v in range(64):
		for u in range(64):
			sx = 160 - 33 + u
			sy = 120 - 33 + v
			if 0 <= sx < 512 and 0 <= sy < 256:
				t = tex[v * 64 + u]
				if t != 0:
					fb[sy][sx] = t

	# CPU box of 0xBDEF at x, y in 0..63
	for y in range(64):
		for x in range(64):
			fb[y][x] = 0xBDEF

	# CPU flare at (fx, fy)
	for v in range(64):
		for u in range(64):
			s = tex[v * 64 + u]
			if s == 0:
				continue
			dx = fx + u
			dy = fy + v
			if dy < 256 and dx < 512:
				d = fb[dy][dx]
				if not (d & 0x8000):
					fb[dy][dx] = s
				else:
					r_s = s & 31
					g_s = (s >> 5) & 31
					b_s = (s >> 10) & 31
					r_d = d & 31
					g_d = (d >> 5) & 31
					b_d = (d >> 10) & 31
					r = min(31, r_s + r_d)
					g = min(31, g_s + g_d)
					b = min(31, b_s + b_d)
					fb[dy][dx] = 0x8000 | (b << 10) | (g << 5) | r

	# Displayed: 240 rows of 320 cols
	result = []
	for y in range(240):
		row = []
		for x in range(320):
			d = fb[y][x]
			if d == 0:
				row.append((0, 0, 0))
			else:
				row.append(((d >> 0) & 31, (d >> 5) & 31, (d >> 10) & 31))
		result.append(row)
	return result


def compare(png: Path, fx: int, fy: int) -> list:
	"""Compare the PNG at (fx, fy) against the expected frame. Returns a list of messages; empty means right."""
	w, h, rgba = framecheck.read_rgba(png)
	if w != 320 or h != 240:
		return [f"wrong size: {w}x{h}, expected 320x240"]

	expected = frame(fx, fy)
	diffs = 0
	first_diff = None
	for y in range(240):
		for x in range(320):
			er, eg, eb = expected[y][x]
			i = (y * 320 + x) * 4
			got_r = rgba[i] >> 3
			got_g = rgba[i + 1] >> 3
			got_b = rgba[i + 2] >> 3
			if got_r != er or got_g != eg or got_b != eb:
				diffs += 1
				if first_diff is None:
					first_diff = (x, y, (got_r, got_g, got_b), (er, eg, eb))

	if diffs > 0:
		x, y, got, exp = first_diff
		return [f"{diffs} dots differ, first at ({x}, {y}): got {got}, expected {exp}"]
	return []


def command(cmd):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
	if r.returncode:
		raise RuntimeError(buildlog.command_failure(cmd, r))


def write_input(path, steps):
	"""The input steps as a JSON list: [{"frame": N, "set": {"peripheral1": "pad", "pad1a": V, "pad1b": 255}}]."""
	data = []
	for frame, value in steps:
		data.append({"frame": frame, "set": {"peripheral1": "pad", "pad1a": value, "pad1b": 255}})
	path.write_text(json.dumps(data))


def shot(run, cue, frames, folder, steps=None):
	"""Run the emulator on the cue for the given frames, writing input steps if given. Returns the frame.png path."""
	folder.mkdir(parents=True, exist_ok=True)
	input_path = None
	if steps:
		input_path = folder / "input.json"
		write_input(input_path, steps)
	code, lines, _ = framecheck.run_emulator(run, cue, frames, folder / "frame.png", input_path, folder / "dump")
	if code != 0:
		raise RuntimeError(f"emulator exit {code}: {lines[-1] if lines else 'no frame'}")
	return folder / "frame.png"


def check_start(run, base):
	"""Check 1: 1180 frames, no input: compare(png, 0, 0)."""
	cue = base / "build" / "blend.cue"
	folder = base / "run-start"
	try:
		png = shot(run, cue, 1180, folder)
	except RuntimeError as e:
		return [f"start: {e}"]
	return compare(png, 0, 0)


def check_down(run, base):
	"""Check 2: Down held from frame 1180 to 1680, shot at 1780: compare(png, 0, 240 - 64)."""
	cue = base / "build" / "blend.cue"
	folder = base / "run-down"
	steps = [(1180, 223), (1680, 255)]
	try:
		png = shot(run, cue, 1780, folder, steps)
	except RuntimeError as e:
		return [f"down: {e}"]
	return compare(png, 0, 240 - 64)


def check_down_right(run, base):
	"""Check 3: Down and Right held from frame 1180 to 1680, shot at 1780: compare(png, 320 - 64, 240 - 64)."""
	cue = base / "build" / "blend.cue"
	folder = base / "run-down-right"
	steps = [(1180, 95), (1680, 255)]
	try:
		png = shot(run, cue, 1780, folder, steps)
	except RuntimeError as e:
		return [f"down-right: {e}"]
	return compare(png, 320 - 64, 240 - 64)


def main():
	parser = argparse.ArgumentParser(description="The test of sdk/samples/blend (#79).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	controls = parser.add_mutually_exclusive_group()
	controls.add_argument("--control", action="store_true", help="the reference is the SDK before #79")
	controls.add_argument("--control-clamp", action="store_true", help="build the sample with the example's clamp")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	run = None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"blend_sample: {e}")
		return 2
	if run.kind != "native":
		print("blend_sample: the native emulator is required")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = Path(__file__).resolve().parent / "blend_sample"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-blend-sample-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []

	try:
		configure = [cmake, "-S", project, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		if args.control_clamp:
			configure.append("-DBLEND_CONTROL_EXAMPLE_CLAMP=ON")
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		command(configure)
		command([cmake, "--build", base / "build"])

		# Check 1: start
		fails = check_start(run, base)
		if fails:
			failures.append(f"start: {fails[0]}")
		else:
			print("PASS start")

		# Checks 2 and 3: the flare moved. In a control the screen must be wrong
		fault = "as with the SDK before #79" if args.control else "as with the example's clamp"
		for name, check in (("down", check_down), ("down-right", check_down_right)):
			fails = check(run, base)
			if args.control or args.control_clamp:
				if fails:
					print(f"control: {name} wrong, {fault}: {fails[0]}")
				else:
					failures.append(f"{name} (control): expected failure, got none")
			elif fails:
				failures.append(f"{name}: {fails[0]}")
			else:
				print(f"PASS {name}")

	except (RuntimeError, OSError, ValueError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f"FAIL: {f}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
