#!/usr/bin/env python3
"""
    Name:         console_mcp.py
    Description:  janus run --mcp --port (#900), the MCP tools answered by a console over the PC link, against the
                  emulator's own MCP server, which looks at the machine and asks no program: the same disc and the same
                  questions have to have the same answers. The emulator's serial port stands in for the console. Then what
                  a console doesn't answer, which has to say so, and as the control a disc with one byte changed.
                  py sdk/tests/console_mcp.py <build folder of sdk/> --janus <janus> [--stub <gdbstub.bin>]
                      [--emulator chevoz_headless] [--bios <file>]
    Version:      0.2.0
    Created:      27-12-2026
    Modified:     28-12-2026 (0.1.1: the MCP server is given its folder, cheviman/saturn-chevoz#357, and a point's nth;
                  0.1.2: a session that dies, #1127; 0.2.0: screenshot's picture, #1090)
    Author:       Sebastian Toyos

    --stub is gdb's (docs/pc-link.md, section 8): without it nothing stops the program, and those checks aren't made.
"""

import argparse
import json
import queue
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import framecheck
from pc_link_disc import LOG, REQUEST_MAGIC, Server, noise
from pc_link_gdb import BLOCK, REQUEST, SCRATCH, STUB_AT, STUB_MAGIC, THROUGH

ANSWER_WAIT = 300
SPEED = 52488
BOOT_SPEED = 9600	# the rate the guest opens at when nobody asked it for one
STEPS = 40
GUEST_LOG, GUEST_LOG_SIZE = 0x00202400, 0x1000	# tests/pc_link_guest/main.c's
FRAMEBUFFER, COLORS, VRAM = 0x05C80000, 0x05F00000, 0x05E40000
LEAF_XOR = b"\xCA\x5A"	# gdb_leaf's xor #0x5A,r0
failed = []

# Reads refused, and a word of each reason.
REFUSED = {
	"FFFFFE05": "SCI", "FFFFFE04": "SCI", "FFFFFE11": "on-chip", "20100063": "SMPC", "25890008": "CD block",
	"25898000": "CD block", "25B00408": "SCSP", "25D00010": "VDP1", "25F80004": "VDP2", "25FE00A4": "SCU",
	"25FE008C": "SCU", "24000000": "cartridge", "00180001": "backup", "00000000": "boot ROM", "46004000": "memory_map",
	"060FFFFF": "memory_map",
}


def check(good, what, detail=""):
	print(("ok   " if good else "FAIL ") + what + ("" if good or detail == "" else ": " + str(detail)), flush=True)
	if not good:
		failed.append(what)


class Client:
	"""An MCP client over stdio."""

	def __init__(self, command):
		self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
		self.lines, self.id = queue.Queue(), 0
		threading.Thread(target=self._read, daemon=True).start()
		self.request("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}})

	def _read(self):
		for line in self.process.stdout:
			self.lines.put(line)
		self.lines.put(b"null")

	def request(self, method, params):
		self.id += 1
		message = {"jsonrpc": "2.0", "id": self.id, "method": method, "params": params}
		self.process.stdin.write(json.dumps(message).encode() + b"\n")
		self.process.stdin.flush()
		reply = json.loads(self.lines.get(timeout=ANSWER_WAIT))
		if not reply or reply["id"] != self.id:
			raise RuntimeError("%s: %s" % (method, reply))
		return reply

	def call(self, name, **arguments):
		"""Whether it was an error, and the text."""
		result = self.request("tools/call", {"name": name, "arguments": arguments})["result"]
		return result["isError"], result["content"][0]["text"]

	def data(self, name, **arguments):
		error, text = self.call(name, **arguments)
		if error:
			raise RuntimeError("%s %s: %s" % (name, arguments, text))
		return json.loads(text)

	def memory(self, address, length):
		out = b""
		while len(out) < length:
			piece = min(length - len(out), 65536)
			out += bytes.fromhex(self.data("read_memory", address="%08X" % (address + len(out)), length=piece)["hex"])
		return out

	def tools(self):
		return {t["name"]: t for t in self.request("tools/list", {})["result"]["tools"]}

	def close(self):
		self.process.stdin.close()
		try:
			self.process.wait(timeout=30)
		except subprocess.TimeoutExpired:
			self.process.kill()
			self.process.wait()


def fnv1a(data):
	value = 2166136261
	for byte in data:
		value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
	return "%08X" % value


def known(answer):
	"""An answer without what a console doesn't know."""
	if isinstance(answer, dict):
		return {k: known(v) for k, v in answer.items() if v is not None and k not in ("note", "id", "frame", "cartridge", "running", "cycles", "halted", "sleeping", "slave")
			# The emulator can stop from the Nth hit on (cheviman/saturn-chevoz#92); 1 is every hit, as the stub does.
			and not (k == "nth" and v == 1)}
	return answer


def stub_put(client, stub):
	client.data("write_memory", address="%08X" % (THROUGH | BLOCK), hex=stub.hex())
	# The word that starts it goes last: the program sees each byte as it comes.
	client.data("write_memory", address="%08X" % (THROUGH | (STUB_AT + 4)), hex=struct.pack(">III", len(stub), 0, 0).hex())
	client.data("write_memory", address="%08X" % (THROUGH | STUB_AT), hex=struct.pack(">I", STUB_MAGIC).hex())


def stopped(client, emulated):
	"""The program let go until a breakpoint."""
	if emulated:
		return client.data("run", frames=20)
	now = client.data("resume")
	end = time.monotonic() + 30
	while not now["paused"] and time.monotonic() < end:
		time.sleep(0.05)
		now = client.data("status")
	return now


def questions(client, elf, stub, emulated, symbols):
	"""The same for both servers, with the program running: what each said."""
	said = {}
	place = {"symbol": "gdb_place", "elf": str(elf)} if symbols else {"address": "%08X" % symbols_of(elf)["_gdb_place"]}
	leaf = symbols_of(elf)["_gdb_leaf"]
	said["title"] = known(client.data("status")["disc"])
	said["code"] = known(client.data("read_memory", length=256, **place))
	said["gdb_leaf's code"] = client.memory(leaf, 32).hex()
	said["block"] = client.memory(THROUGH | BLOCK, 0x1000).hex()
	said["color RAM"] = client.memory(COLORS + 1, 511).hex()
	block = noise(700, 21)
	said["written"] = known(client.data("write_memory", address="%08X" % VRAM, hex=block.hex()))
	said["read back"] = client.memory(VRAM - 3, 710).hex()
	said["frame"] = fnv1a(client.memory(FRAMEBUFFER, 0x1000)) if emulated else client.data("screenshot", length=0x1000)["fnv1a"]
	if stub is None:
		return said
	stub_put(client, stub)
	if emulated:
		client.data("run", frames=5)
	else:
		time.sleep(0.5)
	said["stub"] = client.memory(STUB_AT + 8, 4).hex()
	point = client.data("add_breakpoint", cpu="master", **place)
	said["breakpoint"] = known(point)
	now = stopped(client, emulated)
	said["stop"] = {k: now["stop"][k] for k in ("kind", "processor", "pc")}
	said["points"] = [known(p) for p in client.data("list_points")["breakpoints"]]
	said["registers"] = known(client.data("registers", cpu="master"))
	said["stack"] = client.memory(int(said["registers"]["master"]["r"][15], 16), 64).hex()
	steps = []
	for _ in range(STEPS):
		steps.append(client.data("step", what="master")["stop"]["pc"])
	said["steps"] = steps
	said["registers after them"] = known(client.data("registers", cpu="master"))
	said["left"] = client.data("remove_point", id=point["id"])["breakpoints"]
	client.data("add_breakpoint", cpu="master", address="%08X" % leaf)
	stopped(client, emulated)
	for _ in range(12):
		client.data("step", what="master")
	said["registers in gdb_leaf"] = known(client.data("registers", cpu="master"))
	client.data("write_register", cpu="master", register="r7", value="CAFE0001")
	said["a register written"] = client.data("registers", cpu="master")["master"]["r"][7]
	# The program's own memory: over the link only with it stopped.
	client.data("write_memory", address="%08X" % (THROUGH | SCRATCH), hex="0123456789")
	said["memory written stopped"] = client.memory(THROUGH | SCRATCH, 6).hex()[:10]
	return said


_symbols = {}


def symbols_of(elf):
	"""The guest's, by nm's names, from its ELF's table."""
	if elf not in _symbols:
		data = Path(elf).read_bytes()
		at, size, count = struct.unpack_from(">I", data, 32)[0], *struct.unpack_from(">HH", data, 46)
		sections = [struct.unpack_from(">10I", data, at + i * size) for i in range(count)]
		out = {}
		for s in sections:
			if s[1] == 2:
				names = sections[s[6]][4]
				for i in range(s[4], s[4] + s[5], 16):
					name, value = struct.unpack_from(">II", data, i)
					out[data[names + name:data.index(b"\0", names + name)].decode()] = value
		_symbols[elf] = out
	return _symbols[elf]


def differences(ours, truth):
	return {k: (str(ours.get(k))[:400], str(truth[k])[:400]) for k in truth if ours.get(k) != truth[k]}


def machine(run, cue, elf, stub):
	"""The emulator's answers, with the program a while past its start, and its log's buffer when it logs."""
	# The server opens only files inside --files (cheviman/saturn-chevoz#357).
	client = Client([str(run.path), "--mcp", "--bios", run.bios, "--files", str(Path(cue).resolve().parent)])
	try:
		tools = client.tools()

		def started(frames):
			client.data("load", disc=str(cue))
			for point in client.data("list_points")["breakpoints"]:
				client.data("remove_point", id=point["id"])
			first = client.data("add_breakpoint", cpu="master", symbol="user_init", elf=str(elf))
			now = client.data("run", frames=3000)
			if (now["stop"] or {}).get("id") != first["id"]:
				raise RuntimeError("the program didn't start: %s" % now)
			client.data("remove_point", id=first["id"])
			if frames < 0:
				client.data("write_memory", address="%08X" % (THROUGH | REQUEST), hex=request().hex())
			client.data("run", frames=abs(frames))

		started(60)
		said = questions(client, elf, stub, True, True)
		started(-60)
		logged = client.memory(THROUGH | GUEST_LOG, GUEST_LOG_SIZE)
		return tools, said, logged
	finally:
		client.close()


def request():
	return struct.pack(">IIIIII", REQUEST_MAGIC, 5, SPEED, LOG, 0xFF, 0)


def console(args, run, cue):
	"""The emulator with its serial port, and janus on it."""
	server = Server(run, cue)
	try:
		server.ready()
	finally:
		# janus is the one on the line from here on.
		server.link.close()
	return server, janus(args, server)


def janus(args, server):
	return Client([str(args.janus), "run", "--mcp", "--port", "tcp:%d" % server.port, "--speed", str(BOOT_SPEED),
		"--files", str(args.build.resolve())])


def dead_session(args, server, client, elf):
	"""A session killed with a breakpoint in the program, and the next one, which asks for it again (#1127). The program
	stops at it with nobody there, and the stub puts its instruction back and keeps it in its list: the next session's Z0
	would be answered OK and nothing planted."""
	place = {"symbol": "gdb_place", "elf": str(elf)}
	at = "%08X" % symbols_of(elf)["_gdb_place"]
	client.data("add_breakpoint", cpu="master", **place)
	client.process.kill()
	client.process.wait()
	time.sleep(1)
	client = janus(args, server)
	now = client.data("status")
	check(now["paused"] and now["stop"]["pc"] == at, "the breakpoint of a session that died stops the program", now["stop"])
	try:
		point = client.data("add_breakpoint", cpu="master", **place)
		now = stopped(client, False)
		check(now["paused"] and now["stop"]["kind"] == "breakpoint" and now["stop"]["pc"] == at and now["stop"]["id"] == point["id"],
			"and the next session's at the same address is planted", now["stop"])
		client.data("remove_point", id=point["id"])
		check(not client.data("resume")["paused"], "it goes on")
	except RuntimeError as error:
		check(False, "and the next session's at the same address is planted", error)
	return client


def only_said(client, tools, stub):
	"""What a console answers that the emulator doesn't, all of it said."""
	ours = client.tools()
	check(set(ours) <= set(tools), "every tool has the name of one of the emulator's", set(ours) - set(tools))
	apart = [n for n in ours if not set(ours[n]["inputSchema"]["properties"]) <= set(tools[n]["inputSchema"].get("properties", {}))]
	# screenshot's length and memory's elf aside: nothing else is asked for by another name.
	check(set(apart) <= {"screenshot", "read_memory"}, "and its arguments", apart)
	silent = {}
	for name in sorted(set(tools) - set(ours)):
		error, text = client.call(name)
		if not error or "not on a real console" not in text:
			silent[name] = text
	check(not silent, "each of the other %d says why a console has none" % len(set(tools) - set(ours)), silent)
	wrong = {}
	for address, word in REFUSED.items():
		error, text = client.call("read_memory", address=address, length=4)
		if not error or word not in text:
			wrong[address] = text
	check(not wrong, "%d reads of registers and of what isn't memory are refused by name" % len(REFUSED), wrong)
	check(client.data("status")["loaded"], "and the program goes on")
	error, text = client.call("registers")
	check(error and ("stub" in text), "with no stub its registers aren't made up", text)
	error, text = client.call("write_memory", address="06004000", hex="0009")
	check(error and "running program" in text, "nor its code written", text)
	check(client.data("status")["frame"] is None, "the frame's number is null")
	error, text = client.call("run", frames=1)
	check(error and "resume" in text, "run says what to use", text)


def log_lines(text):
	return re.findall(r"(?:error: a line of the log|a line of stdout) \d+", text)


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=Path)
	parser.add_argument("--janus", type=Path, required=True)
	parser.add_argument("--stub", type=Path)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	guest = (args.build / "tests/pc_link_guest/pc_link_guest").resolve()
	cue, elf = guest.with_suffix(".cue"), guest.with_suffix(".elf")
	stub = args.stub.read_bytes() if args.stub else None

	tools, truth, logged = machine(run, cue, elf, stub)

	server, client = console(args, run, cue)
	try:
		only_said(client, tools, stub)
		said = questions(client, elf, stub, False, True)
		check(not differences(said, truth), "%d answers, the machine's: %s" % (len(truth), ", ".join(truth)), differences(said, truth))
		if stub:
			error, text = client.call("registers", cpu="slave")
			check(error and "master" in text, "the slave's registers aren't made up", text)
			result = client.request("tools/call", {"name": "screenshot", "arguments": {}})["result"]
			info = result["content"][-1]["text"]
			check(not result["isError"] and result["content"][0]["type"] == "image" and json.loads(info)["composed"],
				"a stopped program's picture is composed without waiting for its pc_link_poll()", info[:200])
			for point in client.data("list_points")["breakpoints"]:
				client.data("remove_point", id=point["id"])
			check(not client.data("resume")["paused"], "it goes on")
			client = dead_session(args, server, client, elf)

		# Another program over the link, and its log.
		client.data("write_memory", address="%08X" % (THROUGH | REQUEST), hex=request().hex())
		now = client.data("load", disc=str(elf))
		check(now["loaded"] and not now["paused"], "load sends the ELF and it answers", now)
		time.sleep(1)
		log = client.data("log")
		lines, theirs = [x["text"] for x in log["lines"]], log_lines(logged.decode("latin-1"))
		check(len(lines) > 20 and lines[:20] == theirs[:20], "its log, from the first line", (lines[:4], theirs[:4]))
		more = client.data("log", after=log["last"])["lines"]
		check(more and more[0]["line"] == log["last"] + 1, "and only what is new after that")
	finally:
		client.close()
		server.close()

	# Control: the same disc with one instruction of gdb_leaf's changed.
	with tempfile.TemporaryDirectory() as folder:
		image = next(guest.parent / name for name in re.findall(r'FILE "([^"]+)"', cue.read_text()))
		for path in (cue, image):
			shutil.copy(path, folder)
		data = bytearray(image.read_bytes())
		code = guest.with_suffix(".bin").read_bytes()
		at = code.index(LEAF_XOR, symbols_of(elf)["_gdb_leaf"] - 0x06004000)
		place = data.index(code[at - 32:at + 32]) + 33
		data[place] = 0x5B
		(Path(folder) / image.name).write_bytes(data)
		server, client = console(args, run, Path(folder) / cue.name)
		try:
			error, text = client.call("read_memory", symbol="gdb_leaf", elf=str(elf))
			check(error and "isn't the program on the console" in text, "control: with one byte changed the ELF isn't the program's", text)
			apart = set(differences(questions(client, elf, stub, False, False), truth))
			expected = {"gdb_leaf's code"} | ({"registers in gdb_leaf"} if stub else set())
			check(expected <= apart, "control: and its answers differ: " + ", ".join(sorted(apart)), expected - apart)
		finally:
			client.close()
			server.close()

	print("FAIL: " + ", ".join(failed) if failed else "all checks pass")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
