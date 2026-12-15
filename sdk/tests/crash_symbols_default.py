"""
Name:         crash_symbols_default.py
Description:  CRASH_SYMBOLS' default in sdk/cmake/saturn.cmake (#25): configures sdk/tests/crash_symbols_default
              and fix16_mat33_cxx from a reference build of the sdk and reads the commands ninja would run for each
              .bin. A Debug configure with no satsym goes on, and the build of a defaulted .bin stops and names it;
              a program that asks for the symbols still stops the configure; under Ninja Multi-Config the default
              follows each configuration, with CMAKE_BUILD_TYPE given or not. Then (unless --no-build) it builds the
              Debug program without satsym, which fails and leaves no .bin, and again with the host tools, whose
              .bin is longer than objcopy's: the symbols are after the program.
              Under Ninja Multi-Config (#433) it builds plain, on libjanus, and sgl_plain, on libsgl, in Debug and
              in Release: each links its configuration's libjanus.a, libsgl.a and start file (the maps say which),
              each Debug .bin is objcopy's with its anchor (__crash_symbols) written and the table after it, each
              Release .bin is objcopy's with the anchor's size 0, both kept side by side;
              and the install of Release, after the build of its all, puts that configuration's libjanus.a in lib/ and
              janus.vsix in share/janus/vscode.
              Control: --sdk a tree whose saturn.cmake asks CMAKE_BUILD_TYPE (before 03-12-2026); it must fail.
              Control for #433: --sdk a tree before it (sdk-r5-join), whose Multi-Config link finds no libjanus.a.
Version:      0.2.1
Created:      03-12-2026
Modified:     15-12-2026 (0.2.1: the install is run after Release's all, which holds janus.vsix, #803),
              03-12-2026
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


def objcopy_binary(objcopy, elf, out, env):
	"""objcopy's own binary of an .elf, the program with nothing after it: None when objcopy fails."""
	r = run([objcopy, "-O", "binary", elf, out], env)
	return None if r.returncode else out.read_bytes()


def loaded_from(map_text, name):
	"""The folders the link took <name> from, as the map names them (LOAD lines and archive members)."""
	folders = set()
	for line in map_text.replace("\\", "/").splitlines():
		for word in line.replace("(", " ").split():
			if word.endswith("/" + name):
				folders.add(word[:-len(name) - 1].rstrip("/"))
	return folders


def embeds(line):
	return "satsym" in line and " embed " in line


def stops(line):
	return NOT_FOUND in line and DEFAULTED in line


# The programs built in each configuration under Ninja Multi-Config (#433), and what each one's link must take from its
# configuration's folder of the stage (libjanus.cmake: lib/<config>): the archives and the start file.
MULTI_PROGRAMS = {
	"plain": ("libjanus.a", "janus-crt0.o"),
	"sgl_plain": ("libjanus.a", "libsgl.a", "janus-crt0.o"),
}
MULTI_CONFIGS = ("Debug", "Release")
# jsym.h's JSYM_EMBED_MARK, and the anchor as objcopy leaves it: the mark, a u32 size and a u32 sum, both 0.
EMBED_MARK = b"JSEM"
EMBED_ANCHOR = EMBED_MARK + bytes(8)


def multi_build(check, cmake, multi, base, env):
	"""#433: each program in each configuration, its link against its configuration, and Debug's symbols alone."""
	# libjanus.cmake's stage: the top build folder's janus/, the project having added the sdk as a subdirectory.
	stage = (multi / "janus" / "lib").resolve()
	built = []
	for config in MULTI_CONFIGS:
		cmd = [cmake, "--build", multi, "--config", config, "--target"] + [f"{p}_bin" for p in MULTI_PROGRAMS]
		r = run(cmd, env)
		if check(r.returncode == 0, f"Multi-Config, {config}: plain.bin and sgl_plain.bin build",
				buildlog.command_failure(cmd, r)):
			built.append(config)
	objcopy = read_cache(multi / "CMakeCache.txt")["CMAKE_OBJCOPY"]
	# Read after both builds: a configuration that wrote over the other's .bin fails here.
	for config in built:
		folder = multi / config
		for program, files in MULTI_PROGRAMS.items():
			elf, binary, map_file = (folder / f"{program}.{s}" for s in ("elf", "bin", "map"))
			if not check(elf.is_file() and binary.is_file() and map_file.is_file(),
					f"  {config}: {program}.elf, .bin and .map in {config}/"):
				continue
			text = map_file.read_text(encoding="utf-8", errors="replace")
			for name in files:
				folders = {Path(f).resolve() for f in loaded_from(text, name)}
				check(folders == {stage / config}, f"  {config}: {program} links {name} from lib/{config}",
					f"  the map names {sorted(str(f) for f in folders) or 'none'}")
			bare = objcopy_binary(objcopy, elf, folder / f"{program}.objcopy", env)
			if not check(bare is not None, f"  {config}: objcopy's binary of {program}.elf"):
				continue
			data = binary.read_bytes()
			# libjanus's anchor (kernel/crash/crash.c, __crash_symbols): the mark, then the table's size and sum,
			# 0 in objcopy's binary, which satsym embed writes.
			anchor = bare.find(EMBED_ANCHOR)
			if not check(anchor >= 0 and bare.find(EMBED_ANCHOR, anchor + 1) < 0,
					f"  {config}: one embed anchor (JSEM, size 0, sum 0) in objcopy's {program}"):
				continue
			fields = slice(anchor + len(EMBED_MARK), anchor + len(EMBED_ANCHOR))
			size = int.from_bytes(data[fields][:4], "big")
			if config == "Debug":
				unwritten = data[:fields.start] + bytes(len(EMBED_ANCHOR) - len(EMBED_MARK)) + data[fields.stop:len(bare)]
				check(len(data) > len(bare) and unwritten == bare and size > 0,
					f"  Debug: {program}.bin is objcopy's, its anchor written (a table of {size} bytes) and the table "
					f"after it: {len(data)} bytes, objcopy's {len(bare)}")
			else:
				check(data == bare and size == 0,
					f"  {config}: {program}.bin is objcopy's, no symbols (anchor size 0): {len(data)} bytes, "
					f"objcopy's {len(bare)}")
	if "Release" not in built:
		return
	# An install takes what the build made (sdk/CMakeLists.txt: "the install, after the build"). The two programs'
	# targets above ask for the archives and the start files, and not for janus.vsix, which janus_vsix packs as part of
	# the configuration's all: installed after them alone, cmake stops at "file INSTALL cannot find ... janus.vsix" (#803).
	cmd = [cmake, "--build", multi, "--config", "Release"]
	r = run(cmd, env)
	if not check(r.returncode == 0, "Multi-Config, Release: all builds", buildlog.command_failure(cmd, r)):
		return
	# The install of one configuration puts its archives where an installed Janus has them, in lib/ (sdk/CMakeLists.txt).
	prefix = base / "multi-install"
	shutil.rmtree(prefix, ignore_errors=True)
	cmd = [cmake, "--install", multi, "--config", "Release", "--prefix", prefix]
	r = run(cmd, env)
	if check(r.returncode == 0, "Multi-Config: cmake --install --config Release", buildlog.command_failure(cmd, r)):
		check((prefix / "share" / "janus" / "vscode" / "janus.vsix").is_file(), "  share/janus/vscode/janus.vsix is installed")
		lib = prefix / "sh2eb-elf" / "lib"
		installed = lib / "libjanus.a"
		built_lib = stage / "Release" / "libjanus.a"
		check(installed.is_file() and built_lib.is_file() and installed.read_bytes() == built_lib.read_bytes(),
			"  sh2eb-elf/lib/libjanus.a is Release's")
		# lib/ itself must be there, or the line below would hold for nothing.
		check(lib.is_dir() and not any((lib / c).exists() for c in MULTI_CONFIGS), "  and no lib/Debug or lib/Release")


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
		multi_ready = check(r.returncode == 0, "Multi-Config: configures", buildlog.command_failure(cmd, r))
		if multi_ready:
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
		if not args.no_build and multi_ready:
			multi_build(check, cmake, multi, base, env)
	except RuntimeError as e:
		check(False, "reading a .bin's commands", str(e))
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	print(f"{'PASS' if not check.failed else 'FAIL'}: crash_symbols_default, {check.failed} failed")
	return 1 if check.failed else 0


if __name__ == "__main__":
	sys.exit(main())
