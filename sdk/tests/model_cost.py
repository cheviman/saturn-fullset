#!/usr/bin/env python3
"""
Name:         model_cost.py
Description:  What a model costs, measured on the native emulator and beside satasset's own estimate (#1048, #1050): runs a disc
              of saturn_add_model_cost() and reads the record it leaves (sdk/cost/model_cost.h).
Version:      0.2.0
Created:      26-12-2026
Modified:     27-12-2026 (0.2.0: the master's estimate and --fit, #1050)
Author:       Sebastian Toyos

A row is a frame of the model, from the place of its view where it takes the VDP1 longest, drawn by libmic3d with the master
SH-2 alone, split between the two, and from its list when it was converted with FIXED. The estimate is the converter's: it is
beside the header the disc was built with, <name>.assets/model.costs.json, so the two are always of the same files. Its
commands must be the disc's, frame by frame; the times are told with their difference. The VDP1's figures are a console's and the master's the
native's: tools/asset/mesh_cost.c has them, and --fit, with the discs of sdk/tests/model_cost named cost_fit_, works the
master's out again. The worst frame of each column has a star.

    py sdk/tests/model_cost.py <cost disc's .cue>... [--fit] [--json FILE] [--png FILE] [--control] [emulator options]

The control asks for the commands of another way of drawing: it must fail.
"""

import argparse
import json
import re
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import framecheck

FRAMES = 6000
DONE_LINE = "model_cost: done"
WAYS = ("master", "split", "list")
WAY_NAMES = ("libmic3d, the master alone", "libmic3d, both SH-2s", "from its list, the master alone")
# The system clock in cpu_perf_clock_t's order (SMPC User's Manual ST-169-R1 p. 3, table 1.1, as cpu_perf.c has it), and the cycles of a tick
# of the FRT by TCR's CKS1-0.
CLOCK_HZ = (26874100, 28636400, 26687500, 28437500)
CYCLES = (8, 32, 128)
US = 1000000


def record_words(path):
	"""model_cost.h's numbers, by name."""
	words = {}
	for name, value in re.findall(r"^#define COST_(\w+)\s+(0x[0-9A-Fa-f]+|\d+)", path.read_text(encoding="utf-8"), re.M):
		words[name] = int(value, 0)
	return words


def estimate(path):
	"""satasset's costs of the model, and of each frame (commands, VDP1 us, master us) the usual way, and from its list or
	None."""
	costs = json.loads(path.read_text(encoding="utf-8"))

	def way(told):
		return (told["commands"], told["vdp1_ms"] * 1000, told["master_ms"] * 1000) if told else None
	return costs, [(way(f["usual"]), way(f["list"])) for f in costs["frames"]]


class Record:
	def __init__(self, vram, h):
		at = h["RECORD_OFFSET"]
		words = struct.unpack(f">{h['W_ROWS']}I", vram[at:at + h["W_ROWS"] * 4])
		if words[h["W_MAGIC"]] != h["MAGIC"] or words[h["W_DONE"]] != h["DONE"]:
			raise ValueError("the disc didn't end its measures")
		self.points, self.faces, self.frames = words[h["W_POINTS"]], words[h["W_FACES"]], words[h["W_FRAMES"]]
		self.hz = CLOCK_HZ[words[h["W_CLOCK"]]]
		self.us = CYCLES[words[h["W_CLOCK_DIV"]]] * US / self.hz
		self.empty = (words[h["W_EMPTY_MASTER"]] * self.us, words[h["W_EMPTY_VDP1"]] * self.us)
		self.ways = [w for w in range(h["WAYS"]) if words[h["W_WAYS"]] >> w & 1]
		self.rows = {}
		size = h["ROW_WORDS"]
		for f in range(self.frames):
			for w in self.ways:
				start = at + (h["W_ROWS"] + (f * h["WAYS"] + w) * size) * 4
				row = struct.unpack(f">{size}I", vram[start:start + size * 4])
				self.rows[f, w] = {"master_us": row[h["ROW_MASTER"]] * self.us, "slave_us": row[h["ROW_SLAVE"]] * self.us,
					"vdp1_us": row[h["ROW_VDP1"]] * self.us, "unsure": row[h["ROW_UNSURE"]], "commands": row[h["ROW_COMMANDS"]],
					"dots": row[h["ROW_DOTS"]], "other": row[h["ROW_OTHER"]]}


def run_disc(run, cue, folder, h, png):
	folder.mkdir(parents=True, exist_ok=True)
	code, lines, errors = framecheck.run_emulator(run, cue, FRAMES, png or folder / "frame.png", dump_dir=folder / "dump",
		extra_args=["--sci-out", folder / "sci.txt", "--sci-until", DONE_LINE])
	if code:
		raise ValueError(f"the emulator ended with {code}\n" + "\n".join(lines[-5:]) + errors[-500:])
	return Record((folder / "dump" / "vdp2-vram.bin").read_bytes(), h)


def off(told, measured):
	return (told - measured) / measured * 100 if measured else 0.0


def table_print(record, told, way):
	"""One way's frames beside what the estimate has of each. Returns the frames whose commands aren't the estimate's."""
	rows = [record.rows[f, way] for f in range(record.frames)]
	told = [frame[1 if WAYS[way] == "list" else 0] for frame in told]
	most = {key: max(r[key] for r in rows) for key in ("master_us", "slave_us", "vdp1_us")}

	def ms(value, most):
		return f"{value / 1000:8.3f}{'*' if value and value == most else ' '}"

	def pair(value, key, n):
		if WAYS[way] == "split" and key == "master_us":
			return f"{ms(value, most[key])} | not known | "
		return f"{ms(value, most[key])} | {ms(told[f][n], max(t[n] for t in told))} | {off(told[f][n], value):+5.1f} %"
	print(f"\n{WAY_NAMES[way]}")
	print("| frame | commands | estimated | master ms | estimated | off | slave ms | VDP1 ms | estimated | off | dots not the first way's |")
	print("|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
	wrong = []
	for f, row in enumerate(rows):
		share = f"{row['other']} ({row['other'] / max(1, record.rows[f, 0]['dots']) * 100:.2f} %)"
		print(f"| {f} | {row['commands']} | {told[f][0]} | {pair(row['master_us'], 'master_us', 2)} | {ms(row['slave_us'], most['slave_us'])} |"
			f" {pair(row['vdp1_us'], 'vdp1_us', 1)} | {share} |")
		if row["commands"] != told[f][0]:
			wrong.append(f)
	unsure = sum(r["unsure"] for r in rows)
	if unsure:
		print(f"{unsure} of the VDP1's times weren't sure (libmeter's mark)")
	return wrong


# mesh_cost.c's figures, and what a frame has of each: (points, faces, commands, the ones of those lit, the ones
# with a character, animated).
USUAL = {"USUAL_MODEL": lambda p, f, c, l, t, a: 1, "USUAL_POINT": lambda p, f, c, l, t, a: p,
	"USUAL_FACE": lambda p, f, c, l, t, a: f, "USUAL_COMMAND": lambda p, f, c, l, t, a: c,
	"USUAL_LIT": lambda p, f, c, l, t, a: l, "USUAL_CHARACTER": lambda p, f, c, l, t, a: t,
	"FRAME_VECTOR": lambda p, f, c, l, t, a: (p + f) * a}
LISTED = {"LISTED_MODEL": lambda p, f, c, l, t, a: 1, "LISTED_POINT": lambda p, f, c, l, t, a: p,
	"LISTED_COMMAND": lambda p, f, c, l, t, a: c}


def least_squares(rows, values):
	"""The figures whose sum over each row is nearest to its value, as a share of it: the normal equations, by elimination."""
	n = len(rows[0])
	rows, values = [[x / v for x in r] for r, v in zip(rows, values)], [1.0] * len(rows)
	m = [[sum(r[i] * r[j] for r in rows) for j in range(n)] + [sum(r[i] * v for r, v in zip(rows, values))] for i in range(n)]
	for i in range(n):
		pivot = max(range(i, n), key=lambda k: abs(m[k][i]))
		m[i], m[pivot] = m[pivot], m[i]
		if abs(m[i][i]) < 1e-9:
			raise ValueError("the discs don't tell the figures apart: give every fit_ one")
		for k in range(n):
			if k != i:
				by = m[k][i] / m[i][i]
				m[k] = [a - by * b for a, b in zip(m[k], m[i])]
	return [m[i][n] / m[i][i] for i in range(n)]


def fit(measured):
	"""mesh_cost.c's figures, from the discs' records and their costs."""
	rows = {"master": [], "list": []}
	for record, costs in measured:
		animated = int(costs["bytes"]["vectors"] > 0)
		for (f, way), row in record.rows.items():
			if WAYS[way] in rows:
				usual = costs["frames"][f]["usual"]
				lit, characters = usual["polygons"] if costs["lights"] else 0, usual["commands"] - usual["polygons"]
				rows[WAYS[way]].append(((record.points, record.faces, row["commands"], lit, characters, animated),
					row["master_us"] * record.hz / US))
	usual = least_squares([[g(*r) for g in USUAL.values()] for r, _ in rows["master"]], [v for _, v in rows["master"]])
	figures = dict(zip(USUAL, usual))
	# A frame's points take the same whichever way it is drawn: the list's figures are over what they leave
	left = [v - figures["FRAME_VECTOR"] * r[0] * r[5] for r, v in rows["list"]]
	figures.update(zip(LISTED, least_squares([[g(*r) for g in LISTED.values()] for r, _ in rows["list"]], left)))
	for name, value in figures.items():
		print(f"#define {name} {value:.1f}")


def disc_check(run, cue, h, args):
	"""One disc's tables. Returns its record, its costs and how many frames have other commands than told."""
	costs, told = estimate(cue.parent / f"{cue.stem}.assets" / "model.costs.json")
	with tempfile.TemporaryDirectory(prefix="janus-cost-") as tmp:
		record = run_disc(run, cue, Path(tmp), h, Path(args.png).resolve() if args.png else None)
	print(f"\n{cue.stem}: {record.points} points, {record.faces} faces, {record.frames} frames; off every row, a list with no "
		f"model: the master's {record.empty[0] / 1000:.3f} ms and the VDP1's {record.empty[1] / 1000:.3f}")
	if (costs["points"], costs["faces"], len(told)) != (record.points, record.faces, record.frames):
		raise ValueError(f"satasset counted {costs['points']} points, {costs['faces']} faces and {len(told)} frames")
	if args.control:
		told = [((usual[0] + 1, *usual[1:]), listed and (listed[0] + 1, *listed[1:])) for usual, listed in told]
	wrong = [(way, f) for way in record.ways for f in table_print(record, told, way)]
	if args.json:
		out = {"disc": cue.stem, "points": record.points, "faces": record.faces, "clock_hz": record.hz,
			"ways": {WAYS[w]: [record.rows[f, w] for f in range(record.frames)] for w in record.ways}}
		Path(args.json).write_text(json.dumps(out, indent="\t") + "\n", encoding="utf-8")
	print()
	for way, f in wrong[:6]:
		print(f"FAIL {WAY_NAMES[way]}, frame {f}: {record.rows[f, way]['commands']} commands, "
			f"{told[f][1 if WAYS[way] == 'list' else 0][0]} estimated")
	if not wrong:
		print(f"ok   {cue.stem}: every frame's commands are the estimate's")
	return record, costs, len(wrong)


def models_check():
	"""The fit's models are make_models.py's."""
	sys.path.insert(0, str(HERE / "model_cost"))
	import make_models
	for name, body in make_models.files().items():
		if (HERE / "model_cost" / name).read_text(encoding="ascii") != body:
			raise ValueError(f"{name} isn't what make_models.py makes")


def main():
	parser = argparse.ArgumentParser(description="What a model costs, measured on the native and estimated by satasset.")
	parser.add_argument("cue", nargs="+", help="the .cue of a disc of saturn_add_model_cost()")
	parser.add_argument("--json", metavar="FILE", help="write the figures there (one disc)")
	parser.add_argument("--png", metavar="FILE", help="write the screen there (one disc)")
	parser.add_argument("--fit", action="store_true", help="work mesh_cost.c's figures out from these discs")
	parser.add_argument("--control", action="store_true", help="ask for another way's commands: the check must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	cues = [Path(c).resolve() for c in args.cue]
	for cue in cues:
		if not cue.is_file():
			parser.error(f"no such file: {cue}")
	if len(cues) > 1 and (args.json or args.png):
		parser.error("--json and --png are of one disc")
	try:
		models_check()
		run = framecheck.resolve_run(args)
		h = record_words(HERE.parent / "cost" / "model_cost.h")
		print(f"emulator: {run}")
		measured = [disc_check(run, cue, h, args) for cue in cues]
		if args.fit:
			print()
			fit([(record, costs) for record, costs, _ in measured])
	except (OSError, KeyError, ValueError) as e:
		print(f"model_cost: {e}")
		return 2
	wrong = sum(n for _, _, n in measured)
	if args.control:
		print("ok   the control failed, as it must" if wrong else "FAIL the control passed")
		return 0 if wrong else 1
	return 1 if wrong else 0


if __name__ == "__main__":
	sys.exit(main())
