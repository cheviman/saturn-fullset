#!/usr/bin/env python3
"""
Name:         demo3d.py
Description:  Measures the 3D tech demo (#666) on an emulator: runs its disc, reads the record main.c keeps in VDP2
              VRAM from the dump, and prints the frame rate and the polygons a frame from the end of the hold to the
              last frame, with both SH-2s (the demo's start) or, with --alone, with the master alone (A pressed in
              the hold, so the whole flight is the master's). It checks that the record is there
              and adds up, and that the frames were drawn; the numbers are what it reports, not what it judges: the
              console's are measured on the console (the coordinator's trip, README.md).
              With --cull it runs the cull's control instead: demo3d_frames and demo3d_frames_nocull, the demo
              with its clock in frames drawn, with libmic3d's cull (#870) and without it. Both draw the same
              DEMO_CONTROL_FRAMES frames, so the cull is right when their polygons and their last pictures are the
              same; it prints both frame rates, the cull's gain.
              With --lists it runs #871's check of the command lists: demo3d_lists, split, and demo3d_lists_master,
              the master alone, hash each frame's command list in VDP1 VRAM; the 120 hashes, the polygons, VDP1 VRAM
              and the last pictures must be the same, and the controls must differ: demo3d_lists_control (libmic3d's
              join taking the slave's faces last to first) and demo3d_lists_stale (slave.c without the slave's purge
              before its faces). With --ab it runs #871's A/B: demo3d and demo3d_pad1 to
              5 (the same demo, its code at other places in the cache), each split and alone, the order turned every
              other rep, and prints the sign of split against alone rep by rep.
              With --layouts N it draws the same DEMO_CONTROL_FRAMES frames on N placements of the disc's functions
              against each other (tests/placement.py, #880) and prints the master's time a frame of each and their
              spread: demo3d_lists_master, or demo3d_lists with --split. Each --variant is the same code built with
              other options, run on the same placements, its order turned every rep, and is read by its sign against
              the first one's rep by rep; every run's lists must be the build's own.
              The plain run checks the means' row too (#871, demo3d.h's DEMO_MEAN_ROW): the text on dbgio's page
              against the sums the record says it shows, and the whole turns it has shown against the run's sums
              on the same frames.
Version:      0.7.0
Created:      17-12-2026
Modified:     24-12-2026 (0.7.0: --against and demo3d_lists_area, #882);
              24-12-2026 (0.6.1: a disc older than its libraries is refused, #880);
              24-12-2026 (0.6.0: --function-order, #703);
              24-12-2026 (0.5.0: --layouts, #880);
              24-12-2026 (0.4.2: the cull is libmic3d's, #870);
              18-12-2026 (0.4.0: the means' row's check, #871; 0.4.1: the row's mean is a whole turn of the path);
              17-12-2026 (0.3.0: --lists and --ab, #871; 0.3.1: --lists's cache control)
Author:       Sebastian Toyos

    py sdk/samples/demo3d/demo3d.py <build folder with demo3d.cue> [--frames N] [--alone] [--out FOLDER]
        [emulator options]
    py sdk/samples/demo3d/demo3d.py <build folder> --cull [--frames N] [--out FOLDER] [emulator options]
    py sdk/samples/demo3d/demo3d.py <build folder> --lists [--frames N] [--out FOLDER] [emulator options]
    py sdk/samples/demo3d/demo3d.py <build folder> --ab [--frames N] [--out FOLDER] [emulator options]
    py sdk/samples/demo3d/demo3d.py <build folder> --layouts N [--split] [--variant NAME=SOURCE:DEFINE,...]...
        [--base-variant NAME=SOURCE:DEFINE,...] [--against DISC]... [--out FOLDER] [emulator options]
"""

import argparse
import json
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck is in sdk/tests: up from sdk/samples/demo3d to sdk, then into tests.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent / "tests"))

import chipcheck
import framecheck
import placement

# The frames run by default: the program starts near frame 855 (#832), holds DEMO_HOLD_FIELDS (480), so the flight
# starts near 1335; 4800 leaves about 3460 frames of flight, a turn and a half of the path (2341 fields a turn).
DEFAULT_FRAMES = 4800
# VDP2 VRAM's size in the dump, and a bank's (ST-058-R2: four banks of 128 KiB).
VDP2_VRAM_SIZE = 0x80000
VDP2_BANK_SIZE = 0x20000
# The pad: Janus's input.h bits (the viewer's viewer.py says how the SMPC's two bytes map to them).
INPUT_A = 0x0400
PAD_BYTE = 0xFF
PAD_BYTE_SHIFT = 8
# The press of A for --alone: at ALONE_FRAME, in the hold (the program reads the pad from about frame 855, #832,
# and flies from about 1335), held PRESS_FRAMES, with the pad plugged in PAD_LEAD_FRAMES before it.
ALONE_FRAME = 1100
PRESS_FRAMES = 6
PAD_LEAD_FRAMES = 60
# The frames --cull runs by default: the flight starts near 1335 and its DEMO_CONTROL_FRAMES (120) frames take 480
# fields without the cull (4 fields a frame), so both discs are done by about 1815.
CULL_FRAMES = 2100
# The microseconds a millisecond.
US_PER_MS = 1000
# The A/B's placement discs besides demo3d (CMakeLists.txt's demo3d_pad1 to demo3d_pad5).
AB_PADS = 5
# The means' row as main.c's _mean_print writes it: the turn, the master's and the slave's mean microseconds and the
# frames, dashes for none.
MEAN_ROW = re.compile(r"LOOP +(\d+|-+) US  M +(\d+|-+)  S +(\d+|-+)  FR +(\d+|-+)")


def read_header(path):
	"""The DEMO_ defines of demo3d.h that are one integer (decimal or 0x hex, maybe in parentheses or with UL)."""
	values = {}
	for line in path.read_text(encoding="utf-8").splitlines():
		line = re.sub(r"//.*|/\*.*?\*/", "", line)
		m = re.match(r"#define\s+(DEMO_\w+)\s+\(?\s*(-?(?:0[xX][0-9A-Fa-f]+|\d+))[uUlL]*\s*\)?\s*$", line)
		if m:
			values[m.group(1)] = int(m.group(2), 0)
	return values


def read_record(dump_dir, H):
	"""The record's words by name, from vdp2-vram.bin. Raises ValueError when it is missing or not written."""
	path = Path(dump_dir) / "vdp2-vram.bin"
	if not path.is_file():
		raise ValueError(f"no vdp2-vram.bin in {dump_dir}")
	data = path.read_bytes()
	if len(data) != VDP2_VRAM_SIZE:
		raise ValueError(f"vdp2-vram.bin is {len(data)} bytes, not {VDP2_VRAM_SIZE}")
	base = H["DEMO_RECORD_BANK"] * VDP2_BANK_SIZE + H["DEMO_RECORD_OFFSET"]
	words = struct.unpack_from(">%dI" % H["DEMO_RECORD_WORDS"], data, base)
	names = {k[len("DEMO_W_"):].lower(): v for k, v in H.items() if k.startswith("DEMO_W_")}
	record = {name: words[i] for name, i in names.items()}
	if record["magic"] != H["DEMO_RECORD_MAGIC"]:
		raise ValueError(f"the record's magic is {record['magic']:08X}, not {H['DEMO_RECORD_MAGIC']:08X}: no frame drawn")
	return record


def read_mean_row(dump_dir):
	"""The means' row on dbgio's page (main.c's _mean_print): (turn, master, slave, frames), each an int or None for
	dashes; None when the page has no such row."""
	for line in chipcheck.dbgio_text((Path(dump_dir) / "vdp2-vram.bin").read_bytes()):
		m = MEAN_ROW.search(line)
		if m:
			return tuple(None if g.startswith("-") else int(g) for g in m.groups())
	return None


def check_means(r, dump_dir, H, way):
	"""#871's means' row against the record, for a run drawn one way (way: "split" or "alone"). The row must show the
	record's last whole turn: its number, its sums over its frames rounded down (the C's division, done here again)
	and its frames. The turns shown, added up, must be the run's own sums when the last one was shown: the same frames
	and the same microseconds, as each turn starts where the one before ended and the first at the flight's start.
	Prints the turns and the run; returns the FAIL lines."""
	fails = []
	row = read_mean_row(dump_dir)
	n = r["mean_frames"]
	if n == 0:
		return [f"no whole turn shown in {r['fields']} fields of flight ({H['DEMO_PATH_TURN'] // H['DEMO_PATH_STEP']} "
			"fields a turn)"]
	expect = (r["mean_loop"], r["mean_master_us"] // n, r["mean_slave_us"] // n if way == "split" else None, n)
	print(f"means' row: {row} on the page, {expect} from the record's last turn "
		f"({n} frames, {r['mean_master_us']} us master, {r['mean_slave_us']} us slave)")
	if row != expect:
		fails.append(f"the means' row shows {row}, the record's last turn is {expect}")
	shown = (r["shown_frames"], r["shown_master_us"], r["shown_slave_us"])
	run = (r["run_frames"], r["run_master_us"], r["run_slave_us"])
	if shown != run:
		fails.append(f"the {r['mean_loop']} turns shown add up to {shown} (frames, master us, slave us), the run's "
			f"sums on the same frames are {run}")
	if r["run_frames"] > r["frames"]:
		fails.append(f"the run's sums at the last turn have {r['run_frames']} frames, more than the run's {r['frames']}")
	sf = r["shown_frames"]
	run_master = r["split_master_us"] + r["alone_master_us"]
	print(f"turns: {r['mean_loop']} whole, {sf} of {r['frames']} frames, master {r['shown_master_us'] / sf / US_PER_MS:.3f}"
		f" ms, slave {r['shown_slave_us'] / sf / US_PER_MS:.3f} ms a frame; the run's on the same frames: master "
		f"{r['run_master_us'] / r['run_frames'] / US_PER_MS:.3f} ms, slave "
		f"{r['run_slave_us'] / r['run_frames'] / US_PER_MS:.3f} ms; the whole run's: master "
		f"{run_master / r['frames'] / US_PER_MS:.3f} ms; the last turn's: master "
		f"{r['mean_master_us'] / n / US_PER_MS:.3f} ms, slave {r['mean_slave_us'] / n / US_PER_MS:.3f} ms")
	return fails


def pad(buttons):
	return {"peripheral1": "pad", "pad1a": PAD_BYTE & ~(buttons >> PAD_BYTE_SHIFT), "pad1b": PAD_BYTE & ~buttons}


def disc(folder, name):
	"""The cue of the demo's disc called name, or None, said, when it isn't there or is older than what it is made of:
	each disc is a target of its own (<name>_disc), so building demo3d_disc leaves the others as they were."""
	cue, elf, link_map = (folder / f"{name}{end}" for end in (".cue", ".elf", ".map"))
	if not cue.is_file():
		print(f"FAIL: no {cue}: build {name}_disc")
		return None
	build = next((p for p in folder.parents if (p / "janus" / "lib").is_dir()), None)
	if build is None or not elf.is_file() or not link_map.is_file():
		return cue
	# The libraries the program is linked with, by the linker's map, and the demo's own sources
	names = set(re.findall(r"\blib\w+\.a\b", link_map.read_text(encoding="utf-8", errors="replace")))
	made_of = [p for p in (build / "janus" / "lib").glob("*.a") if p.name in names]
	made_of += [p for end in ("*.c", "*.h") for p in Path(__file__).resolve().parent.glob(end)]
	newer = [p.name for p in made_of if p.stat().st_mtime > elf.stat().st_mtime]
	if newer:
		print(f"FAIL: {elf.name} is older than {', '.join(sorted(newer))}: build {name}_disc")
		return None
	return cue


def run_disc(run, cue, frames, out, input_path, H):
	"""Runs one disc; its record and its last picture's path, or raises ValueError."""
	out.mkdir(parents=True, exist_ok=True)
	png = out / "frame.png"
	dump = out / "dump"
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, input_path, dump)
	if code != 0:
		raise ValueError(f"{cue.name}, {frames} frames (exit {code})\n" + "\n".join(lines) + f"\n{stderr[-2000:]}")
	return read_record(dump, H), png


def cull(run, folder, frames, out, H):
	"""The cull's control: the same frames with the cull and without; 0 when they agree."""
	results = {}
	for name in ("demo3d_frames", "demo3d_frames_nocull"):
		cue = disc(folder, name)
		if cue is None:
			return 1
		try:
			r, png = run_disc(run, cue, frames, out / name, None, H)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1
		if r["frames"] != H["DEMO_CONTROL_FRAMES"]:
			print(f"FAIL: {name} drew {r['frames']} frames of flight in {frames}, not {H['DEMO_CONTROL_FRAMES']}")
			return 1
		fps = r["frames"] * r["rate"] / r["fields"]
		n = r["split_frames"]
		print(f"{name}: {r['frames']} frames in {r['fields']} fields, {fps:.2f} frames a second; polygons "
			f"{r['polys_sum']} (least {r['polys_min']}, most {r['polys_max']}); master "
			f"{r['split_master_us'] / n / US_PER_MS:.2f} ms, slave {r['split_slave_us'] / n / US_PER_MS:.2f} ms a frame")
		results[name] = (r, png)
	(a, a_png), (b, b_png) = results["demo3d_frames"], results["demo3d_frames_nocull"]
	same = [k for k in ("hold_polys", "polys_sum", "polys_min", "polys_max") if a[k] == b[k]]
	differ = [k for k in ("hold_polys", "polys_sum", "polys_min", "polys_max") if a[k] != b[k]]
	pictures = a_png.read_bytes() == b_png.read_bytes()
	print(f"same: {', '.join(same) or 'nothing'}; last pictures {'the same' if pictures else 'differ'}")
	if differ or not pictures:
		print(f"FAIL: the cull changed {', '.join(differ + ([] if pictures else ['the picture']))}")
		return 1
	gain = (a["frames"] / a["fields"]) / (b["frames"] / b["fields"])
	print(f"PASS: the cull draws the same; frame rate x{gain:.2f}")
	return 0


def read_list_hashes(dump_dir, H):
	"""The per-frame FNV-1a hashes from vdp2-vram.bin, after the record; raises ValueError when missing or wrong size."""
	path = Path(dump_dir) / "vdp2-vram.bin"
	if not path.is_file():
		raise ValueError(f"no vdp2-vram.bin in {dump_dir}")
	data = path.read_bytes()
	if len(data) != VDP2_VRAM_SIZE:
		raise ValueError(f"vdp2-vram.bin is {len(data)} bytes, not {VDP2_VRAM_SIZE}")
	n = H["DEMO_CONTROL_FRAMES"]
	base = H["DEMO_RECORD_BANK"] * VDP2_BANK_SIZE + H["DEMO_RECORD_OFFSET"] + 4 * H["DEMO_LIST_HASHES_WORD"]
	return list(struct.unpack_from(">%dI" % n, data, base))


def lists(run, folder, frames, out, H):
	"""#871: the VDP1 command lists are the same whether the mesh is drawn split or by the master alone."""
	names = ("demo3d_lists", "demo3d_lists_master", "demo3d_lists_control", "demo3d_lists_stale",
		"demo3d_lists_area")
	results = {}
	for name in names:
		cue = disc(folder, name)
		if cue is None:
			return 1
		try:
			r, png = run_disc(run, cue, frames, out / name, None, H)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1
		if r["frames"] != H["DEMO_CONTROL_FRAMES"]:
			print(f"FAIL: {name} drew {r['frames']} frames of flight in {frames}, not {H['DEMO_CONTROL_FRAMES']}")
			return 1
		try:
			hashes = read_list_hashes(out / name / "dump", H)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1
		results[name] = (r, png, hashes, out / name / "dump" / "vdp1-vram.bin")
		print(f"{name}: {r['frames']} frames, polygons {r['polys_sum']} (least {r['polys_min']}, most "
			f"{r['polys_max']}); split {r['split_frames']}, alone {r['alone_frames']} frames; "
			f"first hash {hashes[0]:08X}")
	split = results["demo3d_lists"]
	master = results["demo3d_lists_master"]
	control = results["demo3d_lists_control"]
	stale = results["demo3d_lists_stale"]
	if split[0]["alone_frames"] != 0 or master[0]["split_frames"] != 0:
		print("FAIL: the discs did not draw one way each")
		return 1
	n = H["DEMO_CONTROL_FRAMES"]
	differ = [i for i in range(n) if split[2][i] != master[2][i]]
	print(f"lists: {n - len(differ)} of {n} frames the same")
	if differ:
		print(f"FAIL: the lists differ at frames {differ[:10]}")
		return 1
	polys = [k for k in ("polys_sum", "polys_min", "polys_max") if split[0][k] != master[0][k]]
	if polys:
		print(f"FAIL: the polygons differ: {', '.join(polys)}")
		return 1
	vram_same = split[3].read_bytes() == master[3].read_bytes()
	pictures = split[1].read_bytes() == master[1].read_bytes()
	print(f"VDP1 VRAM {'the same' if vram_same else 'differs'}; last pictures {'the same' if pictures else 'differ'}")
	if not vram_same or not pictures:
		print(f"FAIL: {'VDP1 VRAM' if not vram_same else ''}{' and ' if not vram_same and not pictures else ''}"
			f"{'last pictures' if not pictures else ''} differ")
		return 1
	control_differ = [i for i in range(n) if control[2][i] != master[2][i]]
	print(f"control: {len(control_differ)} of {n} frames differ")
	if not control_differ:
		print("FAIL: the control's lists are the master's: the comparison can't see a join out of order")
		return 1
	stale_differ = [i for i in range(n) if stale[2][i] != master[2][i]]
	print(f"cache's control: {len(stale_differ)} of {n} frames differ")
	if not stale_differ:
		print("FAIL: the stale slave's lists are the master's: the comparison can't see the slave's purge missing")
		return 1
	area_differ = [i for i in range(n) if results["demo3d_lists_area"][2][i] != master[2][i]]
	print(f"area purges (#882): {n - len(area_differ)} of {n} frames the same")
	if area_differ:
		print(f"FAIL: the slave's area purges leave something out: the lists differ at frames {area_differ[:10]}")
		return 1
	print("PASS: the same command lists split and alone")
	return 0


def ab(run, folder, frames, out, H):
	"""#871's A/B: the demo split against the master alone, on every placement disc (demo3d and demo3d_pad1 to 5,
	CMakeLists.txt), each both ways, the order turned every other rep; the sign is read rep by rep."""
	reps = ["demo3d"] + [f"demo3d_pad{k}" for k in range(1, AB_PADS + 1)]
	steps = [
		{"frame": ALONE_FRAME - PAD_LEAD_FRAMES, "set": pad(0)},
		{"frame": ALONE_FRAME, "set": pad(INPUT_A)},
		{"frame": ALONE_FRAME + PRESS_FRAMES, "set": pad(0)},
	]
	input_path = out / "input.json"
	input_path.write_text(json.dumps(steps, indent=1))
	faster = 0
	rows = []
	for k, name in enumerate(reps):
		cue = disc(folder, name)
		if cue is None:
			return 1
		order = ("split", "alone") if k % 2 == 0 else ("alone", "split")
		got = {}
		for way in order:
			try:
				r, _ = run_disc(run, cue, frames, out / name / way, input_path if way == "alone" else None, H)
			except ValueError as e:
				print(f"FAIL: {e}")
				return 1
			n = r["split_frames"] if way == "split" else r["alone_frames"]
			if n != r["frames"] or n == 0:
				print(f"FAIL: {name} {way}: {n} of {r['frames']} frames drawn {way}")
				return 1
			fps = r["frames"] * r["rate"] / r["fields"]
			master = (r["split_master_us"] if way == "split" else r["alone_master_us"]) / n / US_PER_MS
			slave = r["split_slave_us"] / n / US_PER_MS if way == "split" else 0.0
			got[way] = (fps, master, slave, r["polys_sum"] / r["frames"])
		(sf, sm, ss, sp), (af, am, _, ap) = got["split"], got["alone"]
		sign = "+" if sf > af else "-"
		faster += sf > af
		rows.append((name, order[0], sf, af, sm, ss, am, sp, ap, sign))
		print(f"{name} ({order[0]} first): split {sf:.2f} fps, alone {af:.2f} fps ({(sf / af - 1) * 100:+.1f} %); "
			f"master {sm:.2f} ms + slave {ss:.2f} ms split, {am:.2f} ms alone; polygons {sp:.1f} / {ap:.1f}  {sign}")
	print(f"split faster in {faster} of {len(reps)} reps; mean split {sum(r[2] for r in rows) / len(rows):.2f} fps, "
		f"alone {sum(r[3] for r in rows) / len(rows):.2f} fps")
	return 0


# --function-order's variant
ORDERED = "ordered"


def parse_variant(text):
	"""NAME=SOURCE:DEFINE,...: (the name, [(source, define)])."""
	name, _, defines = text.partition("=")
	try:
		return name, [placement.parse_define(d) for d in defines.split(",") if d]
	except argparse.ArgumentTypeError as e:
		raise argparse.ArgumentTypeError(f"--variant {text}: {e}")


def layouts(run, folder, count, split, variants, function_order, against, frames, out, H):
	"""#880: the same frames on `count` placements of the functions against each other, for each variant."""
	target = "demo3d_lists" if split else "demo3d_lists_master"
	build = next((p for p in folder.parents if (p / "CMakeCache.txt").is_file()), None)
	if build is None:
		print(f"FAIL: {folder} is in no build folder")
		return 1
	times = {name: [] for name, _ in variants}
	slaves = {name: [] for name, _ in variants}
	first = None
	try:
		path = (folder / target).relative_to(build).as_posix()
		discs = {name: placement.Disc(build, path) for name, _ in variants}
		for name in against:
			# Another disc of the folder on the same orders, its own sources and all (#882)
			variants = [*variants, (name, [])]
			discs[name] = placement.Disc(build, (folder / name).relative_to(build).as_posix())
			times[name], slaves[name] = [], []
		if function_order:
			# The base's code with its functions in the file's order (#703)
			variants = [*variants, (ORDERED, variants[0][1])]
			discs[ORDERED] = placement.Disc(build, path)
			discs[ORDERED].put_first(function_order)
			times[ORDERED], slaves[ORDERED] = [], []
		for seed in range(count):
			turn = variants if seed % 2 == 0 else variants[::-1]
			for name, defines in turn:
				where = out / f"order{seed}" / name
				cue = placement.build(discs[name], where, seed, defines)
				r, _ = run_disc(run, cue, frames, where, None, H)
				lists_got = (r["frames"], r["polys_sum"], read_list_hashes(where / "dump", H))
				first = first or lists_got
				if lists_got != first or r["frames"] != H["DEMO_CONTROL_FRAMES"]:
					print(f"FAIL: order {seed} {name}: {r['frames']} frames, {r['polys_sum']} polygons, not the lists of the "
						"first run")
					return 1
				times[name].append((r["split_master_us"] + r["alone_master_us"]) / r["frames"] / US_PER_MS)
				slaves[name].append(r["split_slave_us"] / r["frames"] / US_PER_MS)
			print(f"order {seed}: " + ", ".join(f"{name} {times[name][-1]:.3f}"
				+ (f" + {slaves[name][-1]:.3f} slave" if split else "") for name, _ in variants) + " ms a frame", flush=True)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1
	base = variants[0][0]
	for name, _ in variants:
		t = times[name]
		mean = sum(t) / len(t)
		line = (f"{name}: master {mean:.3f} ms a frame over {count} placements, {min(t):.3f} to {max(t):.3f} "
			f"({(max(t) / min(t) - 1) * 100:.1f} %), the linker's own {t[0]:.3f}")
		if split:
			line += f"; slave {sum(slaves[name]) / count:.3f}"
		if name != base:
			signs = "".join("+" if a < b else ("-" if a > b else "=") for a, b in zip(t, times[base]))
			line += f"; {(mean / (sum(times[base]) / count) - 1) * 100:+.2f} % on {base}, faster in {signs.count('+')} of {count} {signs}"
		print(line)
	print(f"PASS: the same {first[0]} lists in every run ({first[1]} polygons, first hash {first[2][0]:08X})")
	return 0


def main():
	parser = argparse.ArgumentParser(description="The 3D tech demo's frame rate and polygons on an emulator.")
	parser.add_argument("folder", help="the build folder of the demo, with demo3d.cue")
	parser.add_argument("--frames", type=int, help="frames to run (default %d)" % DEFAULT_FRAMES)
	parser.add_argument("--alone", action="store_true",
		help="press A in the hold: the flight is drawn by the master alone")
	parser.add_argument("--cull", action="store_true",
		help="the cull's control: demo3d_frames against demo3d_frames_nocull (default %d frames)" % CULL_FRAMES)
	parser.add_argument("--lists", action="store_true",
		help="the command lists' check: demo3d_lists against demo3d_lists_master, and its control (default %d frames)"
		% CULL_FRAMES)
	parser.add_argument("--ab", action="store_true",
		help="split against alone on the placement discs, each both ways (default %d frames)" % DEFAULT_FRAMES)
	parser.add_argument("--layouts", type=int, metavar="N",
		help="the master alone's time on N placements of the functions against each other (default %d frames)" % CULL_FRAMES)
	parser.add_argument("--split", action="store_true", help="--layouts with both SH-2s")
	parser.add_argument("--function-order", metavar="FILE", help="--layouts with the base's functions of this file "
		"(satsym order's, #703) first too, as the variant \"ordered\"")
	parser.add_argument("--variant", type=parse_variant, action="append", default=[], metavar="NAME=SOURCE:DEFINE,...",
		help="--layouts on this build of the code too: these sources compiled with these defines")
	parser.add_argument("--against", action="append", default=[], metavar="DISC",
		help="--layouts on this disc of the folder too, demo3d_lists_area for the slave's area purges (#882)")
	parser.add_argument("--base-variant", type=parse_variant, default=("base", []), metavar="NAME=SOURCE:DEFINE,...",
		help="what the variants are compared with (default the build's own code)")
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"demo3d: {e}")
		return 2
	print(f"emulator: {run}")

	H = read_header(Path(__file__).resolve().parent / "demo3d.h")
	out = Path(args.out).resolve() if args.out else Path(tempfile.mkdtemp(prefix="janus-demo3d-"))
	out.mkdir(parents=True, exist_ok=True)
	if sum((args.cull, args.lists, args.ab, args.alone, bool(args.layouts))) > 1:
		print("demo3d: --cull, --lists, --ab, --alone and --layouts go one at a time")
		return 2
	if args.layouts:
		return layouts(run, Path(args.folder).resolve(), args.layouts, args.split, [args.base_variant] + args.variant, args.function_order,
			args.against,
			args.frames or CULL_FRAMES, out, H)
	if args.lists:
		return lists(run, Path(args.folder).resolve(), args.frames or CULL_FRAMES, out, H)
	if args.ab:
		return ab(run, Path(args.folder).resolve(), args.frames or DEFAULT_FRAMES, out, H)
	if args.cull:
		if args.alone:
			print("demo3d: --cull runs both discs split; not with --alone")
			return 2
		return cull(run, Path(args.folder).resolve(), args.frames or CULL_FRAMES, out, H)
	args.frames = args.frames or DEFAULT_FRAMES
	cue = disc(Path(args.folder).resolve(), "demo3d")
	if cue is None:
		return 1

	input_path = None
	if args.alone:
		if args.frames <= ALONE_FRAME + PRESS_FRAMES:
			print(f"demo3d: --alone needs more than {ALONE_FRAME + PRESS_FRAMES} frames")
			return 2
		steps = [
			{"frame": ALONE_FRAME - PAD_LEAD_FRAMES, "set": pad(0)},
			{"frame": ALONE_FRAME, "set": pad(INPUT_A)},
			{"frame": ALONE_FRAME + PRESS_FRAMES, "set": pad(0)},
		]
		input_path = out / "input.json"
		input_path.write_text(json.dumps(steps, indent=1))

	try:
		r, png = run_disc(run, cue, args.frames, out, input_path, H)
	except ValueError as e:
		print(f"FAIL: {e}")
		return 1

	print(f"frame: {png}")
	print(f"hold: {r['hold_polys']} polygons a frame (the still picture under the title)")
	if r["hold_polys"] == 0:
		print("FAIL: the hold drew no polygon")
		return 1
	if r["frames"] == 0 or r["fields"] == 0:
		# A run that ends in the hold (janus check's 1200 frames) has nothing more to measure.
		print(f"flight: not started in {args.frames} frames (still in the hold)")
		return 0
	if r["split_frames"] + r["alone_frames"] != r["frames"]:
		print(f"FAIL: split {r['split_frames']} + alone {r['alone_frames']} frames is not {r['frames']}")
		return 1
	# The A press must have landed in the hold: the whole flight one way or the other.
	if (r["alone_frames"] != 0) != args.alone or (r["split_frames"] != 0) == args.alone:
		print(f"FAIL: split {r['split_frames']} and alone {r['alone_frames']} frames, not all "
			f"{'alone' if args.alone else 'split'}")
		return 1
	rate = r["rate"]
	fps = r["frames"] * rate / r["fields"]
	print(f"flight: {r['frames']} frames in {r['fields']} fields at {rate} Hz, {fps:.2f} frames a second, "
		f"{r['fields'] / r['frames']:.3f} fields a frame")
	print(f"polygons a frame: mean {r['polys_sum'] / r['frames']:.1f}, least {r['polys_min']}, most {r['polys_max']}")
	if r["split_frames"]:
		n = r["split_frames"]
		print(f"both SH-2s, {n} frames: master {r['split_master_us'] / n / US_PER_MS:.2f} ms, "
			f"slave {r['split_slave_us'] / n / US_PER_MS:.2f} ms a frame")
	if r["alone_frames"]:
		n = r["alone_frames"]
		print(f"master alone, {n} frames: master {r['alone_master_us'] / n / US_PER_MS:.2f} ms a frame")
	fails = check_means(r, out / "dump", H, "alone" if args.alone else "split")
	for f in fails:
		print(f"FAIL: {f}")
	if fails:
		return 1
	print("PASS: the means' row shows its turn, and its turns are the run's sums on the same frames")
	return 0


if __name__ == "__main__":
	sys.exit(main())
