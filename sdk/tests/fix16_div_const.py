"""
Name:         fix16_div_const.py
Description:  gamemath's fix16_div_const test (#1269). On the native emulator: the C and C++ functions of each divisor
              against fix16_div on the SH-2, the constants the header made of each divisor proved exact for every
              dividend by arithmetic, and the cycles beside fix16_div's. From the build's compile commands: no call to
              libgcc and no address of the division unit in either language at -O0, -Os and -O2, and a divisor that
              isn't a constant doesn't build. On the PC: every one of the 2^32 dividends of each divisor, and made-up
              divisors around changes of the quotient.
Version:      0.1.0
Created:      01-01-2027
Modified:     01-01-2027
Author:       Sebastian Toyos

The reference is external to fix16_div_const: fix16_div (the division unit) where the quotient fits, and Python's
integers for the proof. The proof: with m the divisor's magnitude and (M, s) the header's constants for it, the
magnitude's quotient is floor(n x M / 2^s); with e = M x m - 2^(s + 16), e >= 0 and n_max x e < gcd(65536, m) x 2^s
give floor(n x M / 2^s) = floor(n x 65536 / m) for every n from 0 to n_max = 2^31.

The control is --mutant, a copy of fix16.h whose reciprocals are rounded down and not up: the proof, the disc and the
PC's dividends must each fail.

    py sdk/tests/fix16_div_const.py [reference] [--discs DIR] [--keep FOLDER] [--no-every] [--mutant] [emulator options]
"""

import argparse
import json
import math
import os
import random
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

import framecheck
import host_gamemath
import sci_project

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "fix16_div_const"
HEADER = HERE.parent / "janus" / "libjanus" / "gamemath" / "gamemath" / "fix16.h"

# SDK discs reach their program near frame 855; the dividends take some seconds more.
FRAMES = 3600
LAST_LINE = "done"
LEVELS = ("-O0", "-Os", "-O2")
# The cases of refused.c and refused_cxx.cxx that mustn't build; case 0 of each must.
REFUSED = (("refused.c", 4), ("refused_cxx.cxx", 4))
MESSAGES = ("fix16_div_const: the divisor", "constant")
# The SH-2's on-chip registers from H'FFFFFE00, the division unit's among them at H'FFFFFF00 to H'FFFFFF3F (SH7604
# Hardware Manual 10.2, p.286), as the assembler writes a literal that reaches one: GCC keeps a base at or near them
# and adds the rest (at -O0 H'FFFFFE00 and 252 more, at -O2 H'FFFFFEFC and a displacement). The test's functions
# reach no on-chip register at all, so no literal of theirs may lie there.
DIVU_FIRST, DIVU_LAST = -0x200, -0xC1
N_MAX = 1 << 31
RANDOM_COUNT = 400
RANDOM_SEED = 1269

# The mutant's two changes: each reciprocal rounded down.
MUTANTS = (
	("+ __FIX16_DC_ODD(D) - 1U) / __FIX16_DC_ODD(D)))", ") / __FIX16_DC_ODD(D)))"),
	("/ __FIX16_DC_ODD(D))) + 1U)", "/ __FIX16_DC_ODD(D))) + 0U)"),
)

problems = []


def check(passed, what):
	print(f"{'ok  ' if passed else 'FAIL'} {what}")
	if not passed:
		problems.append(what)


def signed(word):
	return word - (1 << 32) if word & 0x80000000 else word


def constants(fields):
	"""(M, s, path) of a "k" line: the header's choice among its four, as __FIX16_DC_MAG makes it."""
	divisor = signed(int(fields[0], 16))
	k, odd, p, length = (int(f) for f in fields[1:5])
	m3, i, high, low = (int(f, 16) for f in fields[5:9])
	m = abs(divisor)
	if odd == 1:
		return m, 1 << (16 - k), 0, 1
	if odd & (odd - 1) == 0:
		return m, 1, odd.bit_length() - 1, 2
	if p == 1:
		return m, m3, 32 + length - 1, 3
	return m, (i << 64) | (high << 32) | low, 64, 4


def proof(name, m, multiplier, shift, path):
	e = multiplier * m - (1 << (shift + 16))
	bound = math.gcd(65536, m) << shift
	check(e >= 0 and N_MAX * e < bound,
		f"{name}: by arithmetic, form {path}, M {multiplier:#x} >> {shift} is exact for every dividend "
		f"(e = {e:#x}, 2^31 e / bound = {(N_MAX * e) / bound:.6f})")


def disc(lines):
	keys, results, shown, ticks = {}, {}, [], {}
	for line in lines:
		fields = line.split()
		if not fields:
			continue
		if fields[0] == "k":
			keys[fields[1]] = constants(fields[2:]) + (signed(int(fields[2], 16)),)
		elif fields[0] == "r":
			results[fields[1]] = [int(f) for f in fields[2:]]
		elif fields[0] in ("x", "w"):
			shown.append(fields)
		elif fields[0] == "t":
			ticks[fields[1]] = (int(fields[2]), int(fields[3]))

	names = re.findall(r"^\tDIVISOR\((\w+),", (PROJECT / "divisors.h").read_text(), re.M)
	check(sorted(keys) == sorted(names) and sorted(results) == sorted(names),
		f"the disc printed each of the {len(names)} divisors")
	for name in names:
		if name not in keys or name not in results:
			continue
		m, multiplier, shift, path, divisor = keys[name]
		proof(name, m, multiplier, shift, path)
		tested, fit, wrong_c, wrong_cxx = results[name]
		check(wrong_c == 0 and wrong_cxx == 0 and tested > 10000,
			f"{name} ({divisor / 65536:g}) on the SH-2: {tested} dividends, {fit} of them fit: "
			f"{wrong_c} wrong in C, {wrong_cxx} in C++")

	for fields in shown:
		name, dividend, got = fields[1], signed(int(fields[2], 16)), int(fields[3], 16)
		if fields[0] == "x":
			print(f"     wrong: {' '.join(fields)}")
			continue
		divisor = keys[name][4]
		exact = abs(dividend * 65536) // abs(divisor)
		exact = -exact if (dividend < 0) != (divisor < 0) else exact
		check(got == exact & 0xFFFFFFFF and not -N_MAX <= exact < N_MAX,
			f"{name}: {dividend / 65536:g} by {divisor / 65536:g} doesn't fit and gives the low 32 bits "
			f"of the quotient, {got:08X}")

	report_cycles(ticks, names)


def report_cycles(ticks, names):
	need = ["empty", "fix16_div", "read_at_once", "read_after_nops", *names]
	if any(n not in ticks for n in need):
		check(False, f"the disc printed its {len(need)} timings")
		return
	divisors = {0: 8, 1: 32, 2: 128}
	calls, nops = 1000, 48
	cycles = {n: ticks[n][1] * divisors[ticks[n][0]] / calls for n in need}
	base = cycles["empty"]
	print("cycles a call beyond an empty call (the emulator's):")
	print(f"     fix16_div (by 3.0, the division unit): {cycles['fix16_div'] - base:.1f}")
	for n in names:
		print(f"     {n}: {cycles[n] - base:.1f}")
	# A read that waits the unit's 39 cycles leaves the nops inside them: the two differ by nops - 39 or so. One
	# that doesn't wait differs by the nops.
	difference = cycles["read_after_nops"] - cycles["read_at_once"]
	waited = nops - difference
	print(f"     a read of the unit right after its start waits {waited:.1f} cycles ({difference:.1f} more with "
		f"{nops} nops between)")
	if waited < 30:
		# saturn-chevoz#217: nothing to compare fix16_div's figure with until the emulator holds the read
		print("     the emulator doesn't charge the division unit's 39 cycles (saturn-chevoz#217): fix16_div's figure "
			"above is less than the console's, by up to the 39")
		return
	check(all(cycles[n] < cycles["fix16_div"] for n in names),
		"fix16_div_const takes fewer cycles than fix16_div by every divisor")


def flags_of(build, source):
	"""The compiler and flags the build used for source, without its optimization, output and -flto."""
	for entry in json.loads((build / "compile_commands.json").read_text()):
		if Path(entry["file"]).name == source:
			# Windows's paths have backslashes, which shlex would take for escapes
			command = entry.get("command", "")
			command = command.replace("\\", "/") if os.name == "nt" else command
			words = entry.get("arguments") or shlex.split(command)
			out, skip = [], False
			for word in words:
				if skip:
					skip = False
				elif word in ("-o", "-MF", "-MT", "-MQ"):
					skip = True
				elif not (word.startswith(("-O", "-flto", "-ffat-lto", "-save-temps", "-g")) or word in ("-c", "-MD", "-MMD")
						or Path(word).name == source):
					out.append(word)
			# The code itself, not the link-time form of it, and no debug data among its words
			return [*out, "-fno-lto", "-g0"]
	raise sci_project.ProjectError(f"FAIL: {source} is not in {build}/compile_commands.json")


def compile_one(build, like, source, out, extra):
	command = [*flags_of(build, like), *extra, str(source), "-o", str(out)]
	return subprocess.run(command, capture_output=True, text=True, cwd=build)


def nm_of(build):
	return re.sub(r"(gcc|cc)(\.exe)?$", r"nm\2", flags_of(build, "shapes.c")[0])


def object_code(build, base):
	nm = nm_of(build)
	work = base / "read"
	work.mkdir(exist_ok=True)
	# control.c first: a reading that finds nothing there proves nothing of the others
	for source, like in (("control.c", "shapes.c"), ("shapes.c", "shapes.c"), ("shapes_cxx.cxx", "shapes_cxx.cxx")):
		for level in LEVELS:
			stem = work / f"{Path(source).stem}{level}"
			found = []
			for kind, out in (("-S", stem.with_suffix(".s")), ("-c", stem.with_suffix(".o"))):
				r = compile_one(build, like, PROJECT / source, out, [level, kind, f"-I{PROJECT}"])
				if r.returncode:
					check(False, f"{source} {level} builds: {r.stderr[-2000:]}")
					return
			text = stem.with_suffix(".s").read_text()
			literals = [int(v) for v in re.findall(r"^\s*\.(?:long|short|word)\s+(-?\d+)\s*$", text, re.M)]
			unit = [v for v in literals if DIVU_FIRST <= signed(v & 0xFFFFFFFF) <= DIVU_LAST]
			r = subprocess.run([nm, "-u", str(stem.with_suffix(".o"))], capture_output=True, text=True)
			outside = r.stdout.split()[1::2]
			found = sorted(set(outside))
			if r.returncode:
				check(False, f"{nm} -u: {r.stderr}")
			if source == "control.c":
				check(any("div" in s for s in found) and bool(unit),
					f"the control at {level}: the reading finds its libgcc call ({found}) and its division unit")
			else:
				check(not found and not unit,
					f"{source} {level}: no call outside it, libgcc's or any ({found}), and no address of the "
					f"division unit ({unit})")


def refusals(build, base):
	work = base / "read"
	for source, count in REFUSED:
		like = "shapes_cxx.cxx" if source.endswith(".cxx") else "shapes.c"
		for level in LEVELS:
			for case in range(count + 1):
				r = compile_one(build, like, PROJECT / source, work / "refused.o",
					[level, "-c", f"-DREFUSED_CASE={case}"])
				if case == 0:
					check(r.returncode == 0, f"{source} {level} case 0, a constant, builds {r.stderr[-1000:]}")
					continue
				# A const variable of the function is a constant GCC knows when it optimizes, though C doesn't call
				# it one: it builds then, and must be as clean as any other
				if source == "refused.c" and case == 3 and level != "-O0":
					r2 = subprocess.run([nm_of(build), "-u", str(work / "refused.o")], capture_output=True, text=True)
					check(r.returncode == 0 and r2.returncode == 0 and not r2.stdout.split(),
						f"{source} {level} case {case}, a const variable GCC knows, builds with no call outside it")
					continue
				errors = [line for line in r.stderr.splitlines() if "error" in line]
				check(r.returncode != 0 and any(m in line for line in errors for m in MESSAGES),
					f"{source} {level} case {case} doesn't build: "
					f"{errors[0].split('error:')[-1].strip() if errors else 'no error'}")


def every(base, header_folder, whole):
	"""every.c on the PC."""
	cc = os.environ.get("CC") or shutil.which("gcc") or shutil.which("cc")
	if not cc and Path("D:/msys64/mingw64/bin/gcc.exe").is_file():
		cc = "D:/msys64/mingw64/bin/gcc.exe"
	if not cc:
		check(False, "a compiler for the PC (gcc or cc on PATH, or CC)")
		return
	env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ["PATH"])
	work = base / "every"
	work.mkdir(exist_ok=True)
	pick = random.Random(RANDOM_SEED)
	raws = []
	while len(raws) < RANDOM_COUNT:
		# Every size of divisor, of either sign, one in four whole
		raw = pick.getrandbits(pick.randint(1, 31)) | 1
		raw = (raw << 16) & 0x7FFFFFFF if len(raws) % 4 == 0 else raw
		if raw:
			raws.append(-raw if pick.random() < 0.5 else raw)
	(work / "random.h").write_text("#define RANDOM_DIVISORS(DIVISOR) \\\n" +
		" \\\n".join(f"\tDIVISOR(r{i}, {raw}LL)" for i, raw in enumerate(raws)) + "\n")
	exe = work / ("every.exe" if os.name == "nt" else "every")
	gamemath = HEADER.parent.parent
	# header_folder, the mutant's, comes before the SDK's own
	first = ["-I", str(header_folder)] if header_folder else []
	command = [cc, "-std=gnu11", "-O2", "-fopenmp", "-Wall", "-Werror", *first, *host_gamemath.flags(gamemath),
		"-I", str(work), "-I", str(PROJECT), str(PROJECT / "every.c"), "-o", str(exe)]
	r = subprocess.run(command, capture_output=True, text=True, env=env)
	if r.returncode and "openmp" in r.stderr.lower():
		# Apple's clang has no OpenMP: one thread
		command.remove("-fopenmp")
		command.insert(1, "-Wno-unknown-pragmas")
		r = subprocess.run(command, capture_output=True, text=True, env=env)
	if r.returncode:
		check(False, f"every.c builds for the PC:\n{r.stderr[-3000:]}")
		return
	env["OMP_NUM_THREADS"] = str(min(16, os.cpu_count() or 1))
	r = subprocess.run([str(exe), *([] if whole else ["random"])], capture_output=True, text=True, env=env)
	lines = [line.split() for line in r.stdout.splitlines()]
	for fields in lines:
		if fields[0] == "random":
			check(fields[2] == "0", f"on the PC, {fields[1]} made-up divisors around changes of the quotient: "
				f"{fields[2]} wrong")
		elif not fields[0].startswith("r") or not fields[0][1:].isdigit():
			check(fields[2] == "0", f"on the PC, {fields[0]}: {fields[1]} dividends, {fields[2]} wrong"
				+ (f", the first {fields[3]}" if fields[2] != "0" else ""))
	if not lines or lines[-1][0] != "random":
		check(False, f"every.c ran to its end (exit {r.returncode}) {r.stderr[-1000:]}")


def main():
	parser = argparse.ArgumentParser(description="gamemath's fix16_div_const test (#1269).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR/build and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--no-every", action="store_true", help="leave out the 2^32 dividends of each divisor")
	parser.add_argument("--mutant", action="store_true", help="the control: reciprocals rounded down, which must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_div_const.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_div_const.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-fix16_div_const-")
	try:
		_, entries = sci_project.sdk_folder(args.reference)
		header_folder = None
		extra = ["-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"]
		if args.mutant:
			header_folder = base / "mutant"
			# The headers it includes beside it, for CMake's own trial builds, which have no folder of Janus's
			shutil.copytree(HEADER.parent, header_folder / "gamemath", dirs_exist_ok=True)
			text = HEADER.read_text()
			for old, new in MUTANTS:
				assert text.count(old) == 1, old
				text = text.replace(old, new)
			(header_folder / "gamemath" / "fix16.h").write_text(text)
			# Before the SDK's own, which the disc's target gets from its libraries
			# Janus's own headers, whose sys/cdefs.h fix16.h takes
			janus = Path(entries["SATURN_TOOLCHAIN"]) / "sh2eb-elf" / "include" / "janus"
			# Included before each source, so that the SDK's own fix16.h, whose folder comes first on the command line,
			# finds its guard taken. CMake takes CFLAGS and CXXFLAGS beside the toolchain's when it configures
			os.environ["CFLAGS"] = os.environ["CXXFLAGS"] = \
				f"-I{header_folder.as_posix()} -I{janus.as_posix()} -include {(header_folder / 'gamemath' / 'fix16.h').as_posix()}"
		if args.discs:
			project_base = Path(args.discs).resolve()
		else:
			sci_project.build(entries, PROJECT, base, extra)
			project_base = base
		lines = sci_project.run_disc(run, project_base, "fix16_div_const", FRAMES, until=LAST_LINE)
		check(LAST_LINE in lines, "the program reached its end")
		disc(lines)
		if not args.mutant:
			object_code(project_base / "build", base)
			refusals(project_base / "build", base)
		every(base, header_folder, not args.no_every)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)

	if problems:
		print(f"FAIL {len(problems)}")
		return 1
	print("ok")
	return 0


if __name__ == "__main__":
	sys.exit(main())
