#!/usr/bin/env python3
"""
Name:         reload_disc.py
Description:  janus reload (#28) against samples/reload on the native emulator: a PNG saved again changes the picture the
              program shows, with no restart, and what doesn't fit in the program is refused with its reason
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

    py sdk/tests/reload_disc.py <repository's build of the sdk> --janus <janus> [the emulator's options]

The picture is a copy, in a folder of its own, with a copy of what the build says of the asset: nothing of the repository
changes. What is shown is read from VDP2's VRAM over the same line, and compared with the PNG's own dots as this program
turns them into RGB1555, not as satasset does.
"""

import argparse
import json
import pathlib
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib

import framecheck
import pc_link_disc
from pc_link_disc import CHECK, OK, Server, Silence, check, crc, failures

ASSET, ASSET_INFO = 0x42, 0x41
STATUS_ASSET, STATUS_SIZE, STATUS_LAYOUT = 5, 6, 7
WIDTH, HEIGHT = 64, 32
# The bit map the sample's layer has at the start of bank A0: 512 dots of 2 bytes a row
VRAM_PICTURE, VRAM_ROW = 0x25E00000, 1024
SPEED = "52488"
WAIT = 180


def png_write(path, width, height, dot):
	rows = b"".join(b"\0" + b"".join(bytes(dot(x, y)) for x in range(width)) for y in range(height))

	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
		+ chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def words(dot):
	"""The dots' 5 high bits, red the lowest, and bit 15 for one that is seen (ST-058-R2, 4.6)."""
	out = b""
	for y in range(HEIGHT):
		for x in range(WIDTH):
			r, g, b = dot(x, y)
			out += struct.pack(">H", 0x8000 | (b >> 3) << 10 | (g >> 3) << 5 | r >> 3)
	return out


def first(x, y):
	return (x * 4 & 0xF8, y * 8 & 0xF8, 0x80)


def second(x, y):
	return (0x40, (x ^ y) * 4 & 0xF8, y * 8 & 0xF8)


def shown(server):
	"""The picture in VRAM, once the program has had time to put it there."""
	time.sleep(3)
	server.ready()
	block = server.download(VRAM_PICTURE, VRAM_ROW * HEIGHT)
	return b"".join(block[y * VRAM_ROW:][:WIDTH * 2] for y in range(HEIGHT))


def asset_info(server, index):
	server.send(struct.pack(">BII", ASSET_INFO, index, 0))
	start = server.take(2)
	reply = server.take(start[1] + 1)
	layout, size, length = struct.unpack(">IIB", reply[:9])
	return layout, size, reply[9:9 + length].decode()


def asset_send(server, index, size, layout, data, flip=0):
	"""One by hand: janus reload doesn't send what the program would refuse."""
	head = struct.pack(">BIII", ASSET, index, size, layout)
	server.send(head + data[:-1] + bytes([data[-1] ^ flip, crc(head + data)]))
	return server.take(1)[0]


class Janus:
	"""janus reload with its lines as they come."""

	def __init__(self, janus, build, port, *more):
		self.lines = []
		self.process = subprocess.Popen([str(janus), "reload", "--build", str(build), "--port", f"tcp:{port}", "--speed", SPEED,
			"--wait", str(WAIT), *more], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
		threading.Thread(target=self._read, daemon=True).start()

	def _read(self):
		for line in self.process.stdout:
			self.lines.append(line.strip())

	def said(self, text, since=0):
		end = time.monotonic() + WAIT
		while time.monotonic() < end:
			if any(text in line for line in self.lines[since:]):
				return True
			if self.process.poll() is not None:
				time.sleep(0.5)
				return any(text in line for line in self.lines[since:])
			time.sleep(0.1)
		return False

	def close(self):
		if self.process.poll() is None:
			self.process.kill()
		return self.process.wait()


def project(folder, build):
	"""The build's file of the asset, reading a picture of ours."""
	source = pathlib.Path(build) / "janus_reload" / "reload.picture.json"
	text = json.loads(source.read_text(encoding="utf-8"))
	picture = folder / "picture.png"
	old = text["inputs"][0]
	text["command"] = [picture.as_posix() if word == old else word for word in text["command"]]
	text["inputs"] = [picture.as_posix()]
	(folder / "janus_reload").mkdir()
	(folder / "janus_reload" / "reload.picture.json").write_text(json.dumps(text), encoding="utf-8")
	return picture


def run_all(server, args, folder):
	picture = project(folder, args.build)
	png_write(picture, WIDTH, HEIGHT, first)
	server.ready()
	before = shown(server)
	check(before != words(first), "control: what the program shows at its start isn't the first picture")

	layout, size, name = asset_info(server, 0)
	check((size, name) == (WIDTH * HEIGHT * 2, "picture"), "the program says which asset it takes", (size, name))
	data = words(second)
	check(asset_send(server, 0, size, layout, data, 1) == CHECK, "control: an asset with a byte changed on the way is refused")
	check(asset_send(server, 0, size, layout ^ 1, data) == STATUS_LAYOUT, "one of another build is refused")
	check(asset_send(server, 0, size - 2, layout, data[:-2]) == STATUS_SIZE, "one of another size is refused")
	check(asset_send(server, 1, size, layout, data) == STATUS_ASSET, "one the program doesn't register is refused")
	check(shown(server) == before, "and the picture is as it was")
	server.link.close()

	once = Janus(args.janus, folder, server.port, "--once")
	check(once.said("on the console"), "janus reload --once sends it", once.lines)
	check(once.process.wait(30) == 0, "and ends well")
	server.connect()
	check(shown(server) == words(first), "the picture on the screen is the PNG's")
	server.link.close()

	watch = Janus(args.janus, folder, server.port)
	try:
		check(watch.said("watched"), "janus reload watches", watch.lines)
		since = len(watch.lines)
		png_write(picture, WIDTH, HEIGHT, second)
		check(watch.said("on the console", since), "the PNG saved again is sent", watch.lines)
		since = len(watch.lines)
		png_write(picture, WIDTH, HEIGHT * 2, first)
		check(watch.said("build it again", since), "one with another size isn't, and it says why", watch.lines)
		since = len(watch.lines)
		picture.write_bytes(b"no picture")
		check(watch.said("not converted", since), "nor one that isn't a picture", watch.lines)
	finally:
		watch.close()
	server.connect()
	check(shown(server) == words(second), "the picture on the screen is the second PNG's, with no restart")


def main():
	parser = argparse.ArgumentParser(description="janus reload on the native emulator (#28).")
	parser.add_argument("build", help="the repository's build of the sdk")
	parser.add_argument("--janus", required=True, help="the janus program of the host tools")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"reload_disc: {e}")
		return 2
	if run.kind != "native":
		print("reload_disc: the native emulator's: htmlsaturn has no serial port", file=sys.stderr)
		return 2
	args.janus = pathlib.Path(args.janus).resolve()
	pc_link_disc.WAIT = WAIT
	server = None
	with tempfile.TemporaryDirectory() as folder:
		try:
			server = Server(run, pathlib.Path(args.build) / "samples" / "reload" / "reload.cue")
			run_all(server, args, pathlib.Path(folder))
		except (Silence, RuntimeError, OSError) as e:
			check(False, "the line", e)
		finally:
			if server is not None:
				server.close()
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
