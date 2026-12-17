#!/usr/bin/env python3
"""
Name:         compress.py
Description:  The compression test (#34) on the native emulator: writes the corpus (satasset's outputs of the
              samples' CC0 assets and hello's A.BIN), compresses each file in every format with satpack, builds
              the disc, runs it and checks every output against its file, the flipped byte and the memcpy control
              (against the console's run of the disc), and prints the table. --build-only leaves the disc for a
              console; --trace builds the disc that keeps the display on and names each step on the screen, and
              checks its writes into VDP2 VRAM against the console's run of it (#228).
Version:      0.2.6
Created:      29-11-2026
Modified:     17-12-2026 (0.2.6: the memcpy control's windows at SR mask 15 and the wrap control, --old-mask, #850),
              16-12-2026 (0.2.5: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.4: hello's build in the reference tree under its lock, buildtree.py, #612;
              the projects link the tree's Janus, #622;
              0.2.3: --trace's console checks, #228; 0.2.0: --trace; 0.2.1: the memcpy control's reference is the console's figures;
              0.2.2: SATURN_BUILD_TESTS=OFF, #343)
Author:       Sebastian Toyos

Why it is built this way (issue #34): the reference is the file itself; the memcpy control's reference is the
console's run of the same disc (compress_test.h: 0.1.0's prediction from the SH7604 manual's states and #117's
figures was 4-5% off the console, which the native matches within 0.7%); the flipped byte
proves the decoders see a wrong byte; the table's "pays" column is the sign, rep by rep (CLAUDE.md's measurement
method).
The first draft of this script was the local worker's, reviewed.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import statistics
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache
from frt_perf import CLOCK_HZ


# The frames the emulator runs: the SDK's discs leave the BIOS near frame 855; the rest is the measurement, to
# be measured.
FRAMES = 6180

# The frames to run when the disc did not finish at FRAMES: twice, up to this, then fail.
FRAMES_MAX = 48180

# The SR mask the memcpy control's windows had until #850, 14: --old-mask builds the disc with it, to show that the wrap
# control catches the FRT's overflow handler (compress_test.h's COMPRESS_CTL_MASK is 15).
OLD_CTL_MASK = 14

# The candidates, in compress_test.h's COMPRESS_CAND_ order: the format name for satpack and the extension.
CANDIDATES = [
	("copy", "BIN"),
	("rle", "RLE"),
	("lz77", "L77"),
	("huffman", "HUF"),
	("prs", "PRS"),
	("lz4", "LZ4"),
	("lzsa2", "LZS"),
]

# The corpus entries, in order. "source" is relative to the repository; "arrays" are the satasset arrays
# concatenated in this order; "symbol" is the lowercase name given to satasset.
CORPUS = [
	{"name": "SPR4", "format": "sprite4", "kind": "sprite4", "source": "sdk/samples/tiles/sheet.png", "options": ["--frame", "12x10"], "arrays": ["spr4"], "symbol": "spr4"},
	{"name": "SPR8", "format": "sprite8", "kind": "sprite8", "source": "sdk/samples/palette/cells256.png", "options": [], "arrays": ["spr8"], "symbol": "spr8"},
	{"name": "SPR16", "format": "sprite16", "kind": "sprite16", "source": "sdk/samples/asset/picture.png", "options": [], "arrays": ["spr16"], "symbol": "spr16"},
	{"name": "TIL4", "format": "tile4", "kind": "tile4", "source": "sdk/samples/tiles/plane.png", "options": [], "arrays": ["til4"], "symbol": "til4"},
	{"name": "MAP4", "format": "tile4", "kind": "map4", "source": "sdk/samples/tiles/plane.png", "options": [], "arrays": ["map4_map"], "symbol": "map4"},
	{"name": "TIL8", "format": "tile8", "kind": "tile8", "source": "sdk/samples/tiles/big.png", "options": ["--cell", "16"], "arrays": ["til8"], "symbol": "til8"},
	{"name": "MAP8", "format": "tile8", "kind": "map8", "source": "sdk/samples/tiles/big.png", "options": ["--cell", "16"], "arrays": ["map8_map"], "symbol": "map8"},
	{"name": "PCM8", "format": "pcm", "kind": "pcm8", "source": "sdk/samples/stream/long8.wav", "options": [], "arrays": ["pcm8"], "symbol": "pcm8"},
	{"name": "PCM16", "format": "pcm", "kind": "pcm16", "source": "sdk/samples/pcm/tone16.wav", "options": [], "arrays": ["pcm16"], "symbol": "pcm16"},
	{"name": "MESH", "format": "mesh", "kind": "mesh", "source": "sdk/samples/viewer/model.obj", "options": [], "arrays": ["mesh_points", "mesh_normals"], "symbol": "mesh"},
	{"name": "MTEX", "format": "mesh", "kind": "texture", "source": "sdk/samples/viewer/model.obj", "options": [], "arrays": ["mtex_characters"], "symbol": "mtex"},
	{"name": "ABIN", "format": None, "kind": "program", "source": None, "options": [], "arrays": [], "symbol": None},
]

# The trace build's reference (#228): the console's run of compress 0.2.0's trace disc (`P-34 trace 6693c028`, US
# Model 2, SAROO 0.9, 29-11-2026), CPU cycles a byte of output into VDP2 VRAM with the display on, each file's median.
# Only the files whose bytes the tree can't change (A.BIN is hello's program) and the two decoders that never read
# their output, so what they measure is the VDP2's write buffer: their runs last many fields.
TRACE_CONSOLE_C_B = {("MTEX", "rle"): 53.4, ("MTEX", "huffman"): 217.7, ("PCM8", "rle"): 50.3, ("PCM8", "huffman"): 328.5}
# The native is 0.5 to 1.9% off the four (#228); a write buffer one word deeper or shallower than the fitted one
# puts a Huffman figure 7% off or more.
TRACE_TOLERANCE = 0.05
# The trace disc's memcpy into VDP2 VRAM with the display on, cycles a longword, the same run. Printed, not checked:
# the copies last under a field, so the figure is set by where in the frame they start; the native gives -3.8 to 40.9
# on one disc as that start moves over a field, about 2.2 a line (#228).
TRACE_CONSOLE_MEMCPY_VDP2 = 28.16

# The CRC-8 table, computed from the polynomial 0x07 (Janus's crc_calculate, libc/crc/crc.c).
_CRC8_TABLE = []
for _i in range(256):
	_crc = _i
	for _ in range(8):
		if _crc & 0x80:
			_crc = ((_crc << 1) ^ 0x07) & 0xFF
		else:
			_crc = (_crc << 1) & 0xFF
	_CRC8_TABLE.append(_crc)


def crc8(data: bytes) -> int:
	"""Janus's crc_calculate: CRC-8, polynomial 0x07, initial value 0, no reflection, no final XOR."""
	crc = 0
	for byte in data:
		crc = _CRC8_TABLE[(crc ^ byte) & 0xFF]
	return crc


def read_header(path, prefix="COMPRESS"):
	"""The <prefix>_ defines of a test's header (compress_test.h; fs_load_test.h with "FSLOAD") as a dict,
	resolving names recursively. Raises ValueError naming what is missing."""
	text = Path(path).read_text(encoding="utf-8", errors="replace")
	name_re = prefix + r'_\w+'
	raw = {}
	for line in text.splitlines():
		line = re.sub(r'//.*', '', line)
		line = re.sub(r'/\*.*?\*/', '', line)
		match = re.match(r'#define\s+(' + name_re + r')\s+(.*)', line)
		if match:
			name = match.group(1)
			value = match.group(2).strip()
			if value:
				raw[name] = value

	def resolve(name, depth=0):
		if depth > 32:
			raise ValueError(f"cycle in {name}")
		if name not in raw:
			raise ValueError(f"{name} not in {path}")
		value = raw[name]
		if value.startswith("(") and value.endswith(")"):
			inner = value[1:-1]
			def repl(m):
				return str(resolve(m.group(0), depth + 1))
			inner = re.sub(name_re, repl, inner)
			inner = inner.replace("/", "//")
			return eval(inner, {"__builtins__": {}}, {})
		if value.startswith("0x") or value.startswith("0X"):
			return int(value, 16)
		if re.match(r'^\d+$', value):
			return int(value)
		if re.match('^' + name_re + '$', value):
			return resolve(value, depth + 1)
		raise ValueError(f"cannot resolve {name} = {value}")

	entries = {}
	for name in raw:
		entries[name] = resolve(name)
	return entries


def c_arrays(text: str) -> dict:
	"""The arrays of a C file satasset wrote, name -> bytes, in the SH-2's byte order (big-endian)."""
	arrays = {}
	lines = text.splitlines()
	i = 0
	while i < len(lines):
		line = lines[i].strip()
		match = re.match(r'const\s+(\w+)\s+(\w+)\s*\[[^\]]*\]\s*__attribute__\(\(aligned\(4\)\)\)\s*=\s*\{', line)
		if match:
			type_name = match.group(1)
			arr_name = match.group(2)
			# Find the end of the array
			depth = 1
			j = i + 1
			while j < len(lines) and depth > 0:
				for ch in lines[j]:
					if ch == '{':
						depth += 1
					elif ch == '}':
						depth -= 1
				if depth <= 0:
					break
				j += 1
			if depth <= 0:
				block = "\n".join(lines[i:j + 1])
				# Extract the body between the first { and the last }
				start = block.index('{')
				end = block.rindex('}')
				body = block[start + 1:end]
				# Determine element size and signedness
				if type_name in ("uint8_t", "int8_t"):
					elem_size = 1
					signed = (type_name == "int8_t")
				elif type_name in ("uint16_t", "int16_t"):
					elem_size = 2
					signed = (type_name == "int16_t")
				elif type_name in ("uint32_t", "int32_t", "fix16_t"):
					elem_size = 4
					signed = (type_name in ("int32_t", "fix16_t"))
				elif type_name == "fix16_vec3_t":
					elem_size = 12
					signed = True
				else:
					# Skip struct types with designated initializers
					i = j + 1
					continue

				# Remove comments
				body = re.sub(r'//.*', '', body)
				body = re.sub(r'/\*.*?\*/', '', body)
				# Remove all braces (inner braces in fix16_vec3_t only group, ignore them)
				body = body.replace('{', ' ').replace('}', ' ')
				# Split by commas
				parts = [p.strip() for p in body.split(',') if p.strip()]

				data = bytearray()
				if type_name == "fix16_vec3_t":
					# Every 3 consecutive values form one element (three int32)
					if len(parts) % 3 != 0:
						raise ValueError(f"{arr_name}: {len(parts)} values, not a multiple of 3")
					for k in range(0, len(parts), 3):
						for m in range(3):
							v = parts[k + m]
							if v.startswith('0x') or v.startswith('0X'):
								num = int(v, 16)
							else:
								num = int(v)
							data.extend(num.to_bytes(4, "big", signed=True))
				else:
					for part in parts:
						if part.startswith('0x') or part.startswith('0X'):
							num = int(part, 16)
						else:
							num = int(part)
						data.extend(num.to_bytes(elem_size, "big", signed=signed))
				arrays[arr_name] = bytes(data)
				i = j + 1
				continue
		i += 1
	return arrays


def corpus_raw(base: Path, satasset: Path, abin: Path, repo: Path) -> list:
	"""Each corpus file's bytes as the SDK's tools write them, in CORPUS order: a list of (entry, bytes). satasset's
	outputs go in base/"assets". sdk/tests/fs_load.py takes the same corpus from here."""
	assets_dir = base / "assets"
	assets_dir.mkdir(parents=True, exist_ok=True)

	files = []
	for entry in CORPUS:
		kind = entry["kind"]
		symbol = entry["symbol"]
		if kind == "program":
			raw_bytes = abin.read_bytes()
		else:
			source = repo / entry["source"]
			out_c = assets_dir / f"{symbol}.c"
			out_h = assets_dir / f"{symbol}.h"
			cmd = [str(satasset), entry["format"], str(source), str(out_c), str(out_h), symbol] + entry["options"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				raise RuntimeError(f"satasset {entry['format']} {source}: {r.stderr}")
			c_text = out_c.read_text(encoding="utf-8", errors="replace")
			arrs = c_arrays(c_text)
			raw_bytes = b""
			for arr_name in entry["arrays"]:
				if arr_name not in arrs:
					raise RuntimeError(f"array {arr_name} not in {out_c}")
				raw_bytes += arrs[arr_name]
		files.append((entry, raw_bytes))
	return files


def corpus_write(base: Path, satasset: Path, satpack: Path, abin: Path, repo: Path) -> list:
	"""Writes base/"CORPUS"/<NAME>.<EXT> for every corpus entry and candidate, and base/"corpus.h"; returns a
	list of dicts {"name", "kind", "size", "crc": [one per candidate]} in CORPUS order."""
	corpus_dir = base / "CORPUS"
	corpus_dir.mkdir(parents=True, exist_ok=True)

	results = []
	for entry, raw_bytes in corpus_raw(base, satasset, abin, repo):
		name = entry["name"]
		kind = entry["kind"]
		# Write the raw file
		raw_path = corpus_dir / f"{name}.BIN"
		raw_path.write_bytes(raw_bytes)
		file_size = len(raw_bytes)

		# Compress with each candidate
		crcs = []
		crcs.append(crc8(raw_bytes))  # copy
		for fmt, ext in CANDIDATES[1:]:
			out_path = corpus_dir / f"{name}.{ext}"
			cmd = [str(satpack), fmt, str(raw_path), str(out_path)]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				raise RuntimeError(f"satpack {fmt} {name}: {r.stderr}")
			crcs.append(crc8(out_path.read_bytes()))

		results.append({"name": name, "kind": kind, "size": file_size, "crc": crcs})

	# Write corpus.h
	lines = []
	lines.append("/* Generated by compress.py */")
	lines.append("#ifndef CORPUS_H")
	lines.append("#define CORPUS_H")
	lines.append("")
	lines.append("#include <stdint.h>")
	lines.append("#include \"compress_test.h\"")
	lines.append("")
	lines.append(f"#define CORPUS_FILES {len(results)}")
	lines.append("#define CORPUS_FOLDER \"CORPUS\"")
	lines.append("typedef struct { const char *name; const char *kind; uint32_t size; uint8_t crc[COMPRESS_CANDS]; } corpus_file_t;")
	lines.append("static const char * const corpus_ext[COMPRESS_CANDS] = { \"BIN\", \"RLE\", \"L77\", \"HUF\", \"PRS\", \"LZ4\", \"LZS\" };")
	lines.append("static const corpus_file_t corpus[CORPUS_FILES] = {")
	for r in results:
		crc_str = ", ".join(f"0x{c:02x}" for c in r["crc"])
		lines.append(f'\t{{ "{r["name"]}", "{r["kind"]}", {r["size"]}, {{ {crc_str} }} }},')
	lines.append("};")
	lines.append("")
	lines.append("#endif /* CORPUS_H */")
	(base / "corpus.h").write_text("\n".join(lines), newline="\n")

	return results


def parse_record(dump: bytes, h: dict, corpus: list) -> dict:
	"""The record main.c writes (compress_test.h's layout) from a 512 KB VDP2 VRAM dump."""
	offset = h["COMPRESS_RECORD_OFFSET"]
	words_count = h["COMPRESS_RECORD_WORDS"]
	if len(dump) < offset + words_count * 4:
		raise ValueError("dump too short")
	words = []
	for i in range(words_count):
		words.append(int.from_bytes(dump[offset + i * 4: offset + (i + 1) * 4], "big"))

	if words[h["COMPRESS_W_MAGIC"]] != h["COMPRESS_MAGIC"]:
		raise ValueError("bad magic")
	if words[h["COMPRESS_W_DONE"]] != h["COMPRESS_DONE"]:
		raise ValueError("the disc did not finish")

	files = words[h["COMPRESS_W_FILES"]]
	failures = words[h["COMPRESS_W_FAILURES"]]
	clock = words[h["COMPRESS_W_CLOCK"]]

	# Control ticks
	ctl = []
	for d in range(h["COMPRESS_DESTS"]):
		full = words[h["COMPRESS_W_CTL"] + d * 2]
		half = words[h["COMPRESS_W_CTL"] + d * 2 + 1]
		ctl.append((full, half))

	# The wrap control's two windows (#850)
	wrap = (words[h["COMPRESS_W_WRAP"]], words[h["COMPRESS_W_WRAP"] + 1])

	# Flip codes
	flip = []
	for c in range(h["COMPRESS_CANDS"]):
		flip.append(words[h["COMPRESS_W_FLIP"] + c])

	# Files
	file_list = []
	for f in range(files):
		f_base = h["COMPRESS_W_FILE0"] + f * h["COMPRESS_FILE_WORDS"]
		f_size = words[f_base + h["COMPRESS_F_SIZE"]]
		cand_list = []
		for c in range(h["COMPRESS_CANDS"]):
			c_base = f_base + h["COMPRESS_F_CAND0"] + c * h["COMPRESS_CAND_WORDS"]
			c_size = words[c_base + h["COMPRESS_C_SIZE"]]
			c_status = words[c_base + h["COMPRESS_C_STATUS"]]
			read_ticks = []
			for rep in range(h["COMPRESS_REPS"]):
				read_ticks.append(words[c_base + h["COMPRESS_C_READ"] + rep])
			unpack_ticks = []
			for d in range(h["COMPRESS_DESTS"]):
				dest_ticks = []
				for rep in range(h["COMPRESS_REPS"]):
					dest_ticks.append(words[c_base + h["COMPRESS_C_UNPACK"] + d * h["COMPRESS_REPS"] + rep])
				unpack_ticks.append(dest_ticks)
			cand_list.append({"size": c_size, "status": c_status, "read": read_ticks, "unpack": unpack_ticks})
		file_list.append({"size": f_size, "cand": cand_list})

	return {"files": files, "failures": failures, "clock": clock, "ctl": ctl, "wrap": wrap, "flip": flip, "file": file_list}


def wrap_check(rec, h):
	"""The wrap control (#850): the memcpy control's window to high work RAM with FRC's wrap past it and with the wrap in
	its middle, in ticks. Returns (off, on, difference, ok): the overflow handler's ticks in the second show as a
	difference, and the control is meant to fail on a disc whose windows let the handler in (--old-mask)."""
	off, on = rec["wrap"]
	diff = abs(on - off)
	return off, on, diff, diff <= h["COMPRESS_WRAP_TOLERANCE_TICKS"]


def ctl_check(rec, h):
	"""The memcpy control: measured cycles per longword against the console's, per destination."""
	results = []
	dest_names = ["hwram", "vdp1", "vdp2"]
	tick_cycles = h["COMPRESS_TICK_CYCLES"]
	iterations = h["COMPRESS_CTL_ITERATIONS"]
	tolerance = h["COMPRESS_CTL_TOLERANCE_X100"] / 10000.0
	for d in range(h["COMPRESS_DESTS"]):
		full, half = rec["ctl"][d]
		measured = (full - half) * tick_cycles / iterations
		if d == 0:
			expected = h["COMPRESS_CTL_CYCLES_X100_HWRAM"] / 100.0
		elif d == 1:
			expected = h["COMPRESS_CTL_CYCLES_X100_VDP1"] / 100.0
		else:
			expected = h["COMPRESS_CTL_CYCLES_X100_VDP2"] / 100.0
		error = abs(measured - expected) / expected
		ok = error <= tolerance
		results.append((dest_names[d], measured, expected, error, ok))
	return results


def trace_check(rec, h, corpus):
	"""The trace build's checks: (name, measured, console, error, ok) per TRACE_CONSOLE_C_B entry, in cycles a byte."""
	results = []
	for f_idx, entry in enumerate(corpus):
		for c_idx, (cand, _) in enumerate(CANDIDATES):
			console = TRACE_CONSOLE_C_B.get((entry["name"], cand))
			if console is None:
				continue
			median = statistics.median(rec["file"][f_idx]["cand"][c_idx]["unpack"][h["COMPRESS_DEST_VDP2"]])
			measured = median * h["COMPRESS_TICK_CYCLES"] / entry["size"]
			error = abs(measured - console) / console
			results.append((f'{entry["name"]} {cand}', measured, console, error, error <= TRACE_TOLERANCE))
	return results


def table(rec, h, corpus, clock_hz):
	"""Markdown lines: one row per file and candidate, then one summary row per candidate."""
	lines = []
	lines.append("| file | kind | candidate | bytes | ratio % | hwram c/B | vdp1 c/B | vdp2 c/B | read ms | load ms (hwram) | pays |")
	lines.append("|---|---|---|---|---|---|---|---|---|---|---|")
	tick_cycles = h["COMPRESS_TICK_CYCLES"]
	cand_names = [c[0] for c in CANDIDATES]
	# Totals for summary
	total_stream = [0] * h["COMPRESS_CANDS"]
	total_file = 0
	# Per candidate, per destination: collect all median ticks for summary
	cand_dest_medians = {c: {d: [] for d in range(h["COMPRESS_DESTS"])} for c in range(h["COMPRESS_CANDS"])}
	cand_read_medians = {c: [] for c in range(h["COMPRESS_CANDS"])}
	cand_load_medians = {c: [] for c in range(h["COMPRESS_CANDS"])}

	for f_idx, f_entry in enumerate(rec["file"]):
		corpus_entry = corpus[f_idx]
		file_size = f_entry["size"]
		total_file += file_size
		for c_idx, c_entry in enumerate(f_entry["cand"]):
			cand_name = cand_names[c_idx]
			stream_size = c_entry["size"]
			ratio = stream_size / file_size * 100 if file_size else 0.0
			total_stream[c_idx] += stream_size

			# c/B per destination
			c_b_strs = []
			for d in range(h["COMPRESS_DESTS"]):
				ticks = c_entry["unpack"][d]
				med = statistics.median(ticks) * tick_cycles / file_size if file_size else 0.0
				spread = (max(ticks) - min(ticks)) / statistics.median(ticks) * 100 if statistics.median(ticks) else 0.0
				c_b_strs.append(f"{med:.2f} \u00b1{spread:.1f}")
				cand_dest_medians[c_idx][d].append(statistics.median(ticks))

			# read ms
			read_ticks = c_entry["read"]
			read_med = statistics.median(read_ticks) * tick_cycles / clock_hz * 1000 if clock_hz else 0.0
			read_spread = (max(read_ticks) - min(read_ticks)) / statistics.median(read_ticks) * 100 if statistics.median(read_ticks) else 0.0
			read_ms_str = f"{read_med:.1f} \u00b1{read_spread:.1f}"

			# load ms (hwram)
			if c_idx == 0:  # copy
				load_ticks = read_ticks[:]
			else:
				load_ticks = [read_ticks[r] + c_entry["unpack"][0][r] for r in range(len(read_ticks))]
			load_med = statistics.median(load_ticks) * tick_cycles / clock_hz * 1000 if clock_hz else 0.0
			load_spread = (max(load_ticks) - min(load_ticks)) / statistics.median(load_ticks) * 100 if statistics.median(load_ticks) else 0.0
			load_ms_str = f"{load_med:.1f} \u00b1{load_spread:.1f}"
			cand_read_medians[c_idx].append(statistics.median(read_ticks))
			cand_load_medians[c_idx].append(statistics.median(load_ticks))

			# pays
			if c_idx == 0:
				pays_str = "-"
			else:
				# Compare with copy's load for the same rep
				copy_load = rec["file"][f_idx]["cand"][0]["read"]
				wins = sum(1 for r in range(len(load_ticks)) if load_ticks[r] < copy_load[r])
				pays_str = f"{wins}/{h['COMPRESS_REPS']}"

			lines.append(f"| {corpus_entry['name']} | {corpus_entry['kind']} | {cand_name} | {stream_size} | {ratio:.1f} | {c_b_strs[0]} | {c_b_strs[1]} | {c_b_strs[2]} | {read_ms_str} | {load_ms_str} | {pays_str} |")

	# Summary rows: the whole corpus, each file's median summed, so a big file weighs by its bytes.
	for c_idx in range(h["COMPRESS_CANDS"]):
		cand_name = cand_names[c_idx]
		ratio = total_stream[c_idx] / total_file * 100 if total_file else 0.0
		c_b_strs = []
		for d in range(h["COMPRESS_DESTS"]):
			c_b = sum(cand_dest_medians[c_idx][d]) * tick_cycles / total_file if total_file else 0.0
			c_b_strs.append(f"{c_b:.2f}")
		read_ms = sum(cand_read_medians[c_idx]) * tick_cycles / clock_hz * 1000 if clock_hz else 0.0
		load_ms = sum(cand_load_medians[c_idx]) * tick_cycles / clock_hz * 1000 if clock_hz else 0.0
		lines.append(f"| all | - | {cand_name} | {total_stream[c_idx]} | {ratio:.1f} | {c_b_strs[0]} | {c_b_strs[1]} | {c_b_strs[2]} | {read_ms:.1f} | {load_ms:.1f} |  |")

	return lines


def main():
	parser = argparse.ArgumentParser(description="The compression test (#34) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop")
	parser.add_argument("--trace", action="store_true",
		help="the trace build: the display on throughout, each step named on the screen (its times aren't the measure's)")
	parser.add_argument("--old-mask", action="store_true",
		help="the wrap control's own control (#850): the memcpy control's windows at SR mask 14, as they were, where the "
			"overflow handler can run inside one; passes only if the wrap control fails")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-compress-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		# a. Read the reference's CMakeCache.txt
		cache = Path(args.reference).resolve() / "CMakeCache.txt"
		if not cache.is_file():
			print(f"FAIL: {cache} not found")
			return 1
		entries = read_cache(cache)
		for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_HOST_TOOLS"):
			if not entries.get(name):
				print(f"FAIL: {name} not in CMakeCache.txt")
				return 1
		sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
		repo = sdk.parent
		tools = Path(entries["SATURN_HOST_TOOLS"])
		suffix = ".exe" if os.name == "nt" else ""
		satasset = tools / f"satasset{suffix}"
		satpack = tools / f"satpack{suffix}"

		# b. Build the reference's hello sample disc
		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		ref_build = Path(args.reference).resolve()
		cmd = [cmake, "--build", str(ref_build), "--target", "hello_disc"]
		# One build at a time in the reference tree, held until hello's A.BIN is copied out of it (#612).
		with buildtree.lock(ref_build):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {buildlog.command_failure(cmd, r)}")
				return 1
			abin = ref_build / "samples" / "hello" / "hello.cd" / "A.BIN"
			if not abin.is_file():
				print(f"FAIL: {abin} not found")
				return 1
			abin = Path(shutil.copy2(abin, base / "hello-A.BIN"))

		# c. Write the corpus
		corpus = corpus_write(base / "corpus", satasset, satpack, abin, repo)
		for c in corpus:
			print(f"corpus: {c['name']} {c['size']} bytes")

		# d. Configure and build the project
		project = Path(__file__).resolve().parent / "compress"
		configure = [cmake, "-S", str(project), "-B", str(base / "build"),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
			f"-DCOMPRESS_CORPUS={(base / 'corpus').as_posix()}",
			f"-DCOMPRESS_TRACE={'ON' if args.trace else 'OFF'}"]
		if args.old_mask:
			configure.append(f"-DCOMPRESS_CTL_MASK={OLD_CTL_MASK}")
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

		for cmd in (configure, [cmake, "--build", str(base / "build"), "--target", "compress_disc"]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {buildlog.command_failure(cmd, r)}")
				return 1

		cue = base / "build" / "compress.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		if args.build_only:
			print(f"disc: {cue}")
			return 0

		# e. Run the emulator: the native, whose --dump writes VDP2 VRAM (htmlsaturn stays as it is)
		try:
			run = framecheck.resolve_run(args)
		except ValueError as e:
			print(f"compress.py: {e}")
			return 2
		if run.kind != "native":
			print("compress.py: the record is read from the native emulator's dump; htmlsaturn stays as it is", file=sys.stderr)
			return 2
		print(f"emulator: {run}")

		frames = FRAMES
		run_dir = base / "run"
		run_dir.mkdir(parents=True, exist_ok=True)
		dump_dir = run_dir / "dump"
		dump_dir.mkdir(parents=True, exist_ok=True)
		dump_path = dump_dir / "vdp2-vram.bin"

		while True:
			code, lines, stderr = framecheck.run_emulator(run, cue, frames, run_dir / "frame.png", None, dump_dir)
			if code != 0:
				print(f"FAIL: emulator exit {code}\n{stderr[-4096:]}")
				return 1
			if not dump_path.is_file():
				print(f"FAIL: {dump_path} not found")
				return 1
			try:
				h = read_header(sdk / "tests" / "compress" / "compress_test.h")
				rec = parse_record(dump_path.read_bytes(), h, corpus)
				break
			except ValueError as e:
				if "did not finish" in str(e) and frames * 2 <= FRAMES_MAX:
					frames *= 2
					continue
				print(f"FAIL: {e}")
				return 1

		# The wrap control's control (#850): at mask 14 the wrapped window holds the overflow handler's ticks, so the
		# control must fail; one that passes both ways proves nothing.
		if args.old_mask:
			off, on, diff, ok = wrap_check(rec, h)
			if ok or on < off:
				print(f"FAIL: wrap control at mask {OLD_CTL_MASK}: {on} ticks in the wrapped window against {off} off the wrap "
					f"(within {h['COMPRESS_WRAP_TOLERANCE_TICKS']}): it did not catch the overflow handler")
				return 1
			print(f"ok: wrap control at mask {OLD_CTL_MASK}: the wrapped window is {diff} ticks longer ({on} against {off}), "
				"the overflow handler's: the control catches it")
			return 0

		# g. Checks
		failed = False
		if rec["files"] != len(corpus):
			print(f"FAIL: files {rec['files']} != {len(corpus)}")
			failed = True
		else:
			print("ok: file count")

		if rec["failures"] != 0:
			print(f"FAIL: failures {rec['failures']}")
			failed = True
		else:
			print("ok: no failures")

		status_names = ["READ_CRC", "REFUSED", "OUT_CRC", "OUT_BYTES", "GUARD", "MISSING"]
		status_ok = True
		for f_idx, f_entry in enumerate(rec["file"]):
			for c_idx, c_entry in enumerate(f_entry["cand"]):
				if c_entry["status"] != 0:
					bits = [status_names[i] for i in range(len(status_names)) if c_entry["status"] & (1 << i)]
					print(f"FAIL: {corpus[f_idx]['name']} {CANDIDATES[c_idx][0]} status {c_entry['status']} ({', '.join(bits)})")
					status_ok = False
		if status_ok:
			print("ok: all statuses zero")
		else:
			failed = True

		# Flipped byte
		flip_ok = True
		for c_idx in range(h["COMPRESS_CANDS"]):
			cand_name = CANDIDATES[c_idx][0]
			code = rec["flip"][c_idx]
			if cand_name in ("lz4", "lzsa2"):
				if code not in (h["COMPRESS_FLIP_CRC"], h["COMPRESS_FLIP_REFUSED"]):
					print(f"FAIL: flip {cand_name} code {code}")
					flip_ok = False
			else:
				if code != h["COMPRESS_FLIP_NOT_RUN"]:
					print(f"FAIL: flip {cand_name} code {code}")
					flip_ok = False
		if flip_ok:
			print("ok: flipped byte")
		else:
			failed = True

		# The wrap control: no window holds the overflow handler (#850)
		off, on, diff, wrap_ok = wrap_check(rec, h)
		if wrap_ok:
			print(f"ok: wrap control {on} ticks in the window the wrap falls in, {off} off it ({diff} apart, within "
				f"{h['COMPRESS_WRAP_TOLERANCE_TICKS']})")
		else:
			print(f"FAIL: wrap control {on} ticks in the window the wrap falls in, {off} off it ({diff} apart, over "
				f"{h['COMPRESS_WRAP_TOLERANCE_TICKS']}): the overflow handler is in a window")
			failed = True

		# memcpy control
		ctl_results = ctl_check(rec, h)
		if args.trace:
			# The memcpy control's references are the display off's; into VDP2 VRAM the trace build's figure is the beam's.
			for name, measured, _, _, _ in ctl_results:
				if name == "vdp2":
					print(f"info: ctl vdp2 {measured:.2f}, console {TRACE_CONSOLE_MEMCPY_VDP2:.2f} (beam-bound, not checked)")
			ctl_results = [r for r in ctl_results if r[0] != "vdp2"]
			for name, measured, console, error, ok in trace_check(rec, h, corpus):
				print(f"{'ok' if ok else 'FAIL'}: vdp2 {name} {measured:.2f} c/B, console {console:.2f} ({error * 100:.2f}%)")
				failed = failed or not ok
		ctl_ok = True
		for name, measured, expected, error, ok in ctl_results:
			if ok:
				print(f"ok: ctl {name} {measured:.2f} vs {expected:.2f} ({error * 100:.2f}%)")
			else:
				print(f"FAIL: ctl {name} {measured:.2f} vs {expected:.2f} ({error * 100:.2f}%)")
				ctl_ok = False
		if ctl_ok:
			print("ok: memcpy control")
		else:
			failed = True

		# h. Table
		clock_hz = CLOCK_HZ[rec["clock"]]
		table_lines = table(rec, h, corpus, clock_hz)
		for line in table_lines:
			print(line)
		(base / "table.md").write_text("\n".join(table_lines) + "\n", encoding="utf-8", newline="\n")

		# i. Result
		if failed:
			return 1
		print("compress: every output is the file, the controls pass")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
