#!/usr/bin/env python3
"""
Name:         function_order.py
Description:  Makes a disc's function order (#703): traces what frames of it read through the master's cache on the native
              emulator, and has satsym order find the order of the functions that misses least.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/function_order.py build/sdk tests/bench/bench --frame 960 --frame 1210 --out bench.order

The disc is one of an SDK's or a game's build, by its path in it without suffix (with its .elf, .map, .bin and .cue).
The file goes to saturn_add_disc's FUNCTION_ORDER. Pick frames where the program is slow and different from each other:
the order is as good as they are typical. Make it again when the code of those functions changes: an old one does no
harm, it is then an order like any other.

Why a trace, when the native has --profile: how many times each instruction ran doesn't say what was between two of
them, which is what decides if a line is still in the cache. Models of the cache on those counts guessed the times of 16
measured orders with a correlation of 0.2 to 0.6; the cache simulated over a trace, 0.97 (docs/decisions.md).

Only the master is traced: what the slave runs is ordered as far as the master runs it too.

How: the emulator's gdb server (--gdb) runs to the frame and steps the master an instruction at a time, some 6,000 a
second, giving its registers at each one. An instruction is a fetch of the longword that holds it, and its own operation
says what it read. What goes through the cache-through partition isn't there, nor a write (a write that misses loads no
line), and an associative purge isn't followed. The first instructions of a trace find the cache empty.
"""

import argparse
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import framecheck                                                                       # noqa: E402

PROGRAM_START = 0x06004000
# A field of a busy master is some 250,000 instructions.
STEPS = 250000
# Packets sent before their answers are read: a step and its registers each.
BATCH = 400
# gdb's registers of the SH-2: R0 to R15, PC, PR, GBR.
PC, GBR = 16, 18
REGISTERS = 19
CACHED_END = 0x20000000
DATA = 1
NOP = 0x0009


def packet(text):
	return b"$%s#%02x" % (text.encode(), sum(text.encode()) & 0xFF)


class Gdb:
	"""The emulator serving gdb, held before the disc's first frame."""

	def __init__(self, run, cue):
		self.process = subprocess.Popen([str(run.path), "--gdb", "0", "--bios", run.bios, "--disc", str(cue)],
			stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
		port = None
		said = []
		for line in self.process.stderr:
			said.append(line)
			port = re.search(r"listening on \S*:(\d+)", line)
			if port:
				break
		if not port:
			raise ValueError("the emulator serves no gdb: " + "".join(said[-3:]))
		# It goes on writing: a pipe nobody reads would stop it
		threading.Thread(target=self.process.stderr.read, daemon=True).start()
		self.socket = socket.create_connection(("127.0.0.1", int(port.group(1))))
		self.socket.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
		self.held = b""
		self.ask("QStartNoAckMode")

	def reply(self):
		"""The next answer; the server's own text on the way (O<hex>) isn't one."""
		while True:
			start = self.held.find(b"$")
			end = self.held.find(b"#", start + 1) if start >= 0 else -1
			if end >= 0 and len(self.held) >= end + 3:
				payload = self.held[start + 1:end]
				self.held = self.held[end + 3:]
				if payload[:1] == b"O" and payload != b"OK":
					continue
				return payload
			more = self.socket.recv(1 << 20)
			if not more:
				raise ValueError("the emulator closed gdb's connection")
			self.held += more

	def ask(self, text):
		self.socket.sendall(packet(text))
		return self.reply()

	def run_to(self, frame):
		self.ask("qRcmd," + f"run-to {frame}".encode().hex())

	def steps(self, count):
		"""The master's registers before each of its next instructions."""
		if self.ask("Hg1") != b"OK" or self.ask("Hc1") != b"OK":
			raise ValueError("the emulator has no master SH-2 thread")
		batch = (packet("g") + packet("s")) * BATCH
		for _ in range(0, count, BATCH):
			self.socket.sendall(batch)
			for _ in range(BATCH):
				registers = self.reply()
				self.reply()
				yield struct.unpack(f">{REGISTERS}I", bytes.fromhex(registers[:REGISTERS * 8].decode()))

	def close(self):
		self.socket.close()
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


def trace_write(gdb, image, steps, path):
	"""The longwords the master reads through its cache in the next `steps` instructions, as satsym order takes them."""
	out = []
	last = None
	for r in gdb.steps(steps):
		at = (r[PC] & 0x1FFFFFFF) - PROGRAM_START
		op = image[at] << 8 | image[at + 1] if 0 <= at < len(image) - 1 else NOP
		fetch = r[PC] & ~3
		if r[PC] < CACHED_END and fetch != last:
			out.append(fetch)
			last = fetch
		for address in reads(op, r):
			address &= 0xFFFFFFFF
			if address < CACHED_END:
				out.append(address & ~3 | DATA)
	path.write_bytes(struct.pack(f">{len(out)}I", *out))
	return len(out)


def main():
	parser = argparse.ArgumentParser(description="Makes a disc's function order from traces of its frames (#703).")
	parser.add_argument("build", help="the build's folder")
	parser.add_argument("disc", help="the disc's path in it without suffix, as samples/demo3d/demo3d")
	parser.add_argument("--frame", action="append", type=int, required=True, metavar="N",
		help="a frame of the run to trace from, power on being 0 (more than one: again)")
	parser.add_argument("--steps", type=int, default=STEPS, help=f"instructions a trace (default {STEPS}, about a field)")
	parser.add_argument("--functions", type=int, help="how many functions to order (satsym order's own default without it)")
	parser.add_argument("--out", required=True, metavar="FILE", help="the order")
	parser.add_argument("--traces", metavar="FOLDER", help="keep the traces there")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	with tempfile.TemporaryDirectory(prefix="janus-order-") as temporary:
		folder = Path(args.traces or temporary)
		folder.mkdir(parents=True, exist_ok=True)
		base = Path(args.build).resolve() / args.disc
		try:
			run = framecheck.resolve_run(args)
			if run.kind != "native":
				raise ValueError("the trace needs the native's gdb server")
			cache = (Path(args.build) / "CMakeCache.txt").read_text(encoding="utf-8")
			tools = re.search(r"^SATURN_HOST_TOOLS:\w+=(.+)$", cache, re.M)
			satsym = next((p for p in (Path(tools.group(1)) / n for n in ("satsym", "satsym.exe")) if p.is_file()), None) \
				if tools else None
			if satsym is None:
				raise ValueError("no satsym in the build's SATURN_HOST_TOOLS")
			image = base.with_suffix(".bin").read_bytes()
			traces = []
			for frame in args.frame:
				gdb = Gdb(run, base.with_suffix(".cue"))
				try:
					gdb.run_to(frame)
					traces.append(folder / f"frame{frame}.trace")
					count = trace_write(gdb, image, args.steps, traces[-1])
				finally:
					gdb.close()
				print(f"frame {frame}: {count} accesses in {args.steps} instructions", flush=True)
		except (ValueError, OSError) as e:
			print(f"FAIL {e}")
			return 1
		command = [str(satsym), "order", str(base.with_suffix(".map")), *map(str, traces), "--out", args.out]
		if args.functions:
			command += ["--functions", str(args.functions)]
		return subprocess.run(command).returncode


if __name__ == "__main__":
	sys.exit(main())
