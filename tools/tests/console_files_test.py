#!/usr/bin/env python3
"""
Name:         console_files_test.py
Description:  The files `janus run --mcp --port` reads and writes for an agent (#900): only the project's, against a console
              written here, on 127.0.0.1. What is refused neither goes out on the line nor changes a file
Version:      0.1.0
Created:      27-12-2026
Modified:     27-12-2026
Author:       Sebastian Toyos

    python3 tools/tests/console_files_test.py <janus>

Its control is the good case: the same calls with a path inside the folder read, send and write. A link is only tried where
the system lets this user make one.
"""

import json
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from reload_test import crc

DOWNLOAD, EXECUTE, INFO, LOG, DEBUG = 0x01, 0x06, 0x40, 0x43, 0x44
SECRET = b"not the project's"
SHOT = 64
failures = []


def check(ok, what):
	if not ok:
		failures.append(what)
		print("FAIL", what, flush=True)


def elf(machine=42):
	"""An SH-2's with 8 bytes at 06004000."""
	head = b"\x7fELF\1\2\1" + bytes(9) + struct.pack(">HHIIIIIHHHHHH", 2, machine, 1, 0x06004000, 52, 0, 0, 52, 32, 1, 40, 0, 0)
	return head + struct.pack(">8I", 1, 84, 0x06004000, 0x06004000, 8, 8, 5, 4) + b"\0\x09\0\x09\0\x0B\0\x09"


class Console:
	"""A program with the server open, whose frame buffer is all 5AH; sent is what it was given to run."""

	def __init__(self):
		self.sent = []
		self.listener = socket.create_server(("127.0.0.1", 0))
		self.port = self.listener.getsockname()[1]
		threading.Thread(target=self._serve, daemon=True).start()

	def _serve(self):
		try:
			while True:
				link, _ = self.listener.accept()
				with link, link.makefile("rb") as line:
					while len(head := line.read(9)) == 9:
						link.sendall(self._answer(line, *struct.unpack(">BII", head)))
		except OSError:
			pass

	def _answer(self, line, command, value, size):
		if command in (INFO, DEBUG):
			data = struct.pack(">II", 1 << 24, 1 << 16) if command == INFO else bytes(2)
			return bytes([0, len(data)]) + data + bytes([crc(data)])
		if command == DOWNLOAD:
			return b"\x5a" * size + bytes([crc(b"\x5a" * size)])
		if command == LOG:
			return b"\0" + bytes(8) + bytes([crc(bytes(8))])
		if command == EXECUTE:
			line.read(4)
			self.sent.append(line.read(size))
			line.read(1)
			return b"\0"
		raise OSError


class Janus:
	def __init__(self, janus, port, folder, *more):
		self.process = subprocess.Popen([janus, "run", "--mcp", "--port", f"tcp:{port}", "--wait", "2", *more], cwd=folder,
			stdin=subprocess.PIPE, stdout=subprocess.PIPE)

	def call(self, name, **arguments):
		"""Whether it was an error, and what it said."""
		self.process.stdin.write(json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
			"params": {"name": name, "arguments": arguments}}).encode() + b"\n")
		self.process.stdin.flush()
		result = json.loads(self.process.stdout.readline())["result"]
		return result.get("isError", False), result["content"][0]["text"]

	def close(self):
		self.process.stdin.close()
		self.process.wait(30)


def tree(folder):
	return {str(p.relative_to(folder)): p.read_bytes() for p in folder.rglob("*") if p.is_file() and not p.is_symlink()}


def main():
	janus = str(Path(sys.argv[1]).resolve())
	console = Console()
	with tempfile.TemporaryDirectory() as tmp:
		top = Path(tmp).resolve()
		project, outside = top / "a project ñ", top / "a project ñ2"
		build = project / "build"
		build.mkdir(parents=True)
		outside.mkdir()
		(project / "CMakeLists.txt").write_text("")
		for folder in (build, outside):
			(folder / "game.elf").write_bytes(elf())
			(folder / "game.bin").write_bytes(SECRET)
			(folder / "game.cue").write_text("")
		(build / "other.elf").write_bytes(elf(machine=62))
		(build / "text.elf").write_bytes(SECRET)
		(build / "notes.txt").write_bytes(SECRET)
		(build / "kept.bin").write_bytes(SECRET)
		(build / "new.bin.part").write_bytes(SECRET)
		links = []
		try:
			(build / "out").symlink_to(outside, target_is_directory=True)
			(build / "link.bin").symlink_to(outside / "game.bin")
			(build / "link.elf").symlink_to(outside / "game.elf")
			(build / "nowhere.bin").symlink_to(outside / "made.bin")
			links = ["link.bin", "link.elf", "nowhere.bin"]
		except OSError:
			# Windows lets any user make a junction.
			if os.name == "nt":
				subprocess.run(["cmd", "/c", "mklink", "/J", str(build / "out"), str(outside)], check=True, capture_output=True)
		before = tree(top)

		def leaving(name):
			"""Every way out of the project to a file of that name."""
			return [str(outside / name), str(outside / name).replace("\\", "/"), f"../a project ñ2/{name}", f"build/../../a project ñ2/{name}",
				f"{project}/../a project ñ2/{name}", f"build/../build/{name}", f"build/out/{name}", f"//localhost/c$/{name}",
				f"\\\\localhost\\c$\\{name}", f"\\\\?\\{build}\\{name}", f"//./{name}", f"C:{name}", f"/{name}", f"build/{name}:s{Path(name).suffix}",
				f"build/{name}.", f"build/nul{Path(name).suffix}", f"build/COM1{Path(name).suffix}", f"build/no folder/{name}", "", "build/..", "."]

		agent = Janus(janus, console.port, project)
		wrong = {}

		def refused(name, **arguments):
			error, text = agent.call(name, **arguments)
			if not error:
				wrong[f"{name} {arguments}"] = text
			return text

		for name in ("game.elf", "game.bin", "game.cue"):
			for path in leaving(name):
				refused("load", disc=path)
		for path in ("build/notes.txt", "build/game", "build/other.elf", "build/text.elf", "build", str(build / "notes.txt"), *(f"build/{x}" for x in links)):
			refused("load", disc=path)
		for path in leaving("game.elf"):
			refused("read_memory", symbol="_main", elf=path)
		check(not wrong, f"read from where it mustn't: {wrong}")
		check(console.sent == [], f"and it went out on the line: {console.sent}")

		wrong.clear()
		for path in leaving("made.bin"):
			refused("screenshot", file=path, length=SHOT)
		said = refused("screenshot", file="build/kept.bin", length=SHOT)
		check("there already" in said, f"a file that is there: {said}")
		for path in ("build/made.txt", "build/made", "build/made.bat", "build/made.bin.cmd", *(f"build/{x}" for x in links)):
			refused("screenshot", file=path, length=SHOT)
		check(not wrong, f"written where it mustn't: {wrong}")
		now = tree(top)
		check(now == before, f"files changed: {set(now.items()) ^ set(before.items())}")

		# The good case, by each way to say it: and the .part somebody else left there is his.
		for path in ("build/new.bin", str(build / "whole.bin"), "build/./UPPER.BIN"):
			error, text = agent.call("screenshot", file=path, length=SHOT)
			at = project / path
			check(not error and at.read_bytes() == b"\x5a" * SHOT and Path(json.loads(text)["file"]) == at.resolve(), f"screenshot {path}: {text}")
		error, text = agent.call("screenshot", file="build/new.bin", length=SHOT)
		check(error, f"twice to one file: {text}")
		now = tree(top)
		check({k: v for k, v in now.items() if k in before} == before and len(now) == len(before) + 3, f"more changed than the three: {sorted(now)}")
		for path, data in (("build/game.elf", elf()[84:]), (str(build / "game.cue"), elf()[84:]), ("build/game.bin", SECRET)):
			console.sent.clear()
			error, text = agent.call("load", disc=path)
			check(not error and console.sent == [data], f"load {path}: {console.sent}, {text}")
		agent.close()

		# A folder that is no project gives no files, and --files names one.
		agent = Janus(janus, console.port, outside)
		console.sent.clear()
		error, text = agent.call("load", disc="game.bin")
		check(error and "--files" in text and console.sent == [], f"outside a project: {text}")
		error, text = agent.call("screenshot", length=SHOT)
		check(not error, f"and with no file it answers: {text}")
		agent.close()
		agent = Janus(janus, console.port, project, "--files", str(outside))
		error, text = agent.call("load", disc="game.bin")
		check(not error and console.sent == [SECRET], f"--files: {text}")
		error, text = agent.call("load", disc=str(build / "game.bin"))
		check(error, f"--files is the only one: {text}")
		agent.close()
		if os.path.lexists(build / "out"):
			os.rmdir(build / "out") if os.name == "nt" else os.unlink(build / "out")
	console.listener.close()
	print("console_files_test: " + (f"{len(failures)} failures" if failures else "all checks pass" + ("" if links else " (no links to files: this user can't make one)")))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
