#!/usr/bin/env python3
"""
Name:         satsym_order.py
Description:  Checks satsym order (#703) on a map and a trace made here, whose fewest misses are known by arithmetic.
Version:      0.2.0
Created:      24-12-2026
Modified:     29-12-2026 (0.2.0: the slave's traces, their weights, overlays and purges)
Author:       Sebastian Toyos

    py tools/tests/satsym_order.py <satsym>

The program: 5 functions of 256 bytes a loop runs one after another, linked 1 KB apart with 4 the frame doesn't run
between each two. All 5 fall on the same 16 of the cache's 64 lines a way (SH7604 manual 8.1.1: 4 ways of 1 KB), which
hold 4 of them: least recently used and in turn, every line misses every time round, 80 a turn. Together they are
1,280 bytes, so the cache holds them all and only the first turn misses: 80 in all.

The counter-checks: with --functions 4 the fifth stays where it was; a trace of data at the same addresses as the
functions' code moves with them; and a map with the functions together already gives as many misses as the order.

The slave's: each trace runs in a cache of its own, so the same trace given as the master's and the slave's misses as
much in each; a weight of N is the same as the trace N times. A purge empties the cache: with one a turn every line
misses every turn however the functions lie. An overlay's functions move within its section, and go to its own file.
"""

import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

START = 0x06005000
SIZE = 256
HOT = 5
APART = 1024
TURNS = 50
LINE = 16
# GCC's names: a copy whose count another function can change, and two functions that differ only in it
NAMES = ["_draw", "_clip.lto_priv.3", "_init.lto_priv.0", "_init.lto_priv.1", "memcpy"]
WRITTEN = [".text._draw", ".text._clip.lto_priv.*", ".text._init.lto_priv.0", ".text._init.lto_priv.1", ".text.memcpy"]

failed = 0


def check(what, got, want):
	global failed
	ok = got == want
	failed += not ok
	print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {got}, not {want}"))


def map_text(sections, discarded=""):
	"""ld's map of (name, address, size), a long name's numbers on the next line as ld has them."""
	lines = ["Discarded input sections", "", f" .text.{discarded or 'gone'}  0x00000000  0x40 a.o", "",
		"Linker script and memory map", "", ".text           0x06004000  0x4000", " *(.text)"]
	for name, address, size in sections:
		first = f" .text.{name}"
		numbers = f"0x{address:08x}  0x{size:x} a.o"
		lines += [f"{first:<16}{numbers}"] if len(first) < 16 else [first, " " * 16 + numbers]
	return "\n".join(lines) + "\n"


def run(satsym, folder, text, trace, *extra):
	(folder / "p.map").write_text(text, encoding="utf-8", newline="\n")
	(folder / "p.trace").write_bytes(struct.pack(f">{len(trace)}I", *trace))
	out = folder / "p.order"
	r = subprocess.run([satsym, "order", str(folder / "p.map"), str(folder / "p.trace"), "--out", str(out), *extra],
		capture_output=True, text=True)
	misses = [(int(a), int(b)) for a, b in re.findall(r"(\d+) fetches and (\d+) reads miss", r.stdout)]
	return r, misses, out.read_text(encoding="utf-8") if r.returncode == 0 else ""


def loop(addresses, data=0):
	return [a + o | data for _ in range(TURNS) for a in addresses for o in range(0, SIZE, 4)]


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	satsym = str(Path(sys.argv[1]).resolve())
	lines = SIZE // LINE
	at = [START + i * APART for i in range(HOT)]
	cold = [(f"cold{i}_{k}", a + (k + 1) * SIZE, SIZE) for i, a in enumerate(at) for k in range(APART // SIZE - 1)]
	apart = map_text([*zip(NAMES, at, [SIZE] * HOT), *cold], NAMES[0])
	with tempfile.TemporaryDirectory() as temporary:
		folder = Path(temporary)
		r, misses, order = run(satsym, folder, apart, loop(at))
		check("apart, every line misses every turn; together, once", misses,
			[(HOT * lines * TURNS, 0), (HOT * lines, 0)])
		written = re.findall(r"^  \*\((.*)\)$", order, re.M)
		check(".text first, then the five functions", (written[:1], sorted(written[1:])), ([".text"], sorted(WRITTEN)))
		check("no cold function is named", "cold" in order, False)

		check("the same file again", run(satsym, folder, apart, loop(at))[2], order)

		_, misses, order = run(satsym, folder, apart, loop(at, 1))
		check("a function's literals move with it", misses, [(0, HOT * lines * TURNS), (0, HOT * lines)])

		_, _, order = run(satsym, folder, apart, loop(at), "--functions", "2")
		check("--functions 2 names two", len(re.findall(r"^  \*\(\.text\.", order, re.M)), 2)

		near = [START + i * SIZE for i in range(HOT)]
		_, misses, _ = run(satsym, folder, map_text([*zip(NAMES, near, [SIZE] * HOT)]), loop(near))
		check("together already: nothing to gain", misses, [(HOT * lines, 0)] * 2)

		# What isn't a function's stays: work RAM read between the functions, 5 blocks on the same lines
		heap = [0x06080000 + i * APART for i in range(HOT)]
		_, misses, _ = run(satsym, folder, apart, loop(at)[:SIZE // 4] + loop(heap, 1))
		check("data of no function stays where it is", [m[1] for m in misses], [HOT * lines * TURNS] * 2)

		(folder / "s.trace").write_bytes(struct.pack(f">{len(loop(at))}I", *loop(at)))
		slave = ("--slave", str(folder / "s.trace"))
		_, misses, _ = run(satsym, folder, apart, loop(at), *slave)
		check("the slave's trace has a cache of its own", misses, [(HOT * lines * TURNS, 0)] * 2 + [(HOT * lines, 0)] * 2)
		heap_slave = ("--slave", str(folder / "h.trace"))
		(folder / "h.trace").write_bytes(struct.pack(f">{len(loop(heap, 1))}I", *loop(heap, 1)))
		weighted = run(satsym, folder, apart, loop(at), *heap_slave, "--slave-weight", "3")[2]
		thrice = run(satsym, folder, apart, loop(at), str(folder / "h.trace"), str(folder / "h.trace"),
			str(folder / "h.trace"))[2]
		check("a slave's weight of 3 is its trace 3 times", weighted == thrice and weighted != "", True)

		purged = [w for _ in range(TURNS) for w in [2, *[a + o for a in at for o in range(0, SIZE, 4)]]]
		_, misses, _ = run(satsym, folder, apart, purged)
		check("a purge a turn: every line misses every turn, however they lie", misses,
			[(HOT * lines * TURNS, 0)] * 2)

		region = 0x06080000
		there = [region + i * APART for i in range(HOT)]
		cold_there = [(f"cold{i}_{k}", a + (k + 1) * SIZE, SIZE) for i, a in enumerate(there) for k in range(APART // SIZE - 1)]
		both = map_text([*zip(NAMES, at, [SIZE] * HOT), *cold]) + "".join(
			f" .overlay.{ovl}.text.{name}\n                0x{a:08x}  0x{size:x} a.o\n"
			for ovl in ("ALPHA", "BETA") for name, a, size in [*zip(NAMES, there, [SIZE] * HOT), *cold_there])
		(folder / "a.order").unlink(missing_ok=True)
		r, misses, order = run(satsym, folder, both, loop(there), "--overlay", "ALPHA", str(folder / "a.order"))
		check("an overlay's functions: apart every turn, together once", misses,
			[(HOT * lines * TURNS, 0), (HOT * lines, 0)])
		overlay = (folder / "a.order").read_text(encoding="utf-8") if (folder / "a.order").is_file() else ""
		check("its file has its functions alone",
			sorted(re.findall(r"^  \*\(\.overlay\.ALPHA(\.text\..*)\)$", overlay, re.M)), sorted(WRITTEN))
		check("no line of its file is a statement", "{" in overlay, False)
		check("the program's file names none of them", ".overlay." in order, False)
		_, misses, _ = run(satsym, folder, both, loop(at) + loop(there))
		check("control: with no --overlay the region's addresses stay", misses,
			[(2 * HOT * lines * TURNS, 0), (HOT * lines + HOT * lines * TURNS, 0)])
		check("two overlays of one region can't both have run", run(satsym, folder, both, loop(there), "--overlay",
			"ALPHA", str(folder / "a.order"), "--overlay", "BETA", str(folder / "b.order"))[0].returncode, 1)
		check("an overlay that isn't there", run(satsym, folder, both, loop(there), "--overlay", "GAMMA",
			str(folder / "g.order"))[0].returncode, 1)

		check("a trace that isn't whole longwords", (folder / "odd").write_bytes(b"12345") and
			subprocess.run([satsym, "order", str(folder / "p.map"), str(folder / "odd"), "--out", str(folder / "x")],
				capture_output=True).returncode, 1)
		check("a file that isn't a map", run(satsym, folder, "nothing\n", loop(at))[0].returncode, 1)
		check("no trace is a wrong usage", subprocess.run([satsym, "order", str(folder / "p.map"), "--out", "x"],
			capture_output=True).returncode, 2)
	print("FAIL" if failed else "PASS")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
