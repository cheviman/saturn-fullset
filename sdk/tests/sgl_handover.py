"""
Name:         sgl_handover.py
Description:  libsgl's hand-over of the VDP2 registers on the native emulator (#571): builds sdk/tests/sgl_handover
              from a reference build of the sdk, runs each disc to frame 1380 with --dump and --events over its last
              frames, and compares the VDP2 writes of each frame and the registers in the dump with
              spec/sgl/system.md; the tv run's slTVOff and slTVOn calls against #250's steps.
Version:      0.1.3
Created:      08-12-2026
Modified:     16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.1.1: lost is the frame without its register step, #582; 0.1.2: the tree's Janus,
              buildtree.janus_args, #622)
Author:       Sebastian Toyos

What is expected is read from spec/sgl/system.md at run time, never copied here, because the spec is the reference
(docs/cleanroom.md):

- "One frame with nothing drawn": a frame's transfer is 144 writes, offsets 0x000 to 0x11E, in that order, each the
  value the register holds (the dump's, TVSTAT, HCNT and VCNT aside, which VDP2 itself changes);
- VDP2_EXTEN and VDP2_RAMCTL: v_exten's and v_ramctl's dumps hold the value written, v_direct's 1327, and v_f1 (SynchConst
  1) and v_f2 (SynchConst 2) wrote the block in 6 of 6 and 3 of 6 of the last 6 frames before the dump;
- slTVOff's record (#250): the steps, each slTVOff's one write of 0100 to TVMD inside the call, none for slTVOn, and the
  value the three transfers after each step write, which the last call decides.

The scroll run isn't one of system.md's: slScrPosNbg0(12.5, -3.25), slTVOff and slColOffsetA(1, 2, 3) once, whose
registers are scroll.md's rules for those arguments (sgl_registers.py checks the rules themselves on the PC) and
system.md's 0100 for TVMD; it shows a scroll function's registers reach VDP2, as every register of the copy does.

Not judged, printed: when each transfer starts after its V-blank-in, against system.md's 152 (SGL's own handler; libsgl
starts an SCU DMA from Janus's V-blank-in callback, vdp_frame.c, #582; //? the console's cost of either isn't
measured, decisions.md), and the
V-blank-in handler's length in master cycles, from the interrupt to the handler's second IMS write, the one that
puts the mask back, in the frames with a transfer and the frames without.

    py sdk/tests/sgl_handover.py <reference> [--keep FOLDER] [--control lost|quiet|clear] [--sdk DIR] [emulator options]

The controls, each of which must fail: lost, the frame sends no registers at the V-blank-in (what libsgl before #571
gave: a vdp2_sync from Janus's V-blank-in callback, whose request Janus's handler loses); quiet, slTVOff without its write during the call; clear,
slTVOff as Janus's vdp2_tvmd_display_clear (TVMD 0000).
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache

HERE = Path(__file__).resolve().parent
SYSTEM_MD = HERE.parent.parent / "spec" / "sgl" / "system.md"
MAP_H = HERE.parent / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp" / "vdp2" / "map.h"
PROJECT = HERE / "sgl_handover"
CONTROLS = ("lost", "quiet", "clear")

# The dump's frame and the events' window: the last frames before it (system.md reads the last 6).
FRAMES = 1380
WINDOW_FROM = 1372
WINDOW_FRAMES = 6
# The tv run's window: main is reached near frame 855 and system.md's program near frame 855 (sgl_system.py);
# slInitSystem, the 8 frames and #250's 9 steps of 3 frames end some 50 frames later. //? The start frame moves with
# the BIOS's boot of the disc: a step whose marks aren't in the window fails, it isn't missed.
TV_FROM = 780
TV_TO = 1080

# The native's --events lines: an interrupt (level, vector) and a bus access (kind, size, address, value).
EVENT = re.compile(r"ev (\w+)(?: l=\d+)?(?: v=([0-9a-f]+))?(?: a=([0-9a-f]+) v=([0-9a-f]+))? m=([0-9a-f]+) mc=(\d+)")
# The V-blank-in's vector (SCU interrupt 0, vector 40H: ST-097-R5, the SCU's interrupt table, as Janus's scu/ic.h
# numbers it), VDP2's registers on the bus as --events prints them (25F80000H's 27 bits), the SCU's IMS and VER.
VBLANK_IN_VECTOR = 0x40
VDP2_REGS = 0x05F80000
SCU_IMS = 0x05FE00A0
SCU_VER = 0x05FE00C8
ADDRESS_BITS = 0x07FFFFFF

RUNS = ("f1", "f2", "exten", "ramctl", "direct", "scroll", "tv")


class SpecError(Exception):
	pass


def search(pattern, text, what):
	m = re.search(pattern, text, re.S)
	if not m:
		raise SpecError(f"system.md: {what} isn't in it as this script reads it")
	return m


def read_spec():
	"""What system.md gives: the transfer, the runs' dumps and frame counts, and #250's steps and values."""
	text = SYSTEM_MD.read_text(encoding="utf-8")
	spec = {}
	m = search(r"- at (\d+): VDP2, (\d+) writes, offsets 0x([0-9A-F]+) to 0x([0-9A-F]+), each the value the register "
		r"already holds", text, "the frame's transfer (\"at 152: VDP2, 144 writes\")")
	spec["at"], count, first, last = int(m.group(1)), int(m.group(2)), int(m.group(3), 16), int(m.group(4), 16)
	spec["offsets"] = list(range(first, last + 2, 2))
	if len(spec["offsets"]) != count:
		raise SpecError(f"system.md: {count} writes from 0x{first:03X} to 0x{last:03X} aren't one a word")
	spec["exten"] = ("EXTEN", int(search(r"in v_exten, .*?the dump at frame 1200 holds ([0-9A-F]{4})", text,
		"v_exten's dump").group(1), 16))
	spec["ramctl"] = ("RAMCTL", int(search(r"in v_ramctl, .*?the dump at frame 1200 holds ([0-9A-F]{4})", text,
		"v_ramctl's dump").group(1), 16))
	spec["direct"] = ("RAMCTL", int(search(r"in v_direct, .*?the dump holds ([0-9A-F]{4})", text,
		"v_direct's dump").group(1), 16))
	for run, const in (("f1", 1), ("f2", 2)):
		m = search(rf"v_{run} \(SynchConst {const}\) wrote them in (\d+) of (\d+)", text, f"v_{run}'s frames")
		spec[f"{run}_frames"] = (int(m.group(1)), int(m.group(2)))
	m = search(r"Measured \(#250\): .*?the chip-register events of (\d+) steps, each with its calls between two marks "
		r"and three slSynch after them, against the same steps without the calls: (.*?)\. Each slTVOff has one write of "
		r"([0-9A-F]{4}) to TVMD \(0x25F80000\) inside the call, and the three transfers after it, [^,]*, write "
		r"([0-9A-F]{4})\. slTVOn has no write inside the call, and the three transfers after it write ([0-9A-F]{4})\. "
		r"The last call before a transfer decides its value", text, "slTVOff's #250 record")
	steps = []
	for item in re.split(r", (?:then |and )?", m.group(2)):
		calls = re.fullmatch(r"(slTVO(?:ff|n))(?: and (slTVO(?:ff|n)) together)?", item.strip())
		if not calls:
			raise SpecError(f"system.md: #250's step '{item}' can't be read")
		steps.append("".join("F" if c == "slTVOff" else "N" for c in calls.groups() if c))
	if len(steps) != int(m.group(1)):
		raise SpecError(f"system.md: #250 says {m.group(1)} steps and lists {len(steps)}")
	spec["steps"] = steps
	spec["off_in_call"], spec["off_frames"], spec["on_frames"] = (int(m.group(k), 16) for k in (3, 4, 5))
	return spec


def register_offsets():
	offsets = {}
	for line in MAP_H.read_text(encoding="utf-8").splitlines():
		m = re.match(r"#define\s+(\w+)\s+(0x[0-9A-Fa-f]+)UL", line)
		if m:
			offsets[m.group(1)] = int(m.group(2), 16)
	return offsets


def write_steps(folder, steps):
	folder.mkdir(parents=True, exist_ok=True)
	(folder / "tv_steps.h").write_text("/* system.md's #250 steps, written by sgl_handover.py */\n#define TV_STEPS { "
		+ ", ".join(f'"{s}"' for s in steps) + " }\n", encoding="utf-8", newline="\n")


def frames_of(lines):
	"""The window's frames, each from a V-blank-in to the next: its interrupt's cycle, its VDP2 register writes as
	(offset, value, cycle) and its IMS writes' cycles; and the marks (reads of VER) with their cycles, in order with
	the VDP2 writes, as [("mark", cycle) or ("vdp2", offset, value, cycle)]."""
	frames, stream = [], []
	cur = None
	for line in lines:
		m = EVENT.match(line)
		if not m:
			continue
		kind, vector, address, value, _pc, mc = m.groups()
		mc = int(mc)
		if kind == "irq" and vector is not None and int(vector, 16) == VBLANK_IN_VECTOR:
			cur = {"irq": mc, "vdp2": [], "ims": []}
			frames.append(cur)
			stream.append(("irq", mc))
			continue
		if address is None:
			continue
		address = int(address, 16) & ADDRESS_BITS
		if kind.startswith("r") and address == SCU_VER:
			stream.append(("mark", mc))
		elif kind.startswith("w") and VDP2_REGS <= address < VDP2_REGS + 0x200:
			write = (address - VDP2_REGS, int(value, 16) & 0xFFFF, mc)
			stream.append(("vdp2",) + write)
			if cur is not None:
				cur["vdp2"].append(write)
		elif kind.startswith("w") and address == SCU_IMS and cur is not None:
			cur["ims"].append(mc)
	return frames, stream


def is_transfer(frame, offsets, first=False):
	"""Whether the frame writes the block, and nothing else; with first, the block as its first writes: in the tv
	run the next step's slTVOff writes TVMD in the same frame, after the block."""
	written = [o for o, _v, _c in frame["vdp2"]]
	return (written[:len(offsets)] if first else written) == offsets


def handler_cycles(frame):
	"""The V-blank-in handler's length: from the interrupt to its second IMS write, which puts the mask back."""
	return frame["ims"][1] - frame["irq"] if len(frame["ims"]) >= 2 else None


def span(values):
	values = [v for v in values if v is not None]
	return f"{min(values)} to {max(values)}" if values else "none"


def run_disc(run, cue, out, frames, window, dump):
	out.mkdir(parents=True, exist_ok=True)
	cmd = [str(run.path), str(cue), str(frames), run.bios, f"--events={window[0]}-{window[1]}"]
	if dump:
		cmd += ["--dump", str(out / "dump")]
	with open(out / "events.txt", "w", encoding="utf-8") as ev, open(out / "stderr.txt", "w", encoding="utf-8") as err:
		code = subprocess.run(cmd, stdout=ev, stderr=err, cwd=out).returncode
	if code != 0:
		raise RuntimeError(f"{cue.name}: the emulator exited {code}: see {out / 'stderr.txt'}")
	with open(out / "events.txt", encoding="utf-8") as ev:
		return frames_of(ev)


def dump_regs(out):
	data = (out / "dump" / "vdp2-regs.bin").read_bytes()
	return [int.from_bytes(data[k:k + 2], "big") for k in range(0, len(data), 2)]


def check_frames(name, frames, spec, regs, want, skip):
	"""The last WINDOW_FRAMES whole frames: how many transfer the block, that no other frame writes VDP2, and that each
	transfer's values are the dump's."""
	fails = []
	last = frames[-(WINDOW_FRAMES + 1):-1]
	if len(last) < WINDOW_FRAMES:
		return [f"{name}: {len(last)} whole frames in the window, where {WINDOW_FRAMES} are read"], last
	transfers = [f for f in last if is_transfer(f, spec["offsets"])]
	if len(transfers) != want[0] or len(last) != want[1]:
		fails.append(f"{name}: the block written in {len(transfers)} of {len(last)} frames, where system.md gives "
			f"{want[0]} of {want[1]}")
	for f in last:
		if f["vdp2"] and not is_transfer(f, spec["offsets"]):
			fails.append(f"{name}: a frame with {len(f['vdp2'])} VDP2 writes that aren't the block "
				f"(first at 0x{f['vdp2'][0][0]:03X})")
	for f in transfers:
		for offset, value, _c in f["vdp2"]:
			if offset not in skip and value != regs[offset >> 1]:
				fails.append(f"{name}: a transfer wrote {value:04X} to 0x{offset:03X}, where the dump holds "
					f"{regs[offset >> 1]:04X}")
				break
	return fails, last


def check_tv(frames, stream, spec, offsets):
	"""#250's steps: each step's TVMD writes between its two marks, and the three transfers' TVMD after it."""
	fails = []
	marks = [k for k, e in enumerate(stream) if e[0] == "mark"]
	if len(marks) != 2 * len(spec["steps"]):
		return [f"tv: {len(marks)} marks in the window, where the {len(spec['steps'])} steps make "
			f"{2 * len(spec['steps'])}"], []
	tvmd = offsets["TVMD"]
	starts = []
	for s, step in enumerate(spec["steps"]):
		inside = stream[marks[2 * s] + 1:marks[2 * s + 1]]
		if any(e[0] == "irq" for e in inside):
			fails.append(f"tv step {s + 1} ({step}): a V-blank-in between its marks; its calls can't be told apart")
			continue
		writes = [e for e in inside if e[0] == "vdp2"]
		want = [(tvmd, spec["off_in_call"])] * step.count("F")
		got = [(e[1], e[2]) for e in writes]
		if got != want:
			fails.append(f"tv step {s + 1} ({step}): during the calls " + (", ".join(f"{v:04X} to 0x{o:03X}" for o, v
				in got) or "no VDP2 write") + ", where system.md gives " + (", ".join(f"{v:04X} to TVMD" for _o, v
				in want) or "none"))
		after = [f for f in frames if f["irq"] > stream[marks[2 * s + 1]][1]][:3]
		value = spec["off_frames"] if step[-1] == "F" else spec["on_frames"]
		for f in after:
			if not is_transfer(f, spec["offsets"], first=True):
				fails.append(f"tv step {s + 1} ({step}): a frame after it without the block")
				continue
			starts.append(next(c for o, _v, c in f["vdp2"] if o == tvmd) - f["irq"])
			written = next(v for o, v, _c in f["vdp2"] if o == tvmd)
			if written != value:
				fails.append(f"tv step {s + 1} ({step}): a transfer after it wrote TVMD {written:04X}, where system.md "
					f"gives {value:04X}")
	return fails, starts


def main():
	parser = argparse.ArgumentParser(description="libsgl's hand-over of the VDP2 registers on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--control", choices=CONTROLS, help="build a control that must fail: " + ", ".join(CONTROLS))
	parser.add_argument("--sdk", metavar="DIR", help="the sdk/ the discs link (default: the reference's), e.g. an "
		"older tree's, to measure it with this test")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if not args.reference:
		parser.print_usage(sys.stderr)
		return 2
	try:
		run = framecheck.resolve_run(args)
		spec = read_spec()
	except (ValueError, SpecError) as e:
		print(f"FAIL {e}")
		return 2
	if run.kind != "native":
		print("sgl_handover.py: --events and --dump are the native emulator's (chevoz_headless)", file=sys.stderr)
		return 2
	print(f"emulator: {run}")
	print(f"system.md: the block {len(spec['offsets'])} writes at {spec['at']}; v_f1 {spec['f1_frames']}, "
		f"v_f2 {spec['f2_frames']}; #250 steps {' '.join(spec['steps'])}")
	offsets = register_offsets()
	skip = {offsets[r] for r in ("TVSTAT", "HCNT", "VCNT")}

	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-sgl_handover-"))
	base.mkdir(parents=True, exist_ok=True)
	build = Path(args.reference).resolve()
	entries = read_cache(build / "CMakeCache.txt")
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	write_steps(base / "steps", spec["steps"])
	configure = [cmake, "-S", str(PROJECT), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={Path(args.sdk or entries['CMAKE_HOME_DIRECTORY']).resolve().as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", f"-DSGL_HANDOVER_CONTROL={args.control or ''}",
		f"-DSGL_HANDOVER_STEPS_DIR={(base / 'steps').as_posix()}"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	# The reference tree's Janus, built once per tree, unless these options change it (#622).
	configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(base / "build")]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

	fails = []
	with_block, without = [], []
	starts = []
	for name in RUNS:
		cue = base / "build" / f"sgl_handover_{name}.cue"
		out = base / name
		try:
			if name == "tv":
				frames, stream = run_disc(run, cue, out, TV_TO, (TV_FROM, TV_TO), dump=False)
			else:
				frames, stream = run_disc(run, cue, out, FRAMES, (WINDOW_FROM, FRAMES), dump=True)
		except RuntimeError as e:
			fails.append(str(e))
			print(f"FAIL {e}")
			continue
		if name == "tv":
			got, tv_starts = check_tv(frames, stream, spec, offsets)
			fails += got
			print(f"{'FAIL' if got else 'ok  '} tv: #250's {len(spec['steps'])} steps; TVMD written "
				f"{span(tv_starts)} cycles after the V-blank-in (system.md's SGL: 163 to 171, //?)")
			for line in got:
				print("     " + line)
			continue
		regs = dump_regs(out)
		want = spec["f2_frames"] if name == "f2" else spec["f1_frames"]
		got, last = check_frames(name, frames, spec, regs, want, skip)
		if name in ("exten", "ramctl", "direct"):
			reg, value = spec[name]
			if regs[offsets[reg] >> 1] != value:
				got.append(f"{name}: the dump's {reg} is {regs[offsets[reg] >> 1]:04X}, where system.md gives {value:04X}")
		elif name == "scroll":
			# scroll.md's rules for the scroll run's calls: a FIXED's high and low 16 bits in the register pair
			# (12.5 is 000C.8000, -3.25 FFFC.C000), the color offsets as given, and system.md's TVMD after slTVOff.
			for reg, value in (("SCXIN0", 0x000C), ("SCXDN0", 0x8000), ("SCYIN0", 0xFFFC), ("SCYDN0", 0xC000),
					("COAR", 0x0001), ("COAG", 0x0002), ("COAB", 0x0003), ("TVMD", spec["off_frames"])):
				if regs[offsets[reg] >> 1] != value:
					got.append(f"scroll: the dump's {reg} is {regs[offsets[reg] >> 1]:04X}, where the calls give {value:04X}")
		fails += got
		block = [f for f in last if is_transfer(f, spec["offsets"])]
		with_block += [handler_cycles(f) for f in block]
		without += [handler_cycles(f) for f in last if not f["vdp2"]]
		starts += [f["vdp2"][0][2] - f["irq"] for f in block]
		print(f"{'FAIL' if got else 'ok  '} {name}: the block in {len(block)} of {len(last)} frames")
		for line in got[:6]:
			print("     " + line)
	print(f"the block starts {span(starts)} master cycles after its V-blank-in (system.md's SGL: {spec['at']}, //?)")
	print(f"V-blank-in handler, interrupt to its mask put back: {span(with_block)} cycles in frames with the block, "
		f"{span(without)} without")
	print("ok" if not fails else f"FAIL {len(fails)}")
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
