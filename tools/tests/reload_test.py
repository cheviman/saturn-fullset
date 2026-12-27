#!/usr/bin/env python3
"""
Name:         reload_test.py
Description:  Tests `janus reload` (#28) with satasset against a console written here, on 127.0.0.1: what it converts and
              sends, byte by byte, and why it doesn't send what doesn't fit
Version:      0.2.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

    python3 tools/tests/reload_test.py <janus> <satasset>

The console's side is docs/pc-link.md's, written from it and not from libjanus: the SDK's own server is tested by
sdk/tests/pc_link and, on the emulator, by sdk/tests/reload_disc.py. A serial port isn't opened here: the line is TCP.
"""

import json
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from pathlib import Path

INFO, ASSET_INFO, ASSET, LOG = 0x40, 0x41, 0x42, 0x43
WAIT = 30
failures = []


def check(ok, what):
	if not ok:
		failures.append(what)


def crc(data):
	value = 0
	for byte in data:
		value ^= byte
		for _ in range(8):
			value = ((value << 1) ^ 0x07) & 0xFF if value & 0x80 else value << 1
	return value


def write_png(path, width, height, blue):
	rows = b"".join(b"\0" + b"".join(bytes((x * 8 & 255, y * 8 & 255, blue)) for x in range(width)) for y in range(height))

	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
		+ chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


class Console:
	"""A program with a list of assets, (name, layout, size); got is what was sent to it."""

	def __init__(self, assets, version=1, room=1 << 16, status=0, silent=False, damage=False, log=b""):
		self.assets, self.version, self.room, self.status = assets, version, room, status
		self.silent, self.damage = silent, damage
		self.log, self.log_damage, self.log_asked = log, 0, []
		self.got = []
		self.listener = socket.create_server(("127.0.0.1", 0))
		self.port = self.listener.getsockname()[1]
		threading.Thread(target=self._serve, daemon=True).start()

	def _serve(self):
		while True:
			try:
				link, _ = self.listener.accept()
			except OSError:
				return
			try:
				self._talk(link)
			except (OSError, EOFError):
				link.close()

	def _talk(self, link):
		def take(size):
			out = b""
			while len(out) < size:
				piece = link.recv(size - len(out))
				if not piece:
					raise EOFError
				out += piece
			return out

		def answer(data):
			link.sendall(bytes([0, len(data)]) + data + bytes([crc(data) ^ self.damage]))
		while True:
			head = take(9)
			command, index, size = struct.unpack(">BII", head)
			if self.silent:
				continue
			if command == INFO:
				answer(struct.pack(">II", self.version << 24 | len(self.assets), self.room))
			elif command == ASSET_INFO:
				name, layout, total = self.assets[index]
				answer(struct.pack(">IIB", layout, total, len(name)) + name.encode())
			elif command == ASSET:
				layout = take(4)
				data = take(size)
				good = take(1)[0] == crc(head + layout + data)
				self.got.append((index, struct.unpack(">I", layout)[0], data, good))
				link.sendall(bytes([self.status.pop(0) if isinstance(self.status, list) else self.status]))
			elif command == LOG:
				# A program that has just started counts from 0, wherever the PC was.
				self.log_asked.append(index)
				first = index if index <= len(self.log) else 0
				text = self.log[first:first + size]
				body = struct.pack(">II", first, len(text)) + text
				link.sendall(b"\0" + body + bytes([crc(body) ^ (self.log_damage > 0)]))
				self.log_damage -= 1
			else:
				raise EOFError

	def close(self):
		self.listener.close()


def main():
	janus, satasset = (str(Path(a).resolve()) for a in sys.argv[1:3])
	with tempfile.TemporaryDirectory() as tmp:
		# A space in the path, and a character past ASCII: both go in the build's file and in satasset's command line.
		build = Path(tmp).resolve() / "a project ñ" / "build" / "saturn"
		folder = build / "janus_reload"
		folder.mkdir(parents=True)
		picture = build / "logo.png"
		out = build / "logo"

		def manifest(program, name):
			(folder / f"{program}.{name}.json").write_text(json.dumps({"name": name, "program": program, "data": "@OUT@.bin",
				"command": [satasset, "--reload", "rgb555", picture.as_posix(), "@OUT@.c", "@OUT@.h", name],
				"inputs": [picture.as_posix()]}), encoding="utf-8")

		def converted():
			"""What satasset makes of the picture, by itself."""
			subprocess.run([satasset, "--reload", "rgb555", str(picture), f"{out}.c", f"{out}.h", "logo"], check=True)
			layout = re.search(r"_LAYOUT 0x([0-9A-F]+)u", Path(f"{out}.h").read_text(encoding="utf-8"))[1]
			return int(layout, 16), Path(f"{out}.bin").read_bytes()

		def reload(console, *more, project=build.parents[1]):
			r = subprocess.run([janus, "reload", str(project), "--port", f"tcp:{console.port}", "--wait", "2", *more],
				capture_output=True, timeout=WAIT)
			return r.returncode, (r.stdout + r.stderr).decode("utf-8", "replace")

		write_png(picture, 16, 8, 0)
		manifest("game", "logo")
		layout, data = converted()
		other = ("map", 5, 100)

		# 1. What goes is satasset's, at the asset's own place in the program's list, with a check that is right.
		console = Console([other, ("logo", layout, len(data))])
		code, said = reload(console, "--once")
		check(code == 0 and console.got == [(1, layout, data, True)], f"--once: exit {code}, {console.got!r:.200}, {said}")
		check("map: the program takes it" in said, f"an asset the build doesn't make isn't said: {said}")
		check(converted() == (layout, data), "the build's own files changed")
		console.close()

		# 2. What doesn't fit stays here, and why is said; what the console says is said too.
		for what, console, word, sent in (
				("another layout", Console([("logo", layout ^ 1, len(data))]), "build it again", 0),
				("another size", Console([("logo", layout, len(data) + 2)]), "build it again", 0),
				("no room", Console([("logo", layout, len(data))], room=100), "staging buffer takes 100", 0),
				("not registered", Console([other]), "takes none of this build's assets", 0),
				("another protocol", Console([("logo", layout, len(data))], version=2), "version 2", 0),
				("a damaged answer", Console([("logo", layout, len(data))], damage=True), "no answer", 0),
				("a silent console", Console([], silent=True), "no answer", 0),
				("the console's refusal", Console([("logo", layout, len(data))], status=7), "refused it: the program was built", 1)):
			code, said = reload(console, "--once")
			check(code == 1 and word in said and len(console.got) == sent, f"{what}: exit {code}, {len(console.got)} sent, {said}")
			console.close()

		# A program busy in its handlers lost a character of it twice: it goes again, and the third is right.
		console = Console([("logo", layout, len(data))], status=[2, 1, 0])
		code, said = reload(console, "--once")
		check(code == 0 and len(console.got) == 3 and all(got[2:] == (data, True) for got in console.got)
			and said.count("sent again") == 2, f"lost twice: exit {code}, {len(console.got)} sent, {said}")
		console.close()
		console = Console([("logo", layout, len(data))], status=2)
		code, said = reload(console, "--once")
		check(code == 1 and len(console.got) == 4 and "a part of it was lost" in said, f"lost every time: exit {code}, {len(console.got)} sent, {said}")
		console.close()

		# 3. Two programs with an asset of one name: which one runs has to be said.
		console = Console([("logo", layout, len(data))])
		manifest("tool", "logo")
		code, said = reload(console, "--once")
		check(code == 2 and "--program" in said and not console.got, f"two programs: exit {code}, {said}")
		code, said = reload(console, "--once", "--program", "tool")
		check(code == 0 and len(console.got) == 1, f"--program: exit {code}, {said}")
		(folder / "tool.logo.json").unlink()

		# 4. Watching: nothing goes until the file changes, then once for each change; a file that isn't a picture is said
		# and the next one goes.
		console.got.clear()
		process = subprocess.Popen([janus, "reload", "--build", str(build), "--port", f"tcp:{console.port}", "--wait", "2"],
			stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
		try:
			def wait_for(count):
				end = time.monotonic() + WAIT
				while len(console.got) < count and time.monotonic() < end:
					time.sleep(0.05)
				time.sleep(1)
				return len(console.got) == count
			process.stdout.readline()
			time.sleep(1)
			check(not console.got, "watching sends before anything changes")
			write_png(picture, 16, 8, 255)
			check(wait_for(1) and console.got[0][:3] == (0, *converted()) and console.got[0][2] != data,
				f"a change isn't sent once: {len(console.got)}")
			picture.write_bytes(b"half a picture")
			check(wait_for(1), "a file that isn't a picture was sent")
			picture.unlink()
			time.sleep(1)
			write_png(picture, 16, 8, 0)
			check(wait_for(2) and console.got[1][2] == data, f"the picture back isn't sent: {len(console.got)}")
		finally:
			process.kill()
			said = process.communicate()[0].decode("utf-8", "replace")
		check("not converted" in said, f"a file that isn't a picture isn't said: {said}")

		# 5. The program's log (#1080): whole, once, whatever its length, and again after a damaged answer.
		text = b"".join(b"info: line %d\n" % i for i in range(400))
		console = Console([("logo", layout, len(data))], log=text)
		code, said = reload(console, "--once")
		check(code == 0 and text.decode() in said.replace("\r\n", "\n"), f"reload --once prints the log: exit {code}, {said[:300]}")
		console.close()

		console = Console([], log=text)
		console.log_damage = 1
		# Into files: a pipe nobody reads stops janus once it is full.
		with open(build / "log.txt", "wb") as out, open(build / "said.txt", "wb") as err:
			process = subprocess.Popen([janus, "log", "--port", f"tcp:{console.port}", "--wait", "2"], stdout=out, stderr=err)
			time.sleep(2)
			console.log += b"info: later\n"
			time.sleep(1)
			console.log = b"info: another program\n"
			time.sleep(1)
			process.kill()
			process.wait()
		out, err = (build / "log.txt").read_bytes(), (build / "said.txt").read_bytes()
		check(out.replace(b"\r\n", b"\n") == text + b"info: later\ninfo: another program\n" and b"damaged" in err,
			f"janus log: {out[-200:]!r}, {err!r}")
		check(console.log_asked[:2] == [0, 0], f"the damaged answer isn't asked for again: {console.log_asked[:4]}")
		console.close()

		# 6. The command line.
		console = Console([("logo", layout, len(data))])
		for more, word in (([], "--port"), (["--port", "tcp:1"], "no emulator listens"), (["--port", "tcp:1", "--speed", "x"], "--speed"),
				(["--port", "x", "--frob"], "unknown option")):
			r = subprocess.run([janus, "reload", "--build", str(build), *more], capture_output=True, timeout=WAIT)
			check(r.returncode == 2 and word in r.stderr.decode("utf-8", "replace"), f"{more}: exit {r.returncode}, {r.stderr!r}")
		code, said = reload(console, "--once", project=Path(tmp))
		check(code == 2 and "janus_reload" in said, f"a folder with no build: exit {code}, {said}")
		console.close()

	for f in failures:
		print("FAIL:", f)
	if failures:
		return 1
	print("reload_test: all checks pass")
	return 0


if __name__ == "__main__":
	sys.exit(main())
