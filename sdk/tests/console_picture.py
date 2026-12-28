#!/usr/bin/env python3
"""
    Name:         console_picture.py
    Description:  The frame janus run --mcp --port composes on the PC (#1090), held against the emulator's own frame, dot
                  for dot, for samples/pc_link.
                  First over the emulator's serial port, as a console is: the picture the tool gives has to be one of the
                  frames the emulator itself showed (--frame-hashes), the one the program stood at meanwhile.
                  Then a server of this test's own gives janus the memories and registers read from the emulator: the same
                  picture for each register and memory changed in the program, the controls (one register changed in what is
                  served, so the picture has to differ) and each mode that isn't composed refused by name.
                  py sdk/tests/console_picture.py <build folder of sdk/> --janus <janus> [--emulator chevoz_headless]
                      [--bios <file>] [--out <folder>]
    Version:      0.1.0
    Created:      28-12-2026
    Modified:     28-12-2026
    Author:       Sebastian Toyos

    It needs Pillow (py -3.14t).
"""

import argparse
import base64
import io
import json
import pathlib
import socket
import struct
import sys
import tempfile
import threading
import time

from PIL import Image

import framecheck
from console_mcp import Client, fnv1a, symbols_of
from pc_link_disc import Server, crc

SPEED = 9600
VRAM, CRAM = 0x05E00000, 0x05F00000
CACHE_THROUGH = 0x20000000
REGS_BYTES = 0x120

# The registers the variations write (ST-058-R2 16.1).
TVMD, RAMCTL, BGON, CYCB1L, CYCB1U = 0x000, 0x00E, 0x020, 0x01C, 0x01E
CHCTLB, PNCN3, SCXN3, SCYN3, BKTAU, BKTAL = 0x02A, 0x036, 0x094, 0x096, 0x0AC, 0x0AE
WCTLB, CRAOFA, CCCTL, PRISA, PRINB, CLOFEN, PLSZ = 0x0D2, 0x0E4, 0x0EC, 0x0F0, 0x0FA, 0x110, 0x03A
# samples/pc_link's text: the page of names and the characters of VRAM-B1 (dbgio's).
NAMES, CHARACTERS = 0x7E000, 0x7C000

failed = []


def check(good, what, detail=""):
	print(("ok   " if good else "FAIL ") + what + ("" if good or detail == "" else ": " + str(detail)), flush=True)
	if not good:
		failed.append(what)


def rgba_of(png):
	image = Image.open(io.BytesIO(png)).convert("RGBA")
	return image.size, image.tobytes()


def screenshot(client, **arguments):
	"""(picture's bytes as PNG, the text) or (None, the error)."""
	result = client.request("tools/call", {"name": "screenshot", "arguments": arguments})["result"]
	if result["isError"]:
		return None, result["content"][0]["text"]
	image, text = result["content"]
	return base64.b64decode(image["data"]), json.loads(text["text"])


class Dump:
	"""A PC link's server that is this test: the memories and registers read from the emulator, and one of each changed."""

	def __init__(self, registers_at, memories):
		self.registers_at, self.memories = registers_at, memories
		self.listener = socket.create_server(("127.0.0.1", 0))
		self.port = self.listener.getsockname()[1]
		self.reads = []
		threading.Thread(target=self._serve, daemon=True).start()

	def _serve(self):
		while True:
			try:
				line, _ = self.listener.accept()
			except OSError:
				return
			with line:
				self._commands(line)

	def _commands(self, line):
		data = b""
		while True:
			while len(data) < 9:
				piece = line.recv(4096)
				if not piece:
					return
				data += piece
			command, address, size = struct.unpack(">BII", data[:9])
			data = data[9:]
			if command == 0x40:
				body = struct.pack(">II", 0x01000000, 0)
				line.sendall(bytes([0, len(body)]) + body + bytes([crc(body)]))
			elif command in (0x44, 0x45):
				body = b"\0\0" if command == 0x44 else struct.pack(">BI", 1, self.registers_at)
				line.sendall(bytes([0, len(body)]) + body + bytes([crc(body)]))
			elif command == 0x43:
				head = struct.pack(">II", address, 0)
				line.sendall(b"\0" + head + bytes([crc(head)]))
			elif command == 0x01:
				self.reads.append((address, size))
				out = self.read(address, size)
				line.sendall(out + bytes([crc(out)]))

	def read(self, address, size):
		for start, content in self.memories.items():
			if start <= address and address + size <= start + len(content):
				return bytes(content[address - start:address - start + size])
		return bytes(size)

	def close(self):
		self.listener.close()


def emulator(run, cue):
	client = Client([str(run.path), "--mcp", "--bios", run.bios, "--files", str(cue.resolve().parent)])
	client.data("load", disc=str(cue.resolve()))
	client.data("run", frames=1400)
	return client


def writes(client, address, data):
	client.data("write_memory", address="%08X" % (CACHE_THROUGH | address), hex=data.hex())


def register_write(client, shadow, offset, value):
	writes(client, shadow + offset, struct.pack(">H", value))


def state(client, shadow):
	"""The registers, VRAM and color RAM the emulator has, and its frame."""
	result = client.request("tools/call", {"name": "screenshot", "arguments": {}})["result"]
	image = next(c for c in result["content"] if c["type"] == "image")
	return {"regs": bytearray(client.memory(CACHE_THROUGH | shadow, REGS_BYTES)),
		"vram": bytearray(client.memory(CACHE_THROUGH | VRAM, 0x80000)),
		"cram": bytearray(client.memory(CACHE_THROUGH | CRAM, 0x1000)),
		"frame": base64.b64decode(image["data"])}


def composed(args, folder, taken, shadow, change=None):
	"""What janus composes from a state, with change(regs, vram) made to what it is served."""
	regs, vram, cram = bytearray(taken["regs"]), bytearray(taken["vram"]), bytearray(taken["cram"])
	if change:
		change(regs, vram)
	server = Dump(shadow, {shadow: regs, VRAM: vram, CRAM: cram})
	client = Client([str(args.janus), "run", "--mcp", "--port", "tcp:%d" % server.port, "--speed", str(SPEED), "--files", folder])
	try:
		png, said = screenshot(client)
		return png, said, server.reads
	finally:
		client.close()
		server.close()


def reg(offset, value):
	def change(regs, vram):
		struct.pack_into(">H", regs, offset, value)
	return change


# Each variation of the program's own registers and memories, which the emulator then shows.
def variations():
	def flips(client, shadow, taken):
		# Names of 10 bits with flips: PNCN3's CNSM off, and the supplement that gives the same characters.
		register_write(client, shadow, PNCN3, (struct.unpack_from(">H", taken["regs"], PNCN3)[0] & ~0x401F) | 0x000C)
		for i in range(64 * 8):
			name, = struct.unpack_from(">H", taken["vram"], NAMES + 2 * i)
			writes(client, VRAM + NAMES + 2 * i, struct.pack(">H", (name & 0x03FF) | (i % 4) << 10))

	def lines(client, shadow, taken):
		for y in range(256):
			writes(client, VRAM + 0x40000 + 2 * y, struct.pack(">H", (y * 97) & 0x7FFF))
		register_write(client, shadow, BKTAU, 0x8002)
		register_write(client, shadow, BKTAL, 0x0000)

	def set_(*pairs):
		return lambda client, shadow, taken: [register_write(client, shadow, o, v) for o, v in pairs]

	def colors(client, shadow, taken):
		writes(client, CRAM + 2 * (0x200 + 0x70 * 16), struct.pack(">16H", *((i * 2113) & 0x7FFF for i in range(16))))
		register_write(client, shadow, CRAOFA, 0x2000)

	return [
		("scrolled", set_((SCXN3, 5), (SCYN3, 3))),
		("scrolled past a plane, into planes C and D", set_((SCXN3, 500), (SCYN3, 1000))),
		("352 dots by 240 lines", set_((TVMD, 0x8011))),
		("NBG3's dot 0 a color", set_((BGON, 0x0808))),
		("NBG3 at priority 0", set_((PRINB, 0x0001))),
		("NBG3 off", set_((BGON, 0x0000))),
		("a color RAM offset", colors),
		("names with flips", flips),
		("a color a line behind", lines),
	]


REFUSALS = [
	(reg(TVMD, 0x80C0), "interlaced"), (reg(TVMD, 0x8002), "640"), (reg(TVMD, 0x0000), "display is off"),
	(reg(BGON, 0x0009), "NBG0"), (reg(BGON, 0x0018), "RBG0"), (reg(RAMCTL, 0x2300), "24 bit"),
	(reg(CHCTLB, 0x0020), "256"), (reg(CHCTLB, 0x0010), "2x2"), (reg(PNCN3, 0x0000), "2 words"),
	(reg(PLSZ, 0x0040), "planes"), (reg(PRISA, 0x0006), "sprite"), (reg(WCTLB, 0x0200), "window"),
	(reg(CCCTL, 0x0008), "color calculation"), (reg(CLOFEN, 0x0020), "color offset"),
	(reg(CYCB1U, 0xFFFF), "pattern names"), (reg(CYCB1L, 0xFFFF), "characters"),
]


def over_the_line(args, run, cue, folder):
	"""The real line: what the tool gives has to be a frame the emulator showed."""
	hashes = pathlib.Path(folder) / "frames.txt"
	server = Server(run, cue, extra=["--frame-hashes", str(hashes)])
	try:
		server.ready()
		server.link.close()
		client = Client([str(args.janus), "run", "--mcp", "--port", "tcp:%d" % server.port, "--speed", str(SPEED),
			"--files", folder])
		try:
			started = time.monotonic()
			png, said = screenshot(client, file="picture.png")
			taken = time.monotonic() - started
			check(png is not None, "over the line: the tool gives a picture", said)
			if png is None:
				return
			check(pathlib.Path(folder, "picture.png").read_bytes() == png, "and writes it in the file")
			(size, rgba) = rgba_of(png)
			check(fnv1a(rgba) == said["fnv1a"], "its hash is the picture's")
			want = "%s %dx%d" % (said["fnv1a"].lower(), size[0], size[1])
			found = 0
			end = time.monotonic() + 120
			while not found and time.monotonic() < end:
				time.sleep(0.5)
				found = sum(line.split(" ", 1)[1].lower() == want for line in hashes.read_text().splitlines() if " " in line)
			check(found > 0, "over the line: the picture is the emulator's own frame, dot for dot (%d of its frames, %.1f s)"
				% (found, taken), want)
			# It goes on: the count on the screen moves with the next command.
			png2, said2 = screenshot(client)
			check(png2 is not None and said2["fnv1a"] != said["fnv1a"], "and the program goes on: a second one counts further",
				said2)
		finally:
			client.close()
	finally:
		server.close()


def held(server, hold):
	"""45H: whether the program stood in its loop before this asked it to stand (1) or to go (0)."""
	server.send(struct.pack(">BII", 0x45, hold, 0))
	reply = server.take(8)
	if reply[:2] != b"\0\5" or crc(reply[2:7]) != reply[7]:
		raise RuntimeError("not a PICTURE: " + reply.hex())
	return reply[2]


def dead_reader(run, cue):
	"""A PC that asks the program to stand and dies: it goes on by itself."""
	server = Server(run, cue)
	try:
		server.ready()
		held(server, 1)
		time.sleep(1)
		check(held(server, 1) == 1, "the program stands while the PC talks to it")
		# 5 seconds of the console's quiet end it (PC_LINK_HOLD_MS); the emulator runs faster than the console, or close to it.
		time.sleep(30)
		check(held(server, 0) == 0, "and goes on by itself when the PC says nothing more")
	finally:
		server.close()


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=pathlib.Path)
	parser.add_argument("--janus", type=pathlib.Path, required=True)
	parser.add_argument("--out", type=pathlib.Path, help="a folder for the frames that differ")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	sample = args.build / "samples/pc_link/pc_link"
	cue, elf = sample.with_suffix(".cue"), sample.with_suffix(".elf")
	shadow = symbols_of(elf)["___state_vdp2"] & 0x1FFFFFFF

	with tempfile.TemporaryDirectory() as folder:
		over_the_line(args, run, cue, folder)
		dead_reader(run, cue)

		client = emulator(run, cue)
		try:
			plain = state(client, shadow)
			png, said, reads = composed(args, folder, plain, shadow)
			check(png is not None and rgba_of(png) == rgba_of(plain["frame"]), "the sample's screen: dot for dot", said)
			total = sum(size for _, size in reads)
			print("     %d reads, %d bytes: %.1f s at 52488 bits a second" % (len(reads), total, total * 10 / 52488))

			# The controls: one register of what is served changed, so the frame has to differ.
			for name, change in (("SCXN3 one dot more", reg(SCXN3, 1)), ("BKTAL a word on", reg(BKTAL, 0xFFFE)),
					("PNCN3's palette", reg(PNCN3, 0xC00C))):
				png, said, _ = composed(args, folder, plain, shadow, change)
				check(png is not None and rgba_of(png) != rgba_of(plain["frame"]), "control: " + name + ", and it differs", said)

			for change, word in REFUSALS:
				png, said, _ = composed(args, folder, plain, shadow, change)
				check(png is None and word in said, "refused by name: " + word, said if png is None else "a picture")

			for name, apply in variations():
				client.close()
				client = emulator(run, cue)
				before = state(client, shadow)
				apply(client, shadow, before)
				client.data("run", frames=5)
				now = state(client, shadow)
				png, said, _ = composed(args, folder, now, shadow)
				good = png is not None and rgba_of(png) == rgba_of(now["frame"])
				changed = rgba_of(now["frame"]) != rgba_of(plain["frame"])
				check(good and changed, "%s: the emulator's frame changed and the composed one is it" % name,
					said if png is None else ("the emulator's didn't change" if not changed else "dots differ"))
				if not good and png is not None and args.out:
					args.out.mkdir(parents=True, exist_ok=True)
					(args.out / (name + " composed.png")).write_bytes(png)
					(args.out / (name + " emulator.png")).write_bytes(now["frame"])
		finally:
			client.close()

	print("FAIL: " + ", ".join(failed) if failed else "all checks pass")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
