#!/usr/bin/env python3
"""
    Name:         pc_link_gdb.py
    Description:  gdb against a program stopped by its stub over the PC link's line (#91): the emulator with the link's
                  guest and its serial port, a real sh2eb-elf-gdb on that port, and the same gdb with the same commands
                  on the emulator's own server (--gdb), which looks at the machine and asks no program. Registers,
                  memory, a breakpoint, steps and a backtrace have to be the same. Then the line shared: the server's
                  commands while the program is stopped, a stop asked for, and one of the program's own.
                  py sdk/tests/pc_link_gdb.py <build folder of sdk/> --stub <gdbstub.bin> --gdb <sh2eb-elf-gdb>
                      [--emulator chevoz_headless] [--bios <file>]
    Version:      0.1.0
    Created:      27-12-2026
    Modified:     27-12-2026
    Author:       Sebastian Toyos

    The stub isn't Janus's: it is built from cheviman/libyaul-gdbstub (docs/pc-link.md, section 8).
"""

import argparse
import re
import socket
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

import framecheck
from pc_link_disc import DOWNLOAD, OK, Server, Silence, crc, noise

DEBUG, RUNNING, STOPPED = 0x44, 1, 2
SIGINT, SIGTRAP = 2, 5

# tests/pc_link_guest/main.c's.
REQUEST, BLOCK, SCRATCH = 0x00200000, 0x00200200, 0x00201C00
STUB_MAGIC, STUB_AT, STOP_AT = 0x47444253, REQUEST + 24, REQUEST + 36
STUB_ROOM = SCRATCH - BLOCK
THROUGH = 0x20000000

STEPS = 120
GDB_WAIT = 240
failed = []


def check(good, what, detail=""):
	print(("ok   " if good else "FAIL ") + what + ("" if good or detail == "" else ": " + str(detail)), flush=True)
	if not good:
		failed.append(what)


# What both gdbs are asked, once the stub has started and the program is in gdb_place.
LOOK = [
	"info registers",
	"backtrace",
	"x/24xb 0x%08X" % (THROUGH | BLOCK),
	"x/8xw gdb_place",
	"x/4i $pc",
	"p/x turns", "p/x value",
	"set {int}0x%08X = 0x12345678" % (THROUGH | SCRATCH),
	"x/6xb 0x%08X" % (THROUGH | SCRATCH),
	"set $r3 = 0xCAFE0001", "p/x $r3",
	"delete",
] + ["stepi", "p/x $pc", "p/x $sr"] * STEPS + [
	"info registers",
	"break gdb_leaf", "continue", "p/x $pc", "backtrace", "p/x value",
	"stepi", "continue", "p/x $pc", "p/x $r15", "finish", "p/x $pc", "p/x $r0",
	"delete", "break gdb_place", "continue", "info registers",
	"delete",
]


def gdb(path, elf, port, commands):
	"""A session of commands: what each said."""
	line = [str(path), "-nx", "-q", "-batch"]
	for command in ["set confirm off", "set pagination off", "set remotetimeout 60", "set width 0",
			"file " + Path(elf).as_posix(), "target remote 127.0.0.1:%d" % port]:
		line += ["-ex", command]
	for number, command in enumerate(commands):
		line += ["-ex", "echo \\n@%d\\n" % number, "-ex", command]
	line += ["-ex", "echo \\n@end\\n"]
	run = subprocess.run(line, capture_output=True, text=True, errors="replace", timeout=GDB_WAIT, stdin=subprocess.DEVNULL)
	said = dict(re.findall(r"^@(\d+)\n(.*?)(?=^@|\Z)", run.stdout, re.M | re.S))
	if "@end" not in run.stdout:
		raise RuntimeError("gdb didn't end: " + run.stdout[-500:] + run.stderr[-1000:])
	return [said.get(str(n), "").strip() for n in range(len(commands))], run.stderr


class Machine:
	"""The emulator behind its own gdb server."""

	def __init__(self, run, cue):
		with socket.socket() as probe:
			probe.bind(("127.0.0.1", 0))
			self.port = probe.getsockname()[1]
		self.process = subprocess.Popen([str(run.path), "--gdb", str(self.port), "--bios", run.bios, "--disc", str(cue)],
			stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace")
		self.said = []
		threading.Thread(target=lambda: self.said.extend(self.process.stderr), daemon=True).start()
		end = time.monotonic() + 30
		while not any(str(self.port) in line for line in self.said) and self.process.poll() is None and time.monotonic() < end:
			time.sleep(0.05)

	def close(self):
		if self.process.poll() is None:
			self.process.kill()
		self.process.wait()


class Wrong:
	"""Between gdb and the port, the control: the answer to one question has a digit changed, and its sum right."""

	def __init__(self, port, question):
		self.to, self.question, self.asked, self.done = port, question, False, False
		self.listener = socket.create_server(("127.0.0.1", 0))
		self.port = self.listener.getsockname()[1]
		threading.Thread(target=self._serve, daemon=True).start()

	def _serve(self):
		near = self.listener.accept()[0]
		far = socket.create_connection(("127.0.0.1", self.to))
		threading.Thread(target=self._pass, args=(near, far, self._question), daemon=True).start()
		self._pass(far, near, self._answer)

	def _question(self, data):
		self.asked = self.asked or self.question in data
		return data, b""

	def _answer(self, held):
		"""What goes on, and what waits for the rest of its packet."""
		start = held.find(b"$") + 1
		if self.done or not self.asked or start == 0:
			return held, b""
		stop = held.find(b"#", start)
		if stop < 0 or len(held) < stop + 3:
			return b"", held
		body = bytearray(held[start:stop])
		body[0] = ord("1") if body[0] == ord("0") else ord("0")
		self.done = True
		return held[:start] + bytes(body) + b"#%02x" % (sum(body) & 0xFF) + held[stop + 3:], b""

	def _pass(self, source, sink, change):
		held = b""
		try:
			while data := source.recv(4096):
				out, held = change(held + data)
				sink.sendall(out)
		except OSError:
			pass
		for link in (source, sink):
			try:
				link.shutdown(socket.SHUT_RDWR)
			except OSError:
				pass

	def close(self):
		self.listener.close()


def debug(server, quiet=1):
	"""DEBUG's answer: the state and the signal."""
	server.send(struct.pack(">BII", DEBUG, quiet, 0))
	reply = server.take(5)
	if reply[:2] != bytes([OK, 2]) or crc(reply[2:4]) != reply[4]:
		raise Silence("not a DEBUG: " + reply.hex())
	return reply[2], reply[3]


def debug_wait(server, state):
	end = time.monotonic() + 20
	while (now := debug(server))[0] != state and time.monotonic() < end:
		time.sleep(0.02)
	return now


def packet(server, data):
	"""One of gdb's packets and its answer; None for the ones that let the program go on."""
	server.send(b"$" + data + b"#%02x" % (sum(data) & 0xFF))
	if server.take(1) != b"+":
		raise Silence("no + for " + data.decode())
	if data[:1] in b"cs":
		return None
	reply = b""
	while b"#" not in reply[:-2]:
		reply += server.take(1)
	server.send(b"+")
	return reply[1:-3]


def stub_send(server, stub):
	"""The stub in the program's hands, and what pc_link_gdb_start() said of it."""
	# The word that starts it goes last: the program sees each byte as it comes.
	good = (server.upload(BLOCK, stub) == OK and server.upload(STUB_AT + 4, struct.pack(">III", len(stub), 0, 0)) == OK
		and server.upload(STUB_AT, struct.pack(">I", STUB_MAGIC)) == OK)
	end = time.monotonic() + 20
	result = 0
	while good and result == 0 and time.monotonic() < end:
		result = struct.unpack(">I", server.download(STUB_AT + 8, 4))[0]
	return result - 0x100


def said_of_target(text):
	"""Less gdb's own words: a breakpoint's number, and the thread the emulator's server names a CPU by."""
	return re.sub(r"(?:Thread \d+ hit )?Breakpoint \d+", "Breakpoint", text)


def differences(ours, machine):
	pairs = [(said_of_target(a), said_of_target(b)) for a, b in zip(ours, machine)]
	return [(LOOK[i], a, b) for i, (a, b) in enumerate(pairs) if a != b]


def shared(server):
	"""The two protocols on the line, with the program stopped and running."""
	check(debug(server)[0] == RUNNING, "after gdb's detach the program runs")
	server.send(b"\x03")
	now = debug_wait(server, STOPPED)
	check(now == (STOPPED, SIGINT), "03H stops it, and says so", now)
	block = noise(600, 9)
	check(server.upload(SCRATCH, block) == OK and server.download(SCRATCH, len(block)) == block,
		"the server's commands go on while it is stopped")
	registers = packet(server, b"g")
	check(len(registers) == 23 * 8, "gdb's packets between them", registers)
	check(packet(server, b"g") == registers, "and the program stands still")
	packet(server, b"c")
	check(debug_wait(server, RUNNING)[0] == RUNNING, "it goes on")

	server.upload(STOP_AT, struct.pack(">I", 1))
	now = debug_wait(server, STOPPED)
	pc = int(packet(server, b"g")[16 * 8:17 * 8], 16)
	at = packet(server, b"m%x,2" % (pc - 2)).decode().lower()
	check(now == (STOPPED, SIGTRAP) and at == "c320", "pc_link_gdb_break() stops after its TRAPA", (now, hex(pc), at))
	packet(server, b"c")
	check(debug_wait(server, RUNNING)[0] == RUNNING, "and it goes on from there")
	time.sleep(0.5)
	check(debug(server)[0] == RUNNING, "for good")


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=Path)
	parser.add_argument("--stub", type=Path, required=True)
	parser.add_argument("--gdb", type=Path, required=True)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	guest = args.build / "tests/pc_link_guest/pc_link_guest"
	cue, elf = guest.with_suffix(".cue"), guest.with_suffix(".elf")
	stub = args.stub.read_bytes()
	if len(stub) > STUB_ROOM:
		sys.exit("the stub has %d bytes, and the guest's block takes %d" % (len(stub), STUB_ROOM))

	# The machine: the same program, with the stub put in its memory by gdb, so that both have done the same.
	machine = Machine(run, cue)
	ready = ["break gdb_outer", "continue", "restore %s binary 0x%08X" % (args.stub.resolve().as_posix(), THROUGH | BLOCK),
		"set {int}0x%08X = %d" % (THROUGH | (STUB_AT + 4), len(stub)), "set {int}0x%08X = 0x%X" % (THROUGH | STUB_AT, STUB_MAGIC),
		"continue", "continue", "x/1xw 0x%08X" % (THROUGH | (STUB_AT + 8)), "delete", "break gdb_place", "continue"]
	try:
		said, errors = gdb(args.gdb, elf, machine.port, ready + LOOK)
	finally:
		machine.close()
	check("0x00000100" in said[7], "the emulator's gdb: the stub has started", (said[:11], errors[-600:]))
	truth = said[len(ready):]

	for wrong in (False, True):
		server = Server(run, cue)
		try:
			server.ready()
			if not wrong:
				check(debug(server) == (0, 0), "with no stub the server says so")
				bad = bytearray(stub)
				bad[1:4] = b"\x00\x01\x00"
				check(stub_send(server, bytes(bad)) == 6, "one that isn't the stub's version is refused")
				server.send(b"\x03")
				server.ready()
			check(stub_send(server, stub) == 0, "pc_link_gdb_start() takes the stub")
			server.link.close()
			between = Wrong(server.port, b"$m%x," % (THROUGH | BLOCK)) if wrong else None
			said, errors = gdb(args.gdb, elf, between.port if wrong else server.port,
				["break gdb_place", "continue"] + LOOK + ["detach"])
			apart = differences(said[2:-1], truth)
			if wrong:
				check([a[0] for a in apart] == [LOOK[2]] and between.done,
					"control: one digit of an answer changed on the way is one answer that differs", (between.done, apart[:3]))
				between.close()
				continue
			check("Breakpoint 1, gdb_place" in said[1], "the stub's gdb: a breakpoint", (said[:2], errors[-600:]))
			check(not apart, "registers, memory, %d steps, a backtrace and %d answers in all are the machine's" % (STEPS, len(LOOK)),
				(len(apart), apart[:3], errors[-300:]))
			server.connect()
			shared(server)
		finally:
			server.close()

	print("FAIL: " + ", ".join(failed) if failed else "all checks pass")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
