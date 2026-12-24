#!/usr/bin/env python3
"""
Name:         host.py
Description:  The PC build of a game's logic (#27) against the Saturn's: gamemath's functions give the same words on
              both, and EMBER TIDE, unmodified, ends a run with the same variables on the PC and in the native emulator's work
              RAM. It says nothing of drawing, sound or pace, which the PC doesn't have.
Version:      0.3.0
Created:      21-12-2026
Modified:     24-12-2026 (0.3.0: the variables' sizes against the ELF's, #691),
              21-12-2026 (0.2.0: an answer that isn't the exact one fails, whoever gives it, #953)
Author:       Sebastian Toyos

    python3 sdk/tests/host.py --host-tools build/tools [--cc gcc]                 # the PC's half, no BIOS
    python3 sdk/tests/host.py --host-tools build/tools --sdk build/sdk            # and the Saturn's (about a minute)
    python3 sdk/tests/host.py --host-tools build/tools [--sdk build/sdk] --control

Without --sdk, gamemath's lines are compared with host/math_sh2.txt, what the disc gave on the native emulator
(--sdk checks that the file is still the disc's), and EMBER TIDE has to play its frames the same twice. --sdk is a build
of the sdk with its samples (ember_tide_disc). The PC's compiler is GCC or clang; --host-build takes a folder where
the programs are already built, for one built elsewhere (a MinGW build made on Linux and run on Windows).

EMBER TIDE's half: the native runs the disc with a few changes of buttons, each run ending where a button changes or at
the end, with its work RAM. The game misses fields where it loads, so the game's frame at each change is read from the
RAM of the run that ends there, and the PC gets that button at that frame and LATENCY more. Then every variable of
play.c that ember_state.c writes has to be the Saturn's.
"""

import argparse
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "game2d"))

import framecheck
import sci_project
from ember_tide import A, B, DOWN, START, UP, Z, START_FIELD, step
from lwram_sections import nm_symbols

PROJECT = HERE / "host"
MATH_SH2 = PROJECT / "math_sh2.txt"
MATH_LAST_LINE = "host_math: end"
MATH_FRAMES = 2400

# A button of the field f, the game's frame g waiting for its end then, is what the game finds two frames later: the
# pads are collected in the vertical blank that ends g and read by the endFrame after it. The same in every run and change.
LATENCY = 2
# game2d_state_t's frame (libgame2d/game2d-internal.h), after two bools and a Camera of two ints.
FRAME_OFFSET = 12
HWRAM_MASK = 0xFFFFF
NAMES = ((START, 0, "START"), (A, 0, "A"), (B, 0, "B"), (UP, 0, "UP"), (DOWN, 0, "DOWN"), (0, Z, "Z"))
# {run: ([(field, pad1a, pad1b)], last field)}. The stage with its two waves of gulls and mines, going down through them
# and up again; and the practice, which starts at the boss.
RUNS = {
	"stage": ([(START_FIELD, START | A | UP, 0), (1700, A | B | DOWN, 0), (2100, A | UP, 0)], 2600),
	"boss": ([(START_FIELD, START | A, Z)], 1900),
}
HOST_FRAMES = 1700
HOST_INPUT = "100 1 START\n110 1 A\n300 1 A+B+UP\n400 1 A+DOWN\n"


class HostError(Exception):
	pass


def command(cmd, **kwargs):
	r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kwargs)
	if r.returncode:
		raise HostError(f"exit {r.returncode}: {' '.join(str(c) for c in cmd)}\n{(r.stdout + r.stderr)[-3000:]}")
	return r.stdout


def host_build(args, base):
	"""The folder of the PC's programs."""
	if args.host_build:
		return Path(args.host_build).resolve()
	if not args.host_tools:
		raise HostError("--host-tools: the folder of satasset, built from tools/")
	out = base / "host"
	configure = [args.cmake, "-S", PROJECT, "-B", out, "-DCMAKE_BUILD_TYPE=Release",
		f"-DSATURN_HOST_TOOLS={Path(args.host_tools).resolve().as_posix()}"]
	if args.cc:
		configure.append(f"-DCMAKE_C_COMPILER={args.cc}")
	if args.generator:
		configure += ["-G", args.generator]
	if args.janus:
		configure.append(f"-DJanus_DIR={(Path(args.janus).resolve() / 'share/janus/cmake').as_posix()}")
	command(configure)
	command([args.cmake, "--build", out, "--parallel"])
	return out


def program(folder, name):
	for path in (folder / name, folder / f"{name}.exe"):
		if path.is_file():
			return path
	raise HostError(f"{folder}: no {name}")


def math_lines(lines):
	"""{function: hash}, from a program that got to its end."""
	lines = [line.strip() for line in lines]
	if MATH_LAST_LINE not in lines:
		raise HostError(f"host_math didn't reach its end: {lines[-3:]}")
	return dict(line.split() for line in lines[:lines.index(MATH_LAST_LINE)])


def math_check(what, got, want):
	bad = [name for name in list(want) + [n for n in got if n not in want] if got.get(name) != want.get(name)]
	for name in bad:
		print(f"FAIL {what}: {name} {got.get(name)}, and the SH-2's is {want.get(name)}")
	for name, count in got.items():
		if name.endswith("_wrong") and int(count, 16):
			print(f"FAIL {what}: {name}: {int(count, 16)} answers aren't the exact one")
			bad.append(name)
	if not bad:
		print(f"OK   {what}: {len(want)} functions give the SH-2's words")
	return bad


def ember_run(exe, base, name, frames, text):
	"""Plays EMBER TIDE on the PC. Returns its variables, [(variable, offset, size, value)], its trace, and the size the
	SH-2 must give each variable that is a struct or an array, {variable: size}."""
	paths = {kind: base / f"ember-{name}.{kind}" for kind in ("input", "state", "trace")}
	for path in paths.values():
		path.unlink(missing_ok=True)
	paths["input"].write_text(text, encoding="ascii")
	command([exe, "--frames", frames, "--input", paths["input"], "--trace", paths["trace"]],
		env=dict(os.environ, HOST_STATE=str(paths["state"])))
	state, sizes = [], {}
	for line in paths["state"].read_text().splitlines():
		words = line.split()
		if words[1] == "size":
			sizes[words[0]] = int(words[2])
		else:
			state.append((words[0], *map(int, words[1:])))
	return state, paths["trace"].read_text(), sizes


def ember_host_check(exe, base):
	"""The PC alone: the frames asked for, the game under way, and the same run twice."""
	first = ember_run(exe, base, "first", HOST_FRAMES, HOST_INPUT)
	again = ember_run(exe, base, "again", HOST_FRAMES, HOST_INPUT)
	ends = sum(1 for line in first[1].splitlines() if line.startswith("endFrame "))
	values = {variable: value for variable, offset, _size, value in first[0] if offset == 0}
	problems = []
	if ends != HOST_FRAMES:
		problems.append(f"{ends} endFrame lines and not {HOST_FRAMES}")
	if values["_stage_frame"] < HOST_FRAMES // 2 or values["score"] == 0:
		problems.append(f"the stage isn't under way: frame {values['_stage_frame']}, score {values['score']}")
	if first != again:
		problems.append("two runs of the same input differ")
	for problem in problems:
		print(f"FAIL ember_tide on the PC: {problem}")
	if not problems:
		print(f"OK   ember_tide on the PC: {HOST_FRAMES} frames, score {values['score']}, the same twice")
	return problems


def buttons(a, b):
	return "+".join(name for bit_a, bit_b, name in NAMES if (a & bit_a) or (b & bit_b)) or "-"


def native_ram(run, cue, base, name, steps, field):
	"""The high work RAM at the end of the field before `field`."""
	out = base / f"native-{name}-{field}"
	out.mkdir(parents=True, exist_ok=True)
	ram = out / f"wh_cpp_{field - 1}.bin"
	ram.unlink(missing_ok=True)
	inputs = [step(START_FIELD - 1)] + [step(*s) for s in steps if s[0] < field]
	(out / "input.json").write_text(json.dumps(inputs))
	# --trace <frame> writes that frame's memories in the folder it runs in.
	cmd = [run.path.resolve(), cue, field, Path(run.bios).resolve(), "--trace", field - 1, "--input", out / "input.json"]
	if run.cdblock_firmware:
		cmd += ["--cdblock-firmware", Path(run.cdblock_firmware).resolve()]
	if run.drive:
		cmd += ["--drive", run.drive]
	command(cmd, cwd=out)
	return ram.read_bytes()


def word(ram, address, size=4):
	at = address & HWRAM_MASK
	return int.from_bytes(ram[at:at + size], "big")


def state_differences(state, ram, addresses):
	bad = []
	for variable, offset, size, value in state:
		got = word(ram, addresses[variable] + offset, size)
		if got != value & ((1 << (8 * size)) - 1):
			bad.append(f"{variable}+{offset} {value} on the PC, {got:#x} on the Saturn")
	return bad


def variable_addresses(entries, elf, state, sizes):
	"""{variable: address}: play.c's statics may carry LTO's suffix; one with two candidates can't be told apart. A
	variable of another size than host/ember_state.c lays out is read at the wrong places, and that isn't the game's."""
	symbols = nm_symbols(entries["CMAKE_NM"], elf)
	found = {}
	for variable in {v[0] for v in state} | {"__game2d"}:
		at = [symbol for name, symbol in symbols.items() if name.split(".")[0] == f"_{variable}"]
		if len(at) != 1:
			raise HostError(f"{elf}: {len(at)} symbols for {variable}")
		found[variable], size = at[0]
		if size != sizes.get(variable, size):
			raise HostError(f"{variable} is {size} bytes on the Saturn, and host/ember_state.c lays out {sizes[variable]}")
	return found


def ember_native_check(run, entries, build, exe, base, control):
	folder = Path(build).resolve() / "samples" / "ember_tide"
	cue, elf = folder / "ember_tide.cue", folder / "ember_tide.elf"
	for path in (cue, elf):
		if not path.is_file():
			raise HostError(f"{path} isn't built (cmake --build <build of the sdk> --target ember_tide_disc)")
	jobs = [(name, steps, field) for name, (steps, last) in RUNS.items()
		for field in [s[0] for s in steps] + [last]]
	with ThreadPoolExecutor(min(len(jobs), 6)) as pool:
		rams = dict(zip([(name, field) for name, _s, field in jobs],
			pool.map(lambda job: native_ram(run, cue, base, *job), jobs)))
	problems = []
	state, _trace, sizes = ember_run(exe, base, "names", 1, "")
	addresses = variable_addresses(entries, elf, state, sizes)
	for name, (steps, last) in RUNS.items():
		frames = {field: word(rams[name, field], addresses["__game2d"] + FRAME_OFFSET) for field in
			[s[0] for s in steps] + [last]}
		for shift in ((0, 1) if control else (0,)):
			text = "".join(f"{frames[field] + LATENCY + shift} 1 {buttons(a, b)}\n" for field, a, b in steps)
			# The dump's frame is worked out and waiting for its end; the PC stops when it ends.
			state, _trace, _sizes = ember_run(exe, base, f"{name}-{shift}", frames[last] + 1, text)
			bad = state_differences(state, rams[name, last], addresses)
			what = f"ember_tide {name}, {frames[last] + 1} frames, {len(state)} values"
			if shift:
				print(f"{'OK  ' if bad else 'FAIL'} control: {what}, the buttons a frame late: {len(bad)} differ")
				problems += [] if bad else ["control"]
			else:
				print(f"{'FAIL' if bad else 'OK  '} {what}: {len(bad)} differ from the Saturn's")
				for line in bad[:10]:
					print(f"     {line}")
				problems += bad
	return problems


def main():
	parser = argparse.ArgumentParser(description="A game's logic on the PC (#27), against the Saturn's.")
	parser.add_argument("--sdk", metavar="BUILD", help="a build of the sdk: the discs run on the native too")
	parser.add_argument("--host-tools", metavar="DIR", help="where satasset is built")
	parser.add_argument("--host-build", metavar="DIR", help="the PC's programs, already built")
	parser.add_argument("--janus", metavar="DIR", help="build the PC's programs with this installed Janus's host component")
	parser.add_argument("--cc", help="the PC's compiler, GCC or clang (default: CMake's)")
	parser.add_argument("--generator", help="the PC build's generator (default: CMake's)")
	parser.add_argument("--cmake", default=os.environ.get("CMAKE", "cmake"))
	parser.add_argument("--keep", metavar="FOLDER", help="work in this folder and keep it")
	parser.add_argument("--control", action="store_true", help="the controls: what has to differ, differs")
	parser.add_argument("--record", action="store_true", help="write host/math_sh2.txt from the disc's lines (--sdk)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	base = sci_project.folder(args.keep, "janus-host-")
	problems = []
	try:
		run = framecheck.resolve_run(args) if args.sdk else None
		if run and run.kind != "native":
			raise HostError("--sdk: the work RAM is the native emulator's --trace")
		built = host_build(args, base)
		want = math_lines(MATH_SH2.read_text().splitlines()) if MATH_SH2.is_file() else {}
		if args.sdk:
			sdk, entries = sci_project.sdk_folder(args.sdk)
			sci_project.build(entries, PROJECT, base)
			lines = sci_project.run_disc(run, base, "host_math", MATH_FRAMES, until=MATH_LAST_LINE)
			native = math_lines(lines)
			if args.record:
				MATH_SH2.write_text("".join(f"{n} {h}\n" for n, h in native.items()) + MATH_LAST_LINE + "\n",
					encoding="ascii", newline="\n")
				want = native
			problems += math_check("the SH-2 and host/math_sh2.txt", native, want)
		problems += math_check("gamemath on the PC", math_lines(command([program(built, "host_math")]).splitlines()), want)
		ember = program(built, "ember_tide_host")
		problems += ember_host_check(ember, base)
		if args.sdk:
			problems += ember_native_check(run, entries, args.sdk, ember, base, args.control)
		if args.control:
			got = math_lines(command([program(built, "host_math_control")]).splitlines())
			differ = [name for name in want if got.get(name) != want[name]]
			good = differ == ["fix16_mul"]
			print(f"{'OK  ' if good else 'FAIL'} control: fix16_mul rounded instead of truncated: {differ or 'none'} differ")
			problems += [] if good else ["control"]
	except (HostError, sci_project.ProjectError, ValueError) as e:
		print(f"FAIL {e}")
		return 1
	finally:
		sci_project.remove(args.keep, base)
	print("host: " + ("FAIL" if problems else "PASS"))
	return 1 if problems else 0


if __name__ == "__main__":
	sys.exit(main())
