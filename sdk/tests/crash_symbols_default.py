"""
Name:         crash_symbols_default.py
Description:  CRASH_SYMBOLS' default in sdk/cmake/saturn.cmake (#25): configures sdk/tests/crash_symbols_default
              and fix16_mat33_cxx from a reference build of the sdk and reads the commands ninja would run for each
              .bin. A Debug configure with no satsym goes on, and the build of a defaulted .bin stops and names it;
              a program that asks for the symbols still stops the configure; under Ninja Multi-Config the default
              follows each configuration, with CMAKE_BUILD_TYPE given or not. Then (unless --no-build) it builds the
              Debug program without satsym, which fails and leaves no .bin, and again with the host tools, whose
              .bin is longer than objcopy's: the symbols are after the program.
              Control: --sdk a tree whose saturn.cmake asks CMAKE_BUILD_TYPE (before 03-12-2026); it must fail.
Version:      0.1.0
Created:      03-12-2026
Modified:     03-12-2026
Author:       Sebastian Toyos

    py sdk/tests/crash_symbols_default.py reference [--sdk FOLDER] [--no-build] [--keep FOLDER]

The reference is external to the rule under test: CMake's own $<CONFIG:Debug>, which libjanus's flags follow, and
the files satsym and objcopy write. No emulator: nothing here runs on the Saturn.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
from sci_out import read_cache

# What the build prints, and its commands show, when a defaulted .bin has no satsym; and what a configure says when a
# program asked for the symbols.
NOT_FOUND = "satsym not found"
DEFAULTED = "on by default in Debug"
ASKED = "saturn_add_program(asked): CRASH_SYMBOLS: satsym not found"
EXE = ".exe" if os.name == "nt" else ""


class Check:
	def __init__(self):
		self.failed = 0

	def __call__(self, good, what, detail=""):
		print(f"{'ok  ' if good else 'FAIL'} {what}")
		if not good:
			self.failed += 1
			if detail:
				print(detail)
		return good


def run(cmd, env):
	return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, env=env)


def bin_command(ninja, build, program, config, env):
	"""The shell line ninja runs to write <program>.bin: the last of the target's commands."""
	cmd = [ninja, "-C", build]
	if config:
		cmd += ["-f", f"build-{config}.ninja"]
	r = run(cmd + ["-t", "commands", f"{program}_bin"], env)
	lines = [line for line in r.stdout.splitlines() if line.strip()]
	if r.returncode or not lines:
		raise RuntimeError(buildlog.command_failure(cmd, r))
	return lines[-1]


def embeds(line):
	return "satsym" in line and " embed " in line


def stops(line):
	return NOT_FOUND in line and DEFAULTED in line


def main():
	parser = argparse.ArgumentParser(description="CRASH_SYMBOLS' default (#25).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="FOLDER", help="the sdk to test in place of the reference's (the control)")
	parser.add_argument("--no-build", action="store_true", help="configure and read the commands only")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	args = parser.parse_args()

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_MAKE_PROGRAM", "SATURN_HOST_TOOLS"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	ninja = entries["CMAKE_MAKE_PROGRAM"]
	if "ninja" not in Path(ninja).name.lower():
		print("FAIL: the reference build must be a Ninja one: the commands are read with ninja -t commands")
		return 1
	sdk = Path(args.sdk).resolve() if args.sdk else Path(entries["CMAKE_HOME_DIRECTORY"])
	tools = Path(entries["SATURN_HOST_TOOLS"]).resolve()
	if not (tools / f"satsym{EXE}").is_file():
		print(f"FAIL: no satsym in the reference's SATURN_HOST_TOOLS, {tools}")
		return 1
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	tests = Path(__file__).resolve().parent
	print(f"sdk: {sdk}")

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-crash_symbols_default-"))
	base.mkdir(parents=True, exist_ok=True)
	# find_program looks in the environment's SATURN_HOST_TOOLS and in PATH too: neither may bring a satsym.
	env = dict(os.environ)
	env.pop("SATURN_HOST_TOOLS", None)
	no_tools = base / "no-tools"
	disc_tools = base / "satdisc-alone"
	no_tools.mkdir(exist_ok=True)
	disc_tools.mkdir(exist_ok=True)
	shutil.copy2(tools / f"satdisc{EXE}", disc_tools)
	if shutil.which("satsym", path=env.get("PATH")):
		print("FAIL: satsym is on PATH, so no configure here is without it")
		return 1

	def configure(name, project, generator, host_tools, *options):
		build = base / name
		shutil.rmtree(build, ignore_errors=True)
		cmd = [cmake, "-S", tests / project, "-B", build, "-G", generator,
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DCMAKE_MAKE_PROGRAM={ninja}",
			f"-DSATURN_SDK={sdk.as_posix()}",
			f"-DSATURN_HOST_TOOLS={Path(host_tools).as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for entry in ("SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(entry):
				cmd.append(f"-D{entry}={entries[entry]}")
		return build, cmd + list(options), run(cmd + list(options), env)

	check = Check()
	project = "crash_symbols_default"
	try:
		# A Debug configure with no satsym.
		debug, cmd, r = configure("debug", project, "Ninja", no_tools, "-DCMAKE_BUILD_TYPE=Debug")
		debug_ready = check(r.returncode == 0, "Debug, no satsym: configures", buildlog.command_failure(cmd, r))
		if debug_ready:
			line = bin_command(ninja, debug, "plain", None, env)
			check(stops(line) and not embeds(line), "Debug, no satsym: plain.bin stops and names satsym", line)
			line = bin_command(ninja, debug, "own_specs", None, env)
			check(not stops(line) and not embeds(line), "Debug, no satsym: own_specs.bin has neither", line)

		release, cmd, r = configure("release", project, "Ninja", no_tools, "-DCMAKE_BUILD_TYPE=Release")
		if check(r.returncode == 0, "Release, no satsym: configures", buildlog.command_failure(cmd, r)):
			line = bin_command(ninja, release, "plain", None, env)
			check(not stops(line) and not embeds(line), "Release, no satsym: plain.bin has neither", line)

		_, cmd, r = configure("asked", project, "Ninja", no_tools, "-DCMAKE_BUILD_TYPE=Release", "-DCRASH_ASKED=ON")
		# CMake wraps a message's lines.
		said = " ".join(r.stderr.split())
		check(r.returncode != 0 and ASKED in said, "CRASH_SYMBOLS ON, no satsym: the configure stops and names it",
			buildlog.command_failure(cmd, r))

		# Several configurations, with CMAKE_BUILD_TYPE not given, and given as the one they must not all follow.
		multi, cmd, r = configure("multi", project, "Ninja Multi-Config", tools)
		if check(r.returncode == 0, "Multi-Config: configures", buildlog.command_failure(cmd, r)):
			line = bin_command(ninja, multi, "plain", "Debug", env)
			check(embeds(line), "Multi-Config, Debug: plain.bin gets its symbols", line)
			line = bin_command(ninja, multi, "plain", "Release", env)
			check(not embeds(line), "Multi-Config, Release: plain.bin gets none", line)

		multi_none, cmd, r = configure("multi-no-satsym", project, "Ninja Multi-Config", no_tools,
			"-DCMAKE_BUILD_TYPE=Debug")
		if check(r.returncode == 0, "Multi-Config with CMAKE_BUILD_TYPE=Debug, no satsym: configures",
				buildlog.command_failure(cmd, r)):
			line = bin_command(ninja, multi_none, "plain", "Debug", env)
			check(stops(line), "  Debug: plain.bin stops and names satsym", line)
			line = bin_command(ninja, multi_none, "plain", "Release", env)
			check(not stops(line) and not embeds(line), "  Release: plain.bin has neither", line)

		# #25's own case: its discs need satdisc to configure, and its programs asked for satsym too.
		_, cmd, r = configure("fix16", "fix16_mat33_cxx", "Ninja", disc_tools, "-DCMAKE_BUILD_TYPE=Debug")
		check(r.returncode == 0, "fix16_mat33_cxx, Debug, satdisc alone: configures",
			buildlog.command_failure(cmd, r))

		if not args.no_build and debug_ready:
			cmd = [cmake, "--build", debug, "--target", "plain_bin"]
			r = run(cmd, env)
			output = r.stdout + r.stderr
			check(r.returncode != 0 and stops(output), "Debug, no satsym: building plain.bin fails and names it",
				buildlog.command_failure(cmd, r))
			check(not (debug / "plain.bin").exists(), "  and writes no plain.bin")
			# The same folder again with the host tools: find_program looks again for what it didn't find.
			cmd = [cmake, "-S", tests / project, "-B", debug, f"-DSATURN_HOST_TOOLS={tools.as_posix()}"]
			r = run(cmd, env)
			if check(r.returncode == 0, "Debug, with the host tools: configures again",
					buildlog.command_failure(cmd, r)):
				cmd = [cmake, "--build", debug, "--target", "plain_bin"]
				r = run(cmd, env)
				if check(r.returncode == 0, "  and builds plain.bin", buildlog.command_failure(cmd, r)):
					objcopy = read_cache(debug / "CMakeCache.txt")["CMAKE_OBJCOPY"]
					bare = debug / "plain.objcopy"
					cmd = [objcopy, "-O", "binary", debug / "plain.elf", bare]
					r = run(cmd, env)
					if check(r.returncode == 0, "  objcopy's own binary", buildlog.command_failure(cmd, r)):
						with_symbols = (debug / "plain.bin").stat().st_size
						check(with_symbols > bare.stat().st_size,
							f"  plain.bin holds its symbols: {with_symbols} bytes, objcopy's {bare.stat().st_size}")
	except RuntimeError as e:
		check(False, "reading a .bin's commands", str(e))
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	print(f"{'PASS' if not check.failed else 'FAIL'}: crash_symbols_default, {check.failed} failed")
	return 1 if check.failed else 0


if __name__ == "__main__":
	sys.exit(main())
