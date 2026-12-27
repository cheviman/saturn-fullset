#!/usr/bin/env python3
"""
Name:         model_cost.py
Description:  What a model costs, measured on the native emulator and beside satasset's own estimate (#1048, #1050): runs a disc
              of saturn_add_model_cost() and reads the record it leaves (sdk/cost/model_cost.h).
Version:      0.1.0
Created:      26-12-2026
Author:       Sebastian Toyos

A row is a frame of the model, from the place of its view where it takes the VDP1 longest, drawn by libmic3d with the master
SH-2 alone, split between the two, and from its list when it was converted with FIXED. The estimate is the converter's: it is in
the header the disc was built with, <name>.assets/model.h, so the two are always of the same files. Its commands must be the
disc's, frame by frame; the times are told with their difference, since the native's VDP1 isn't timed as a console's (#607)
and the estimate's figures are the console's. The worst frame of each column has a star.

    py sdk/tests/model_cost.py <cost disc's .cue> [--json FILE] [--png FILE] [--control] [emulator options]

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


def estimate(header):
	"""What satasset wrote of each frame: (commands, dots, microseconds) drawn the usual way, and from its list or None."""
	text = header.read_text(encoding="utf-8")
	table = re.search(r"_view_costs\[\w+\]\[2\]\[3\] = \{(.*?)\n\};", text, re.S)
	if not table:
		raise ValueError(f"{header}: no costs in it: the disc is a saturn_add_model_cost()'s")
	rows = []
	for line in table.group(1).strip().splitlines():
		n = [int(x) for x in re.findall(r"\d+", line)]
		rows.append((tuple(n[:3]), tuple(n[3:]) if n[3] else None))
	return rows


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


def table_print(record, costs, way):
	"""One way's frames, and what the estimate has of each. Returns the frames whose commands aren't the estimate's."""
	rows = [record.rows[f, way] for f in range(record.frames)]
	told = [costs[f][1 if WAYS[way] == "list" else 0] for f in range(record.frames)]
	most = {key: max(r[key] for r in rows) for key in ("master_us", "slave_us", "vdp1_us")}
	most["told"] = max(t[2] for t in told) if all(told) else 0

	def ms(value, key):
		return f"{value / 1000:8.3f}{'*' if value and value == most[key] else ' '}"
	print(f"\n{WAY_NAMES[way]}")
	print("| frame | commands | estimated | master ms | slave ms | VDP1 ms | estimated | off | dots not the first way's |")
	print("|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
	wrong = []
	for f, (row, t) in enumerate(zip(rows, told)):
		us = t[2] / record.hz * US
		off = (us - row["vdp1_us"]) / row["vdp1_us"] * 100 if row["vdp1_us"] else 0.0
		star = "*" if t[2] == most["told"] else " "
		share = f"{row['other']} ({row['other'] / max(1, record.rows[f, 0]['dots']) * 100:.2f} %)"
		print(f"| {f} | {row['commands']} | {t[0]} | {ms(row['master_us'], 'master_us')} | {ms(row['slave_us'], 'slave_us')} |"
			f" {ms(row['vdp1_us'], 'vdp1_us')} | {us / 1000:8.3f}{star} | {off:+5.1f} % | {share} |")
		if row["commands"] != t[0]:
			wrong.append(f)
	unsure = sum(r["unsure"] for r in rows)
	if unsure:
		print(f"{unsure} of the VDP1's times weren't sure (libmeter's mark)")
	return wrong


def main():
	parser = argparse.ArgumentParser(description="What a model costs, measured on the native and estimated by satasset.")
	parser.add_argument("cue", help="the .cue of a disc of saturn_add_model_cost()")
	parser.add_argument("--json", metavar="FILE", help="write the figures there")
	parser.add_argument("--png", metavar="FILE", help="write the screen there")
	parser.add_argument("--control", action="store_true", help="ask for another way's commands: the check must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	cue = Path(args.cue).resolve()
	if not cue.is_file():
		parser.error(f"no such file: {cue}")
	try:
		run = framecheck.resolve_run(args)
		h = record_words(HERE.parent / "cost" / "model_cost.h")
		costs = estimate(cue.parent / f"{cue.stem}.assets" / "model.h")
		print(f"emulator: {run}")
		with tempfile.TemporaryDirectory(prefix="janus-cost-") as tmp:
			record = run_disc(run, cue, Path(tmp), h, Path(args.png).resolve() if args.png else None)
	except (OSError, ValueError) as e:
		print(f"model_cost: {e}")
		return 2
	print(f"{cue.stem}: {record.points} points, {record.faces} faces, {record.frames} frames; off every row, a list with no "
		f"model: the master's {record.empty[0] / 1000:.3f} ms and the VDP1's {record.empty[1] / 1000:.3f}")
	if args.control:
		costs = [((cost[0] + 1, *cost[1:]), listed and (listed[0] + 1, *listed[1:])) for cost, listed in costs]
	wrong = [(way, f) for way in record.ways for f in table_print(record, costs, way)]
	if args.json:
		out = {"disc": cue.stem, "points": record.points, "faces": record.faces, "clock_hz": record.hz,
			"ways": {WAYS[w]: [record.rows[f, w] for f in range(record.frames)] for w in record.ways}}
		Path(args.json).write_text(json.dumps(out, indent="\t") + "\n", encoding="utf-8")
	print()
	for way, f in wrong[:6]:
		row = record.rows[f, way]
		print(f"FAIL {WAY_NAMES[way]}, frame {f}: {row['commands']} commands, {costs[f][1 if WAYS[way] == 'list' else 0][0]} estimated")
	if not wrong:
		print("ok   every frame's commands are the estimate's")
	if args.control:
		print("ok   the control failed, as it must" if wrong else "FAIL the control passed")
		return 0 if wrong else 1
	return 1 if wrong else 0


if __name__ == "__main__":
	sys.exit(main())
