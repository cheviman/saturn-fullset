#!/usr/bin/env python3
"""
Name:         bench.py
Description:  The benchmark (#698): runs the bench disc (sdk/tests/bench), five fixed scenes, on the native headless and
              prints a table a run: each SH-2's time, the VDP1's, commands, faces, uploads and memory a frame. With two
              builds it runs them A B B A over several placements of their functions and says what changed, by how much,
              with the sign of every pair, and whether the pictures are the same.
Version:      0.2.0
Created:      24-12-2026
Modified:     24-12-2026 (0.2.0: --function-order, #703)
Author:       Sebastian Toyos

    py sdk/tests/bench.py build/sdk                              # one build's table
    py sdk/tests/bench.py build/sdk --save build/bench/before    # keep its discs before a change ...
    py sdk/tests/bench.py build/bench/before build/sdk           # ... and measure the change against them
    py sdk/tests/bench.py build/sdk --define render.c:NAME=1     # the same build, B with a source's define changed
    py sdk/tests/bench.py build/sdk --function-order F           # the same build, B with a function order (#703)
    py sdk/tests/bench.py build/sdk --control                    # B is A with a loop in every frame; must say slower
    py sdk/tests/bench.py build/sdk build/sdk                    # A against itself; must say no difference
    py sdk/tests/bench.py build/sdk --scene cpu --scene mixed    # some scenes: quicker (with --save too, the same ones)
    py sdk/tests/bench.py build/sdk --baseline check             # this build against the committed baseline

A side is an SDK's build folder (with the target bench_disc built), a folder --save wrote, or a .cue.

Why placements: where the linker puts two functions that call each other moves a program's time by some per cent
(#880), so one link of each side compares addresses as much as code. Each side is linked --orders times
(sdk/tests/placement.py), the k-th with its functions in the k-th order, which sorts them by a hash of their names: two
versions of the code get the same order but for the functions only one has. Order 0 is the linker's own. The native
counts cycles, so the same disc gives the same figures every run however loaded the machine is; what spreads is the
placement and, on the disc, the scene's start in the field (BENCH_PASSES passes).

A figure is its mean over a scene's 64 frames; its samples are the orders by the passes. The table has each side's
median with its least and most, and the difference of each pair of the same order (the mean of its passes): their median
and how many pairs went up and down. A change is called slower or faster when every order says so and the median is over
0.05 % and over what the passes of one disc differ by; everything else is "no difference". Orders that differ only by
chance agree all four one time in 8, so a small change (under a per cent) is asked with --orders 8, where it is 1 in 128.

The pictures: the native's --frame-hashes of each scene's 64 frames, in their order, one a picture whatever the fields
it stayed. They differ when a change draws something else: that is wanted or a bug, the program can't say which.
"""

import argparse
import concurrent.futures
import hashlib
import json
import re
import shutil
import statistics
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import audio_codecs                                                                     # noqa: E402
import framecheck                                                                       # noqa: E402
import placement                                                                        # noqa: E402

TARGET = "tests/bench/bench"
HEADER = HERE / "bench" / "bench.h"
BASELINE = HERE / "bench" / "baseline.json"
SCENES = ("cpu", "fill", "mixed", "texture", "load")
DRAWN = SCENES[:4]
LOAD_FILES = ("SPR4", "SPR8", "SPR16", "TIL4", "TIL8", "PCM8", "PCM16", "MESH", "TITLE", "WATER", "VOICE")
DONE_LINE = "bench: done"
# The disc ends about field 2350 of the native, the BIOS included; one that is not done by then has hung, or is a build
# slowed far past the control's.
FRAMES = 9000
JOBS = 4
ORDERS = 4
# The control's loop: 5 cycles a turn, 1.75 ms a frame or a file.
SLOW_TURNS = 10000
# cpu_perf_clock_t's two clocks, Hz: NTSC's (315 / 88 MHz * 8 and * 7.5) in 352 and 320 dots a line (bus_timing.py).
CLOCK_HZ = {0: 26846591, 1: 28636364}
TICK_CYCLES = 8
# Under this share of a figure a difference is called none.
DIFFERENCE_MIN = 0.0005

LIMITS = (
	"The SCU DSP's programs take no time (#602): nothing here uses it, so a version that does looks better than it is.",
	"The VDP1's drawing times are not the console's (#607): read VDP1 and FIELDS between builds, not as the console's.",
	"Both SH-2s' misses of their caches on the same bus at once aren't charged (cheviman/saturn-chevoz#227): a scene "
	"split between them is slower on the console than here.",
)

# A drawn scene's figures: name, the row's word, unit, and whether less is better (None: it says what was drawn).
FIGURES = (
	("draw", "ROW_MASTER", "ms", True),
	("work", "ROW_WORK", "ms", True),
	("slave", "ROW_SLAVE", "ms", True),
	("vdp1", "ROW_VDP1", "ms", True),
	("fields", "ROW_FIELDS", "", True),
	("commands", "ROW_COMMANDS", "", None),
	("faces", "ROW_FACES", "", None),
	("upload", "ROW_UPLOADED", "KB", True),
)
SUMS = (("vram", "SUM_VRAM", "KB", True), ("heap", "SUM_HEAP", "KB", True), ("lwram", "SUM_LWRAM", "KB", True))


class Record:
	"""What a run left: the figures of every pass, and the scenes' pictures."""

	def __init__(self, vram, h, hashes=None):
		word = lambda at: struct.unpack_from(">I", vram, h["BENCH_RECORD_OFFSET"] + at * 4)[0]
		if word(h["BENCH_W_MAGIC"]) != h["BENCH_MAGIC"] or word(h["BENCH_W_DONE"]) != h["BENCH_DONE"]:
			raise ValueError("no finished record in VDP2 VRAM")
		if word(h["BENCH_W_VERSION"]) != h["BENCH_VERSION"]:
			raise ValueError(f"the disc is of version {word(h['BENCH_W_VERSION'])} of the benchmark, and bench.h of "
				f"{h['BENCH_VERSION']}")
		self.program = f"{word(h['BENCH_W_PROGRAM_HASH']):08X}"
		self.program_size = word(h["BENCH_W_PROGRAM_SIZE"])
		self.errors = word(h["BENCH_W_ERRORS"])
		self.scenes = [s for i, s in enumerate(SCENES) if word(h["BENCH_W_SCENES"]) & (1 << i)]
		self.unknown = 0	# the frames whose VDP1 time libmeter couldn't tell exactly
		tick_ms = (TICK_CYCLES << (2 * word(h["BENCH_W_CLOCK_DIV"]))) * 1000 / CLOCK_HZ[word(h["BENCH_W_CLOCK"])]
		scale = {"ms": tick_ms, "KB": 1 / 1024, "": 1}
		self.figures = {}	# (scene, figure) -> a value a pass
		self.pictures = {}	# scene -> a tuple of hashes a pass
		self.hashes = {}	# file -> the bytes' hash
		frames = h["BENCH_FRAMES"]
		for p in range(h["BENCH_PASSES"]):
			for i, scene in enumerate(SCENES):
				if scene not in self.scenes:
					continue
				at = p * h["BENCH_SCENES"] + i
				total = lambda name: word(h["BENCH_W_SUMS"] + at * h["BENCH_SUM_WORDS"] + h["BENCH_" + name])
				row = lambda r, name: word(h["BENCH_W_ROWS"] + (at * frames + r) * h["BENCH_ROW_WORDS"] + h["BENCH_" + name])
				put = lambda name, value: self.figures.setdefault((scene, name), []).append(value)
				if scene == "load":
					ms = [row(f, "LOAD_TICKS") * tick_ms for f in range(h["BENCH_LOAD_FILES"])]
					put("total", sum(ms))
					for f, name in enumerate(LOAD_FILES):
						put(name, ms[f])
						self.hashes[name] = row(f, "LOAD_HASH")
					continue
				for name, field, unit, _ in FIGURES:
					values = [row(r, field) for r in range(frames)]
					if name == "vdp1":
						self.unknown += sum(v >> h["BENCH_VDP1_MARK_SHIFT"] != h["BENCH_VDP1_MARK_EXACT"] for v in values)
						values = [v & h["BENCH_VDP1_TICKS_MASK"] for v in values]
					put(name, sum(values) / frames * scale[unit])
				for name, field, unit, _ in SUMS:
					put(name, total(field) * scale[unit])
				if hashes:
					# BENCH_W_FIELD counted the last frame's V blank, so a field's frame is as far from the last one.
					# The scene's own pictures are the last BENCH_FRAMES different ones up to its end.
					last = max(hashes) - (word(h["BENCH_W_FIELD"]) - total("SUM_LAST_FIELD"))
					first = max(hashes) - (word(h["BENCH_W_FIELD"]) - total("SUM_FIRST_FIELD"))
					seen = []
					for frame in range(first, last + 1):
						if not seen or seen[-1] != hashes[frame]:
							seen.append(hashes[frame])
					self.pictures.setdefault(scene, []).append(tuple(seen[-frames:]))


class Side:
	"""One of the two things compared: its discs, by order."""

	def __init__(self, label, source, args, folder, defines, function_order=None):
		self.label = label
		self.discs = []
		self.about = {"defines": [":".join(d) for d in defines]}
		source = Path(source)
		if source.suffix == ".cue":
			if defines or args.scene or function_order:
				raise ValueError(f"{source}: a disc alone can't be built again with a define, an order or fewer scenes")
			self.discs = [source.resolve()]
		elif (source / "bench.json").is_file():
			saved = json.loads((source / "bench.json").read_text(encoding="utf-8"))
			if defines or function_order:
				raise ValueError(f"{source}: --save's discs can't be built again: give the option with --save")
			if sorted(args.scene or SCENES) != sorted(saved["scenes"]):
				raise ValueError(f"{source}: saved with the scenes {' '.join(saved['scenes'])}: give the same --scene")
			self.about = saved["about"]
			self.discs = [(source / name).resolve() for name in saved["discs"]]
		else:
			disc = placement.Disc(source, TARGET)
			self.about |= build_about(source, disc)
			if function_order:
				disc.put_first(function_order)
				self.about["function order"] = Path(function_order).name
			if args.scene:
				defines = [*defines, ("main.c", f"BENCH_RUN={sum(1 << SCENES.index(s) for s in args.scene)}")]
			for k in range(args.orders):
				out = folder / f"order{k}"
				shutil.rmtree(out, ignore_errors=True)
				# The load scene's files, which the disc's commands pack: placement.py's folder has only what they make.
				shutil.copytree(disc.folder / "asset_files", out / "asset_files")
				self.discs.append(placement.build(disc, out, 0, defines, order=stable_order(disc, k)))
			(folder / "bench.json").write_text(json.dumps({"about": self.about, "scenes": args.scene or SCENES,
				"discs": [d.relative_to(folder.resolve()).as_posix() for d in self.discs]}, indent="\t") + "\n",
				encoding="utf-8", newline="\n")
		self.records = [None] * len(self.discs)


def stable_order(disc, k):
	"""The k-th order of the disc's functions; None for 0, the linker's own. GCC's suffixes (.constprop.0, .lto_priv.3)
	are its count of the copies it made, so they don't move a function's place."""
	if k == 0:
		return None
	key = lambda name: (hashlib.sha256(f"{k}:{name.split('.')[0]}".encode()).hexdigest(), name)
	return sorted(disc.functions(), key=key)


def git(folder, *words):
	r = subprocess.run(["git", "-C", str(folder), *words], capture_output=True, text=True)
	return r.stdout.strip() if r.returncode == 0 else ""


def build_about(build, disc):
	"""The build's revision and the options main.c is compiled with. The revision is the source tree's now, a + for
	changes on it: build it first."""
	cache = (Path(build) / "CMakeCache.txt").read_text(encoding="utf-8")
	value = lambda name: (re.search(rf"^{name}:\w+=(.*)$", cache, re.M) or [None, ""])[1]
	source = value("CMAKE_HOME_DIRECTORY")
	return {
		"revision": git(source, "rev-parse", "--short=9", "HEAD") + ("+" if git(source, "status", "--porcelain", "-uno") else ""),
		"type": value("CMAKE_BUILD_TYPE"),
		"flags": " ".join(dict.fromkeys(re.findall(r"(?<=\s)-(?:O\w*|m\S+|f(?:no-)?lto\S*)(?=\s)",
			next(c for c in disc.compiles if c.replace("\\", "/").endswith("bench/main.c"))))),
	}


def run_disc(run, cue, folder, h):
	"""One run of a disc on the native. Returns its Record."""
	shutil.rmtree(folder, ignore_errors=True)
	folder.mkdir(parents=True)
	hashes = folder / "hashes.txt"
	extra = ["--sci-out", folder / "sci.txt", "--sci-until", DONE_LINE, "--frame-hashes", hashes]
	code, lines, errors = framecheck.run_emulator(run, cue, FRAMES, folder / "frame.png", dump_dir=folder / "dump",
		extra_args=extra)
	if code:
		raise ValueError(f"{cue}: the emulator ended with {code}\n" + "\n".join(lines[-5:]) + errors[-500:])
	table = {int(f): x for f, x, _ in (line.split() for line in hashes.read_text().splitlines())}
	try:
		return Record((folder / "dump" / "vdp2-vram.bin").read_bytes(), h, table)
	except ValueError as e:
		raise ValueError(f"{cue}: {e}") from None


def run_sides(run, sides, folder, h, jobs):
	"""Every disc once, A B, then B A for the next order. One that is in both sides is run for each."""
	plan = [(s, k) for k in range(max(len(s.discs) for s in sides)) for s in (sides if k % 2 == 0 else sides[::-1])
		if k < len(s.discs)]
	with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
		runs = [pool.submit(run_disc, run, s.discs[k], folder / f"run-{s.label}{k}", h) for s, k in plan]
		for (s, k), done in zip(plan, runs):
			s.records[k] = done.result()
			print(f"ran {s.label}, order {k}: program {s.records[k].program}", flush=True)


# ---------- The figures ----------

def samples(side, key):
	"""A figure's values, a list of passes an order."""
	return [r.figures[key] for r in side.records if key in r.figures]


def summary(values):
	flat = [v for order in values for v in order]
	return statistics.median(flat), min(flat), max(flat)


def compare(a, b):
	"""The pairs' differences: their median as a share of A, up, down, and the verdict."""
	pairs = [statistics.mean(y) - statistics.mean(x) for x, y in zip(a, b)]
	base = statistics.mean(statistics.mean(x) for x in a)
	middle = statistics.median(pairs)
	up, down = sum(d > 0 for d in pairs), sum(d < 0 for d in pairs)
	noise = max(max(x) - min(x) for x in (*a, *b))
	share = middle / base if base else float(middle != 0)
	same = up == len(pairs) or down == len(pairs)
	return share, up, down, same and abs(share) > DIFFERENCE_MIN and abs(middle) > noise


def number(value):
	return f"{value:.3f}" if abs(value) < 100 else f"{value:.1f}"


def keys(records):
	"""The figures that the runs have, in the table's order."""
	out = []
	for scene in SCENES:
		names = [f[0] for f in (*FIGURES, *SUMS)] if scene != "load" else ["total", *LOAD_FILES]
		out += [(scene, n) for n in names if all((scene, n) in r.figures for r in records)]
	return out


UNIT = {f[0]: f[2] for f in (*FIGURES, *SUMS)}
LESS = {f[0]: f[3] for f in (*FIGURES, *SUMS)}


def head(side):
	about = side.about
	first = side.records[0]
	words = [f"{side.label}: program {first.program}, {first.program_size} bytes"]
	if about.get("revision"):
		words.append(f"revision {about['revision']}, {about['type']}, {about['flags']}")
	if about.get("defines"):
		words.append("with " + ", ".join(about["defines"]))
	return "; ".join(words)


def table_one(side):
	rows = []
	for scene, name in keys(side.records):
		middle, low, high = summary(samples(side, (scene, name)))
		rows.append((scene, name, UNIT.get(name, "ms"), number(middle), number(low), number(high)))
	return ("scene", "figure", "unit", "median", "least", "most"), rows


def table_two(a, b):
	rows = []
	changed = 0
	for scene, name in keys([*a.records, *b.records]):
		left, right = samples(a, (scene, name)), samples(b, (scene, name))
		share, up, down, differs = compare(left, right)
		less = LESS.get(name, True)
		word = "=" if up == down == 0 else "no difference"
		if differs:
			changed += 1
			word = "changed" if less is None else (("more" if share > 0 else "less") if UNIT.get(name, "ms") == "KB" else
				("SLOWER" if share > 0 else "faster"))
		one, two = summary(left), summary(right)
		rows.append((scene, name, UNIT.get(name, "ms"), number(one[0]), f"{number(one[1])}..{number(one[2])}", number(two[0]),
			f"{number(two[1])}..{number(two[2])}", f"{share * 100:+.2f}%", f"+{up} -{down}", word))
	return ("scene", "figure", "unit", "A", "A's spread", "B", "B's spread", "B - A", "orders", ""), rows, changed


def table_print(names, rows):
	widths = [max(len(str(r[i])) for r in (names, *rows)) for i in range(len(names))]
	scene = None
	print("  ".join(n.ljust(w) for n, w in zip(names, widths)).rstrip())
	for row in rows:
		if scene not in (None, row[0]):
			print()
		scene = row[0]
		cells = [str(c).ljust(w) if i < 3 or i == len(row) - 1 and len(row) > 6 else str(c).rjust(w)
			for i, (c, w) in enumerate(zip(row, widths))]
		print("  ".join(cells).rstrip())


def pictures(sides, frames):
	"""Whether every run drew the same: the first run's pictures against the rest's, scene by scene."""
	first = sides[0].records[0]
	differ = 0
	for scene in [s for s in DRAWN if s in first.pictures]:
		reference = first.pictures[scene][0]
		if len(reference) < frames:
			print(f"pictures  {scene}: {len(reference)} different ones, not {frames}: they can't be told apart")
		for side in sides:
			bad = [f"{side.label}{k} pass {p}" for k, r in enumerate(side.records) for p, seen in enumerate(r.pictures[scene])
				if seen != reference]
			if bad:
				differ += 1
				print(f"pictures  {scene}: NOT THE SAME as {sides[0].label}0's in {', '.join(bad[:4])}"
					+ (f" and {len(bad) - 4} more" if len(bad) > 4 else ""))
			elif side is not sides[0] or len(sides) == 1:
				print(f"pictures  {scene}: the same {frames} in every run" + (f" of {side.label}" if len(sides) > 1 else ""))
	files = {tuple(sorted(r.hashes.items())) for s in sides for r in s.records if r.hashes}
	if files:
		print(f"files     load: {'the same bytes in every run' if len(files) == 1 else 'NOT THE SAME BYTES'}")
		differ += len(files) > 1
	return differ


# ---------- The baseline ----------

def baseline_write(side, path, emulator):
	rows = {f"{scene}.{name}": [round(v, 4) for v in summary(samples(side, (scene, name)))] + [UNIT.get(name, "ms")]
		for scene, name in keys(side.records)}
	out = {"about": side.about | {"program": side.records[0].program, "orders": len(side.records), "emulator": emulator},
		"figures (median, least, most, unit)": rows,
		"pictures": {s: hashlib.sha256(" ".join(side.records[0].pictures[s][0]).encode()).hexdigest()[:16]
			for s in side.records[0].pictures}}
	text = json.dumps(out, indent="\t")
	# A figure a line
	text = re.sub(r"\[\s+([^\[\]]+?)\s+\]", lambda m: "[" + re.sub(r"\s*\n\s*", " ", m.group(1)) + "]", text)
	path.write_text(text + "\n", encoding="utf-8", newline="\n")
	path.with_suffix(".md").write_text(baseline_table(out["about"], rows), encoding="utf-8", newline="\n")
	print(f"\nbaseline written: {path} and its table")


def baseline_table(about, rows):
	"""The same figures to read: a scene a line, each median with its least and most under it."""
	cell = lambda key: (number(rows[key][0]) + ("" if rows[key][1] == rows[key][2] else
		f"<br>{number(rows[key][1])} to {number(rows[key][2])}"))
	names = [f[0] for f in (*FIGURES, *SUMS)]
	drawn = [s for s in DRAWN if f"{s}.draw" in rows]
	lines = ["# The benchmark's baseline (#698)", "",
		"Written by `sdk/tests/bench.py <build> --baseline write`, with `baseline.json`; don't edit it.", "",
		f"Revision {about['revision']}, {about['type']} {about['flags']}, program {about['program']}, on "
		f"{about['emulator']}. Each figure is a frame's: the median of {about['orders']} placements by 3 passes, and the "
		"least and the most of them. Times in ms, sizes in KB.", "",
		"| Scene | " + " | ".join(names) + " |", "|---" * (len(names) + 1) + "|"]
	lines += [f"| {s} | " + " | ".join(cell(f"{s}.{n}") for n in names) + " |" for s in drawn]
	if "load.total" in rows:
		files = ["total", *LOAD_FILES]
		lines += ["", "| Load, ms | " + " | ".join(files) + " |", "|---" * (len(files) + 1) + "|",
			"| | " + " | ".join(cell(f"load.{n}") for n in files) + " |"]
	lines += ["", "The native's limits, which these figures have:", "", *(f"- {limit}" for limit in LIMITS)]
	return "\n".join(lines) + "\n"


def baseline_check(side, path):
	"""This side's medians against the baseline's spread. Returns how many are out of it."""
	base = json.loads(path.read_text(encoding="utf-8"))
	out = 0
	about = base["about"]
	print(f"\nagainst the baseline of revision {about['revision']} (program {about['program']}, {about['orders']} orders)")
	for name, (middle, low, high, unit) in base["figures (median, least, most, unit)"].items():
		scene, figure = name.split(".")
		if (scene, figure) not in side.records[0].figures:
			continue
		now = summary(samples(side, (scene, figure)))[0]
		margin = max(abs(middle) * DIFFERENCE_MIN, 0.001)
		if not low - margin <= now <= high + margin:
			out += 1
			print(f"  {name}: {number(now)} {unit}, out of {number(low)}..{number(high)} "
				f"({(now / middle - 1) * 100 if middle else 100:+.2f}% of its median {number(middle)})")
	for scene, sha in base["pictures"].items():
		seen = side.records[0].pictures.get(scene)
		if seen and hashlib.sha256(" ".join(seen[0]).encode()).hexdigest()[:16] != sha:
			out += 1
			print(f"  {scene}: other pictures than the baseline's")
	print(f"{out} out of the baseline's spread")
	return out


def main():
	parser = argparse.ArgumentParser(description="Runs the benchmark's disc and compares two builds by it (#698).",
		epilog="A side is an SDK's build folder, a folder --save wrote, or a .cue.")
	parser.add_argument("a", nargs="?", help="the build measured, or the first of two")
	parser.add_argument("b", nargs="?", help="the second one, compared with the first")
	parser.add_argument("--scene", action="append", choices=SCENES, help="only this scene (more than one: again)")
	parser.add_argument("--orders", type=int, default=ORDERS, help=f"placements of the functions (default {ORDERS})")
	parser.add_argument("--define", action="append", default=[], type=placement.parse_define, metavar="SOURCE:NAME=VALUE",
		help="B's source compiled with this define; without a B, B is A's build with it")
	parser.add_argument("--function-order", metavar="FILE", help="B's functions of this file (satsym order's, #703) first, "
		"in its order; without a B, B is A's build with it")
	parser.add_argument("--control", action="store_true", help="B is A's build made slower on purpose: every scene's draw "
		"and work must be slower and its pictures the same, or the exit code is 1")
	parser.add_argument("--save", metavar="FOLDER", help="write A's discs there to compare a later build with, and stop")
	parser.add_argument("--baseline", choices=("write", "check"), help=f"write or check {BASELINE.name}, with the whole "
		"benchmark at the default orders")
	parser.add_argument("--record", metavar="FILE", help="read a record instead of running: a dump of VDP2 VRAM from its "
		"start, of a console")
	parser.add_argument("--out", metavar="FOLDER", help="the runs' folder (default: bench-out in the first build)")
	parser.add_argument("--jobs", type=int, default=JOBS, help=f"runs at once (default {JOBS})")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	h = {"BENCH_" + name: value for name, value in audio_codecs.read_header(HEADER, "BENCH").items()}
	try:
		if args.record:
			side = Side.__new__(Side)
			side.label, side.about, side.discs = "A", {}, [args.record]
			side.records = [Record(Path(args.record).read_bytes(), h)]
			print(head(side) + "\n")
			table_print(*table_one(side))
			return 0
		if not args.a:
			parser.error("a build, a folder of --save's or a .cue")
		if args.b and args.control:
			parser.error("--control makes its own B")
		if args.baseline == "write" and (args.scene or args.orders != ORDERS or args.b or args.define or args.control
				or args.function_order):
			parser.error("the baseline is one build's, of every scene and the default orders")
		if args.save:
			folder = Path(args.save)
			folder.mkdir(parents=True, exist_ok=True)
			Side("A", args.a, args, folder, args.define, args.function_order)
			print(f"{args.orders} discs in {folder}")
			return 0

		run = framecheck.resolve_run(args)
		if run.kind != "native":
			raise ValueError("the benchmark needs the native: it reads --frame-hashes and stops with --sci-until")
		beside = Path(args.a) if (Path(args.a) / "CMakeCache.txt").is_file() else Path(args.a).parent
		out = Path(args.out) if args.out else beside / "bench-out"
		folders = [out / "A", out / "B"]
		for f in folders:
			f.mkdir(parents=True, exist_ok=True)
		defines = [*args.define, *([("main.c", f"BENCH_SLOW={SLOW_TURNS}")] if args.control else [])]
		two = args.b or defines or args.function_order
		sides = [Side("A", args.a, args, folders[0], [])]
		if two:
			sides.append(Side("B", args.b or args.a, args, folders[1], defines, args.function_order))
			if len(sides[0].discs) != len(sides[1].discs):
				raise ValueError(f"A has {len(sides[0].discs)} discs and B {len(sides[1].discs)}: the same --orders")
		run_sides(run, sides, out, h, args.jobs)
	except (ValueError, OSError) as e:
		print(f"FAIL {e}")
		return 1

	print()
	for side in sides:
		print(head(side))
	print(f"{len(sides[0].records)} orders by {h['BENCH_PASSES']} passes, {h['BENCH_FRAMES']} frames a scene; "
		"draw, work and slave are the SH-2s' ms a frame\n")
	changed = 0
	if two:
		names, rows, changed = table_two(*sides)
	else:
		names, rows = table_one(sides[0])
	table_print(names, rows)
	print()
	differ = pictures(sides, h["BENCH_FRAMES"])
	if two:
		print(f"{changed} figures changed; {len(sides[0].records)} orders agree by chance alone one time in "
			f"{2 ** (len(sides[0].records) - 1)}")
	for side in sides:
		unknown = sum(r.unknown for r in side.records)
		if unknown:
			print(f"{side.label}: {unknown} frames of the VDP1's time aren't exact (libmeter's mark)")
		if any(r.errors for r in side.records):
			print(f"FAIL {side.label}: files that failed to load or changed between passes")
			differ += 1
	print("\nThe native's limits, which these figures have:")
	for limit in LIMITS:
		print(f"  - {limit}")

	code = 1 if any(r.errors for s in sides for r in s.records) else 0
	if args.control:
		slower = {(r[0], r[1]) for r in rows if r[-1] == "SLOWER"}
		missing = [f"{s}.{f}" for s in sides[0].records[0].scenes for f in (("total",) if s == "load" else ("draw", "work"))
			if (s, f) not in slower]
		code = code or int(bool(missing) or differ > 0)
		print("\nCONTROL " + (f"FAILED: not slower: {', '.join(missing)}" if missing else
			"FAILED: other pictures" if differ else "OK: the slowed build is slower in every scene, and draws the same"))
	if args.baseline == "write":
		baseline_write(sides[0], BASELINE, f"{Path(run.path).stem} "
			f"{hashlib.sha256(Path(run.path).read_bytes()).hexdigest()[:12]}")
	elif args.baseline == "check":
		code = code or int(baseline_check(sides[0], BASELINE) > 0)
	return code


if __name__ == "__main__":
	sys.exit(main())
