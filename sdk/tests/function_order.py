#!/usr/bin/env python3
"""
Name:         function_order.py
Description:  Makes a disc's function order (#703): traces what frames of it read through the caches of the master and
              the slave on the native emulator, and has satsym order find the order of the functions that misses least.
Version:      0.2.0
Created:      24-12-2026
Modified:     29-12-2026 (0.2.0: the slave's traces, the overlays' orders, a pad's input file; the emulator's MCP
              server in place of its gdb one)
Author:       Sebastian Toyos

    py sdk/tests/function_order.py build/sdk tests/bench/bench --frame 960 --frame 1210 --out bench.order
    py sdk/tests/function_order.py build game --frame 4500 --input race.json --out game.order --overlay RACE race.order

The disc is one of an SDK's or a game's build, by its path in it without suffix (with its .elf, .map, .bin and .cue).
The file goes to saturn_add_disc's FUNCTION_ORDER. Pick frames where the program is slow and different from each other:
the order is as good as they are typical. Make it again when the code of those functions changes: an old one does no
harm, it is then an order like any other. A disc that plays by itself needs nothing more; one that waits for a pad takes
--input, the steps file the frame checks take (framecheck.py's: [{"frame": N, "set": {bus fields}}], frames counted from
the power-on): the run to each frame is then made with it and the traces start from its saved state.

Both SH-2s are traced, each with a run of its own to the frame (--cpu master or slave for one alone). --steps is the
master's; the slave's trace covers the same time, the master's cycles of those instructions, since a slave that waits in a
short loop runs several instructions for each of the master's, and counting them would end its trace before its work.
Each CPU has its own cache, so each trace is run in one, and satsym order makes the sum of their misses least, each
CPU's times its weight
(--master-weight, --slave-weight, 1 each). One order serves both, so where they want different ones the weights say
which the frame waits for: a program whose slave is the late one gives --slave-weight 4. A slave that isn't running at a
frame is left out of that frame, with a line saying so.

--overlay NAME FILE (saturn_add_overlay's FUNCTION_ORDER) also orders an overlay's functions, into FILE: the overlay
must be in its region at every traced frame, which is checked against the disc's NAME.OVL.

Why a trace, when the native has --profile: how many times each instruction ran doesn't say what was between two of
them, which is what decides if a line is still in the cache. Models of the cache on those counts guessed the times of 16
measured orders with a correlation of 0.2 to 0.6; the cache simulated over a trace, 0.97 (docs/decisions.md).

How: the emulator's MCP server (--mcp) runs to the frame and steps one SH-2 an instruction at a time, some 10,000 a
second, giving its registers at each one. An instruction is a fetch of the longword that holds it, and its own operation
says what it read. What goes through the cache-through partition isn't there, nor a write (a write that misses loads no
line), and an associative purge isn't followed; a purge of the whole cache is. The first instructions of a trace find the
cache empty. A loop that reads the same longwords turn after turn is kept twice: the cache is after the further turns as
it was after the second, wherever the functions lie, and satsym order then reads a waiting slave's trace in its time.
"""

import argparse
import json
import re
import struct
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import framecheck                                                                       # noqa: E402

# A field of a busy master is some 250,000 instructions.
STEPS = 250000
# Steps and registers sent before their answers are read.
BATCH = 200
# The longest turn of a loop, in accesses, whose repeats are left out of a trace. So few lines can't push each other out.
LOOP_MOST = 16
# The emulators running at once.
AT_ONCE = 2
# The registers as a list: R0 to R15, then PC, PR and GBR.
PC, GBR = 16, 18
# The work RAMs (SH7604 addresses), where a program's code is.
RAMS = ((0x00200000, 0x100000), (0x06000000, 0x100000))
READ_MOST = 0x10000
# The longest the emulator's run tool takes in one call.
RUN_MOST = 36000
CACHED_END = 0x20000000
DATA = 1
# A whole cache's purge in the trace, which satsym order empties the cache at.
PURGE = 2
NOP = 0x0009
# The cache control register and its purge bit (SH7604 hardware manual, 8.4.6).
CCR = 0xFFFFFE92
CCR_CP = 0x10
OVERLAY_HEADER = 32


class Emulator:
	"""The emulator's MCP server with a disc loaded."""

	def __init__(self, run, files, cue):
		command = [str(run.path), "--mcp", "--bios", run.bios, "--files", str(files)]
		self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
			encoding="utf-8", errors="replace")
		self.sent = 0
		args = {"disc": str(cue)}
		if run.cdblock_firmware:
			args["cdblock_firmware"] = str(run.cdblock_firmware)
		self.call("load", args)

	def send(self, calls):
		lines = []
		for name, arguments in calls:
			self.sent += 1
			lines.append(json.dumps({"jsonrpc": "2.0", "id": self.sent, "method": "tools/call",
				"params": {"name": name, "arguments": arguments}}) + "\n")
		self.process.stdin.write("".join(lines))
		self.process.stdin.flush()

	def reply(self):
		line = self.process.stdout.readline()
		if not line:
			raise ValueError("the emulator closed its MCP server")
		answer = json.loads(line)
		result = answer.get("result")
		if result is None or result.get("isError"):
			raise ValueError("the emulator: " + (result["content"][0]["text"] if result else json.dumps(answer["error"])))
		return json.loads(result["content"][0]["text"])

	def call(self, name, arguments):
		self.send([(name, arguments)])
		return self.reply()

	def run(self, frames):
		while frames > 0:
			self.call("run", {"frames": min(frames, RUN_MOST)})
			frames -= RUN_MOST

	def memory(self):
		"""The work RAMs' bytes, by their first address."""
		out = {}
		for base, size in RAMS:
			parts = [self.call("read_memory", {"address": f"{base + at:08X}", "length": READ_MOST})["hex"]
				for at in range(0, size, READ_MOST)]
			out[base] = bytes.fromhex("".join(parts))
		return out

	def registers(self, cpu):
		return self.call("registers", {"cpu": cpu})[cpu]

	def steps(self, cpu, count, span=None):
		"""The CPU's registers before each of its next `count` instructions, or, with `span`, of those it runs in that
		many cycles. self.cycles is left with the cycles they took."""
		now = self.registers(cpu)
		start = now["cycles"]
		done = 0
		self.cycles = 0
		while self.cycles < span if span is not None else done < count:
			batch = BATCH if span is not None else min(BATCH, count - done)
			# A step ends the frames it crosses too: the emulator's own limit of 60 is what a halted CPU stops at
			calls = [("step", {"what": cpu}), ("registers", {"cpu": cpu})] * batch
			# A thread writes, so that neither pipe's buffer can fill with nobody reading
			writer = threading.Thread(target=self.send, args=(calls,), daemon=True)
			writer.start()
			for _ in range(batch):
				if span is None or self.cycles < span:
					yield [int(x, 16) for x in now["r"]] + [int(now[n], 16) for n in ("pc", "pr", "gbr")]
				stop = self.reply()["stop"]
				now = self.reply()[cpu]
				if stop["kind"] != "step":
					raise ValueError(f"the {cpu} stopped stepping: {stop['kind']}")
				self.cycles = now["cycles"] - start
			writer.join()
			done += batch

	def close(self):
		self.process.kill()
		self.process.wait()


def reads(op, r):
	"""The addresses an instruction reads (SH7604 manual, table 2.12 to 2.17's addressing), by its registers."""
	top, n, m, low = op >> 12, op >> 8 & 15, op >> 4 & 15, op & 15
	if top == 0x6 and low in (0, 1, 2, 4, 5, 6):		# MOV @Rm,Rn and @Rm+,Rn
		return (r[m],)
	if top == 0x5:						# MOV.L @(disp,Rm),Rn
		return (r[m] + low * 4,)
	if top == 0xD:						# MOV.L @(disp,PC),Rn
		return ((r[PC] & ~3) + 4 + (op & 0xFF) * 4,)
	if top == 0x9:						# MOV.W @(disp,PC),Rn
		return (r[PC] + 4 + (op & 0xFF) * 2,)
	if top == 0x0 and low in (0xC, 0xD, 0xE):		# MOV @(R0,Rm),Rn
		return (r[0] + r[m],)
	if top in (0x0, 0x4) and low == 0xF:			# MAC.L and MAC.W
		return (r[n], r[m])
	if top == 0x8 and n in (4, 5):				# MOV.B and MOV.W @(disp,Rm),R0
		return (r[m] + low * (n - 3),)
	if top == 0xC and n in (4, 5, 6):			# MOV @(disp,GBR),R0
		return (r[GBR] + (op & 0xFF) * (1 << (n - 4)),)
	if top == 0x4 and low in (6, 7) and m < 3:		# LDS.L and LDC.L @Rm+
		return (r[n],)
	return ()


def purges(op, r):
	"""Whether the instruction purges the whole cache: a byte written to CCR with CP set."""
	top, n, m = op >> 12, op >> 8 & 15, op >> 4 & 15
	if top == 0x2 and op & 15 == 0:				# MOV.B Rm,@Rn
		address, value = r[n], r[m]
	elif op >> 8 == 0xC0:					# MOV.B R0,@(disp,GBR)
		address, value = r[GBR] + (op & 0xFF), r[0]
	elif op >> 8 == 0x80:					# MOV.B R0,@(disp,Rn)
		address, value = r[m] + (op & 15), r[0]
	elif top == 0x0 and op & 15 == 4:			# MOV.B Rm,@(R0,Rn)
		address, value = r[0] + r[n], r[m]
	else:
		return False
	return address & 0xFFFFFFFF == CCR and value & CCR_CP != 0


def word_at(memory, address):
	address &= 0x1FFFFFFF
	for base, data in memory.items():
		if base <= address < base + len(data) - 1:
			return data[address - base] << 8 | data[address - base + 1]
	return NOP


def loop_trim(out):
	"""Takes back the last turn of a loop whose two turns before it read the same."""
	for turn in range(1, LOOP_MOST + 1):
		if len(out) >= 3 * turn and out[-turn:] == out[-2 * turn:-turn] == out[-3 * turn:-2 * turn]:
			del out[-turn:]
			return


def trace_write(emulator, cpu, memory, steps, span, path):
	"""The longwords the CPU reads through its cache in its next instructions (Emulator.steps), as satsym order takes
	them; the instructions it ran."""
	out = []
	last = None
	count = 0
	for r in emulator.steps(cpu, steps, span):
		count += 1
		op = word_at(memory, r[PC])
		fetch = r[PC] & ~3
		if r[PC] < CACHED_END and fetch != last:
			out.append(fetch)
			last = fetch
			loop_trim(out)
		for address in reads(op, r):
			address &= 0xFFFFFFFF
			if address < CACHED_END:
				out.append(address & ~3 | DATA)
				loop_trim(out)
		if purges(op, r):
			out.append(PURGE)
			last = None
	path.write_bytes(struct.pack(f">{len(out)}I", *out))
	return count


def state_save(run, cue, frame, input_path, folder):
	"""The state after `frame` frames of the disc run with the input file's steps."""
	steps = [s for s in framecheck.check_input(input_path, 1 << 30) if s["frame"] < frame]
	state = folder / f"frame{frame}.state"
	command = [str(run.path), str(cue), str(frame), run.bios, "--save-state", f"{frame}:{state}"]
	if steps:
		part = folder / f"frame{frame}.input.json"
		part.write_text(json.dumps(steps), encoding="utf-8")
		command += ["--input", str(part)]
	if run.cdblock_firmware:
		command += ["--cdblock-firmware", str(run.cdblock_firmware)]
	done = subprocess.run(command, capture_output=True, text=True)
	if not state.is_file():
		raise ValueError(f"frame {frame}: no state: {(done.stderr or done.stdout)[-300:]}")
	return state


def overlay_places(map_path, discs_folder, names):
	"""(name, its region's address, its file's header) of each overlay."""
	text = map_path.read_text(encoding="utf-8", errors="replace")
	places = []
	for name in names:
		at = re.search(rf"^\.overlay\.{re.escape(name)}\s+0x([0-9a-f]+)", text, re.M)
		if not at:
			raise ValueError(f"{map_path.name} has no section .overlay.{name}")
		header = (discs_folder / f"{name}.OVL").read_bytes()[:OVERLAY_HEADER]
		places.append((name, int(at.group(1), 16) & 0x1FFFFFFF, header))
	return places


def trace(run, build, base, frame, cpu, state, places, steps, span, path):
	"""One trace in an emulator of its own: the instructions run and the cycles they took. None when the slave isn't
	running at the frame."""
	emulator = Emulator(run, build, base.with_suffix(".cue"))
	try:
		if state:
			emulator.call("load_state", {"file": str(state)})
		else:
			emulator.run(frame)
		if not emulator.registers(cpu)["running"]:
			return None
		memory = emulator.memory()
		for name, address, header in places:
			ram = next((b for b in memory if b <= address < b + len(memory[b])), None)
			if ram is None or memory[ram][address - ram:address - ram + OVERLAY_HEADER] != header:
				raise ValueError(f"frame {frame}: the overlay {name} isn't in its region")
		count = trace_write(emulator, cpu, memory, steps, span, path)
		return count, emulator.cycles
	finally:
		emulator.close()


def main():
	parser = argparse.ArgumentParser(description="Makes a disc's function order from traces of its frames (#703).")
	parser.add_argument("build", help="the build's folder")
	parser.add_argument("disc", help="the disc's path in it without suffix, as samples/demo3d/demo3d")
	parser.add_argument("--frame", action="append", type=int, required=True, metavar="N",
		help="a frame of the run to trace from, power on being 0 (more than one: again)")
	parser.add_argument("--steps", type=int, default=STEPS, help=f"instructions a trace (default {STEPS}, about a field)")
	parser.add_argument("--functions", type=int, help="how many functions to order (satsym order's own default without it)")
	parser.add_argument("--out", required=True, metavar="FILE", help="the program's order")
	parser.add_argument("--overlay", action="append", nargs=2, default=[], metavar=("NAME", "FILE"),
		help="order this overlay's functions too, into FILE (more than one: again)")
	parser.add_argument("--input", metavar="FILE", help="the pad's steps, as the frame checks take them")
	parser.add_argument("--cpu", choices=("both", "master", "slave"), default="both", help="the SH-2s to trace")
	parser.add_argument("--master-weight", type=int, default=1, help="what a miss of the master's counts")
	parser.add_argument("--slave-weight", type=int, default=1, help="what a miss of the slave's counts")
	parser.add_argument("--traces", metavar="FOLDER", help="keep the traces there")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	build = Path(args.build).resolve()
	with tempfile.TemporaryDirectory(prefix="janus-order-", dir=build) as temporary:
		folder = Path(args.traces).resolve() if args.traces else Path(temporary)
		folder.mkdir(parents=True, exist_ok=True)
		base = build / args.disc
		try:
			run = framecheck.resolve_run(args)
			if run.kind != "native":
				raise ValueError("the trace needs the native's MCP server")
			cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
			tools = re.search(r"^SATURN_HOST_TOOLS:\w+=(.+)$", cache, re.M)
			satsym = next((p for p in (Path(tools.group(1)) / n for n in ("satsym", "satsym.exe")) if p.is_file()), None) \
				if tools else None
			if satsym is None:
				raise ValueError("no satsym in the build's SATURN_HOST_TOOLS")
			places = overlay_places(base.with_suffix(".map"), base.parent / f"{base.name}.overlays",
				[name for name, _ in args.overlay])
			cpus = ("master", "slave") if args.cpu == "both" else (args.cpu,)
			with ThreadPoolExecutor(AT_ONCE) as pool:
				states = {}
				if args.input:
					saved = pool.map(lambda f: state_save(run, base.with_suffix(".cue"), f, args.input, Path(temporary)),
						args.frame)
					states = dict(zip(args.frame, saved))

				def frame_traces(frame):
					"""The frame's traces: the master's first, whose cycles are the slave's time."""
					out = []
					master = trace(run, build, base, frame, "master", states.get(frame), places, args.steps, None,
						folder / f"frame{frame}.master.trace")
					if "master" in cpus:
						out.append((frame, "master", folder / f"frame{frame}.master.trace", master))
					if "slave" in cpus:
						path = folder / f"frame{frame}.slave.trace"
						out.append((frame, "slave", path,
							trace(run, build, base, frame, "slave", states.get(frame), places, None, master[1], path)))
					return out

				traced = [t for frame in pool.map(frame_traces, args.frame) for t in frame]
		except (ValueError, OSError) as e:
			print(f"FAIL {e}")
			return 1
		command = [str(satsym), "order", str(base.with_suffix(".map")), "--out", args.out,
			"--master-weight", str(args.master_weight), "--slave-weight", str(args.slave_weight)]
		for frame, cpu, path, result in traced:
			if result is None:
				print(f"frame {frame}: the {cpu} isn't running: not traced")
				continue
			count, cycles = result
			print(f"frame {frame} {cpu}: {path.stat().st_size // 4} accesses of {count} instructions in {cycles} cycles")
			command += ["--slave", str(path)] if cpu == "slave" else [str(path)]
		if all(result is None for *_, result in traced):
			print("FAIL nothing was traced")
			return 1
		for name, out in args.overlay:
			command += ["--overlay", name, out]
		if args.functions:
			command += ["--functions", str(args.functions)]
		sys.stdout.flush()
		return subprocess.run(command).returncode


if __name__ == "__main__":
	sys.exit(main())
