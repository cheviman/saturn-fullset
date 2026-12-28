"""
Name:         sound_copy.py
Description:  The sound driver's copy into a stream's ring (#1136). Builds sdk/tests/sound_copy from a reference build
              of the sdk, reads the copy's loops in the sound driver it links, and runs its disc, whose 68000 compares
              the copy with what it should be at every alignment (sound_copy/ring_test.c).
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

The loops: a copy loop is moves to (An)+ and a dbf, nothing else. Clocks from the M68000 8-/16-/32-Bit Microprocessors
User's Manual (M68000UM): Tables 8-2 and 8-3, the moves; Table 8-9, a DBcc taken. The waits of sound RAM on the console
are not in them.

    py sdk/tests/sound_copy.py reference [--keep FOLDER] [emulator options]
    py sdk/tests/sound_copy.py --elf DRIVER.elf --objdump m68k-elf-objdump      the loops of one driver, no emulator
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "sound_copy"
DISC = "sound_copy"
# SDK discs reach their program around frame 855 with the US BIOS; the 68000 then takes a few seconds.
FRAMES = 3600
LAST_LINE = "done"

# M68000UM Table 8-2 (move.b, move.w) and 8-3 (move.l): (source, destination) to clocks.
CLOCKS = {
	("b", "(An)+"): 12, ("w", "(An)+"): 12, ("l", "(An)+"): 20,
	("b", "Dn"): 8, ("w", "Dn"): 8, ("l", "Dn"): 12,
}
DBF_TAKEN = 10		# Table 8-9
# What the ticket asks: a move and a dbra a sample.
MOST_PER_SAMPLE = 22.0
# The loops the driver must hold, each as (function, move, moves a turn): the unrolled ones.
NEEDED = (("ring_copy", "movel", 8), ("ring_copy", "moveb", 8), ("ring_zero", "movel", 8))
COPY_FUNCTIONS = ("ring_copy", "ring_zero")
# Loops in these that write memory and call nothing are copies of their own, outside the functions read above.
OTHER_FUNCTIONS = ("stream_copy", "stream_fill_step", "stream_service", "stream_fill_finish")


def functions(objdump, elf):
	"""name -> [(address, mnemonic, operands)] of objdump -d."""
	r = subprocess.run([objdump, "-d", "--no-show-raw-insn", str(elf)], capture_output=True, text=True)
	if r.returncode:
		raise sci_project.ProjectError(f"FAIL: objdump: {r.stderr.strip()}")
	found = {}
	here = None
	for line in r.stdout.splitlines():
		m = re.match(r"^[0-9a-f]+ <(.+)>:$", line)
		if m:
			# GCC's copies of a function (ring_copy.constprop.0) are the function.
			here = found.setdefault(m.group(1).split(".")[0], [])
			continue
		m = re.match(r"^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$", line)
		if m and here is not None:
			here.append((int(m.group(1), 16), m.group(2), m.group(3)))
	return found


def inner_loops(code):
	"""The instructions of each innermost loop: from a branch's target back to the branch."""
	spans = []
	for i, (address, mnemonic, operands) in enumerate(code):
		m = re.search(r"(?:^|,)([0-9a-f]+) <", operands)
		if m and mnemonic.startswith(("b", "db")) and mnemonic not in ("bsrs", "bsrw", "bsr"):
			target = int(m.group(1), 16)
			start = next((j for j, c in enumerate(code) if c[0] == target), None)
			if start is not None and start <= i:
				spans.append((start, i))
	# A branch back to an epilogue isn't a loop: what returns on the way doesn't come round.
	spans = [(a, b) for a, b in spans if not any(m == "rts" for _, m, _ in code[a:b + 1])]
	return [code[a:b + 1] for a, b in spans
		if not any((c, d) != (a, b) and a <= c and d <= b for c, d in spans)]


def text(loop):
	return "; ".join(f"{m} {o.split(' <')[0]}" for _, m, o in loop)


def move(mnemonic, operands):
	"""(size, source kind) of a move to (An)+, or None."""
	m = re.fullmatch(r"move([bwl])", mnemonic)
	ops = operands.split(",")
	if not m or len(ops) != 2 or not re.fullmatch(r"%(a[0-6]|fp)@\+", ops[1]):
		return None
	if re.fullmatch(r"%(a[0-6]|fp)@\+", ops[0]):
		return m.group(1), "(An)+"
	if re.fullmatch(r"%d[0-7]", ops[0]):
		return m.group(1), "Dn"
	return None


def check_loops(objdump, elf):
	results = []
	code = functions(objdump, elf)
	seen = set()
	for name in COPY_FUNCTIONS:
		if name not in code:
			results.append((f"the driver's {name}()", "there is none"))
			continue
		for loop in inner_loops(code[name]):
			body, last = loop[:-1], loop[-1]
			moves = [move(m, o) for _, m, o in body]
			if last[1] not in ("dbf", "dbra") or not body or None in moves or len(set(moves)) != 1:
				results.append((f"{name}: a loop of one move and a dbf", f"it is: {text(loop)}"))
				continue
			size, kind = moves[0]
			bytes_turn = len(body) * {"b": 1, "w": 2, "l": 4}[size]
			clocks = len(body) * CLOCKS[moves[0]] + DBF_TAKEN
			seen.add((name, f"move{size}", len(body)))
			# The one-move loops take a run's last bytes, a few a run: only the unrolled ones are its cost.
			if len(body) > 1:
				# Bytes are only ever an 8-bit sample's: a 16-bit one's addresses are even.
				widths = [(8, clocks / bytes_turn)] + ([] if size == "b" else [(16, 2 * clocks / bytes_turn)])
				costs = ", ".join(f"{cost:.2f} a sample of {bits} bits" for bits, cost in widths)
				results.append((f"{name}: {len(body)} move{size} from {kind} a turn, {clocks} clocks for {bytes_turn} "
					f"bytes: {costs}",
					None if max(cost for _, cost in widths) <= MOST_PER_SAMPLE else f"over {MOST_PER_SAMPLE}"))
	for needed in NEEDED:
		if needed not in seen:
			results.append((f"{needed[0]}: a loop of {needed[2]} {needed[1]} a turn", "there is none"))
	for name in OTHER_FUNCTIONS:
		for loop in inner_loops(code.get(name, [])):
			calls = any(m in ("jsr", "bsrs", "bsrw", "bsr") for _, m, _ in loop)
			writes = [o for _, m, o in loop if m.startswith("move") and re.search(r",%(a[0-7]|fp)@", o)
				and not o.endswith("%sp@-")]
			if writes and not calls:
				results.append((f"{name}: no copy loop of its own", f"{len(loop)} instructions a turn: {text(loop)}"))
	return results


def check_bytes(lines):
	said = [[int(n) for n in line.split()[1:]] for line in lines if line.split() and line.split()[0] == "copy"]
	if len(said) != 1:
		return [("the 68000's counts", "none: it stopped, or an address error stopped it")]
	cases, wrong, first, control = said[0]
	return [
		(f"{cases} copies on the 68000 as they should be", None if cases == CASES and wrong == 0
			else f"{wrong} of {cases} differ, the first is number {first}; {CASES} were due"),
		("control: a loop one sample late is seen at both widths", None if control == 2 else f"{control} of 2"),
	]


# ring_test.c's: 4 x 4 alignments of 73 + 11 lengths, a copy and a zero each, then 2 x 2 x 6 x 6 x 6 streams.
CASES = 16 * (73 + 11) * 2 + 2 * 2 * 6 * 6 * 6


def report(results):
	failed = 0
	for what, problem in results:
		if problem:
			failed += 1
			print(f"FAIL {what}: {problem}")
		else:
			print(f"ok   {what}")
	print(f"FAIL {failed} checks" if failed else "ok")
	return 1 if failed else 0


def main():
	parser = argparse.ArgumentParser(description="The sound driver's copy into a stream's ring (#1136).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--elf", help="only read the loops of this sound driver")
	parser.add_argument("--objdump", help="with --elf: m68k-elf-objdump")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if args.elf:
		if not args.objdump:
			parser.error("--elf needs --objdump")
		try:
			return report(check_loops(args.objdump, args.elf))
		except sci_project.ProjectError as e:
			print(e)
			return 1
	if not args.reference:
		parser.error("the reference build, or --elf")

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_copy.py: {e}")
		return 2
	print(f"emulator: {run}")

	base = sci_project.folder(args.keep, "janus-sound_copy-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		elf = base / "build" / f"{DISC}_sound_driver.m68k" / f"{DISC}_sound_driver.elf"
		toolchain = sci_project.read_cache(base / "build" / "CMakeCache.txt").get("SATURN_M68K_TOOLCHAIN")
		objdump = Path(toolchain) / "bin" / ("m68k-elf-objdump" + (".exe" if sys.platform == "win32" else ""))
		results = check_loops(str(objdump), elf)

		lines = sci_project.run_disc(run, base, DISC, FRAMES, until=LAST_LINE)
		if LAST_LINE not in lines:
			results.append((DISC, "it did not reach its end\n" + "\n".join(lines[-10:])))
		results += check_bytes(lines)
		return report(results)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
