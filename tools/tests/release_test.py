#!/usr/bin/env python3
"""
Name:         release_test.py
Description:  Tests janus release's requirements (#440): a disc that keeps them all, and for each one a disc that breaks
              it alone and has to fail on its line and on no other.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

The disc is written here, field by field (ECMA-119's volume and folders, ip.sx's header), and not with satdisc: the
checker and the builder are the same project's, and a wrong field in both would agree. The codes the console's ROM
compares are random bytes here, in a fake installed Janus: the test needs no file of the console's. What each broken disc
does on a console's ROM is measured apart, with the emulator (sdk/tests/release.py --boot).

With no BIOS and no emulator, what is tested of the rest of the command is that it stops where it has to: a project with
no build, a folder that isn't a release's. sdk/tests/release.py runs a project from its source to its release.
"""

import random
import re
import struct
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
from janus_test import EXE, REPO, make_root, run

S = 2048
PAGE = REPO / "sdk/docs/guides/release.md"
random.seed(440)
CODES = {name: random.randbytes(size) for name, size in (("sys_sec.bin", 0xD00), ("sys_arej.bin", 32),
	("sys_aret.bin", 32), ("sys_areu.bin", 32), ("sys_aree.bin", 32))}
BINARY = random.randbytes(5000)


def both(value):
	return struct.pack("<I", value) + struct.pack(">I", value)


def record(name, sector, size, folder=False):
	"""A folder's record of one file (ECMA-119 9.1)."""
	name = name if isinstance(name, bytes) else name.encode("ascii")
	body = bytes([0]) + both(sector) + both(size) + bytes(7) + bytes([2 if folder else 0, 0, 0]) + \
		struct.pack("<H", 1) + struct.pack(">H", 1) + bytes([len(name)]) + name
	body += bytes((len(body) + 1) % 2)
	return bytes([len(body) + 1]) + body


def image(areas=b"JTUE", files=None):
	"""A disc's data track: the IP.BIN, a volume, the root in sector 18 with its files, and one folder in 19."""
	ip = bytearray(16 * S)
	ip[0:16] = b"SEGA SEGASATURN "
	ip[0x40:0x50] = areas.ljust(16)
	struct.pack_into(">I", ip, 0xE0, 0x1000)
	struct.pack_into(">I", ip, 0xE4, 0x06004000)
	struct.pack_into(">I", ip, 0xEC, 0x06001E00)
	struct.pack_into(">I", ip, 0xF0, 0x06004000)
	ip[0x100:0xE00] = CODES["sys_sec.bin"]
	for i, symbol in enumerate(areas.decode()):
		ip[0xE00 + 32 * i:0xE20 + 32 * i] = CODES[f"sys_are{symbol.lower()}.bin"]

	files = files or [("0.BIN;1", BINARY), ("README.TXT;1", b"text")]
	at, data, records = 20, b"", record(b"\0", 18, S, True) + record(b"\1", 18, S, True)
	for name, content in files:
		if content is None:
			records += record(name, 19, S, True)
			continue
		records += record(name, at, len(content))
		padded = content + bytes(-len(content) % S)
		data += padded
		at += len(padded) // S
	inner = record(b"\0", 19, S, True) + record(b"\1", 18, S, True) + record("INNER.DAT;1", 20, 16)
	volume = bytearray(S)
	volume[0:7] = b"\x01CD001\x01"
	volume[80:88] = both(at)
	volume[156:190] = record(b"\0", 18, S, True)
	return bytearray(ip + volume + b"\xffCD001\x01".ljust(S, b"\0") + records.ljust(S, b"\0") + inner.ljust(S, b"\0") + data)


CUE = 'FILE "game.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
AUDIO = 'FILE "game-01.bin" BINARY\n  TRACK 02 AUDIO\n    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n'


def main():
	if len(sys.argv) != 2:
		print(f"usage: {sys.argv[0]} <path to janus>")
		return 1
	failures = []

	def check(cond, msg):
		if not cond:
			failures.append(msg)

	with tempfile.TemporaryDirectory() as tmp:
		base = Path(tmp).resolve()
		root = make_root(base)
		janus = root / "bin" / ("janus" + EXE)
		blobs = root / "share/janus/ip/blobs"
		blobs.mkdir(parents=True)
		for name, code in CODES.items():
			(blobs / name).write_bytes(code)

		r = run(janus, "release", "--list")
		lines = r.stdout.decode().replace("\r", "").splitlines()
		listed = [(name.split(": ", 1)[0], name.split(": ", 1)[1], source.strip()[1:-1]) for name, source in zip(lines[::2], lines[1::2])]
		names = [name for name, _, _ in listed]
		check(r.returncode == 0 and len(names) > 5 and all(source for _, _, source in listed), f"--list: exit {r.returncode}, {lines}")
		# The page's table is --list, line by line.
		table = re.findall(r"^\| `([a-z-]+)` \| (.*?) \| (.*?) \|$", PAGE.read_text(encoding="utf-8"), re.M)
		check(table == listed, f"{PAGE.name}'s table isn't --list's:\n  page {[t for t in table if t not in listed]}\n  list {[t for t in listed if t not in table]}")

		count = 0

		def verdicts(iso, cue=CUE, audio=None, program=None, raw=False):
			"""{requirement: ok, FAIL or -} of a disc of these, with janus's exit code and output."""
			nonlocal count
			folder = base / f"disc ñ {count}"
			count += 1
			folder.mkdir(parents=True)
			if raw:
				iso = b"".join(b"\0" + b"\xff" * 10 + b"\0" + bytes(4) + bytes(iso[i:i + S]) + bytes(288) for i in range(0, len(iso), S))
			(folder / "game.iso").write_bytes(iso)
			(folder / "game.cue").write_text(cue, encoding="ascii", newline="\n")
			if audio is not None:
				# where the cue names it: beside it, or in the folder of a disc of before #1116
				named = folder / ("game.audio/02.bin" if "game.audio/02.bin" in cue else "game-01.bin")
				named.parent.mkdir(exist_ok=True)
				named.write_bytes(audio)
			if program is not None:
				(folder / "game.bin").write_bytes(program)
			r = run(janus, "release", "--disc", str(folder / "game.cue"))
			text = r.stdout.decode("utf-8", "replace").replace("\r", "")
			return dict((m[1], m[0]) for m in re.findall(r"^(ok|FAIL|-) +([a-z-]+): ", text, re.M)), r.returncode, text + r.stderr.decode("utf-8", "replace")

		def good(what, *args, **kw):
			got, code, text = verdicts(*args, **kw)
			check(code == 0 and got == dict.fromkeys(names, "ok"), f"{what}: exit {code}, {text}")

		good("a good disc", image())
		good("a good disc with its program", image(), program=BINARY)
		good("a good disc of 2352-byte sectors", image(), cue=CUE.replace("2048", "2352"), raw=True)
		good("a good disc with an audio track", image(), cue=CUE + AUDIO, audio=bytes(2352 * 200))
		good("a disc of before #1116, its track in a folder", image(), cue=CUE + AUDIO.replace("game-01.bin", "game.audio/02.bin"),
			audio=bytes(2352 * 200))
		good("a good disc with a folder", image(files=[("0.BIN;1", BINARY), ("DATA", None)]))
		good("a disc for one area", image(areas=b"U"))
		sized = image()
		struct.pack_into(">I", sized, 0xF4, len(BINARY))
		good("a disc that gives the program's size", sized)
		def patched(*patches, **kw):
			iso = image(**kw)
			for at, data in patches:
				data = struct.pack(">I", data) if isinstance(data, int) else data
				iso[at:at + len(data)] = data
			return iso

		# What the console's ROM doesn't look at isn't asked (docs/decisions.md, #440).
		good("an IP.BIN that says it is 0 bytes, with no stacks and part of the program to read",
			patched((0xE0, 0), (0xE4, 0), (0xEC, 0), (0xF4, 1)))
		high = image()
		struct.pack_into(">I", high, 0xF0, 0x06100000 - len(BINARY))
		good("a program that ends where high work RAM does", high)

		flip = lambda at: (at, bytes([image()[at] ^ 1]))
		# requirement -> its broken discs. `then`: what can't be asked of a disc that breaks it.
		volume_first = ("first-file", "load-address")
		broken = {
			"cue": [
				("a file that isn't there", dict(cue=CUE.replace("game.iso", "other.iso"))),
				("a full path", dict(cue=CUE.replace("game.iso", "C:/game.iso"))),
				("a path out of the folder", dict(cue=CUE.replace("game.iso", "../game.iso"))),
				("a '\\'", dict(cue=(CUE + AUDIO).replace("game-01", "game.audio\\01"), audio=bytes(2352))),
				("audio first", dict(cue=AUDIO.replace("02 AUDIO", "01 AUDIO"), audio=bytes(2352))),
				("no track", dict(cue="REM nothing\n")),
			],
			"volume": [
				("no volume", dict(iso=patched((16 * S + 1, b"XX001")))),
				("cut", dict(iso=image()[:-S])),
				("a root of 0 bytes, past the end", dict(iso=patched((16 * S + 156 + 6, 0xFFFFFF), (16 * S + 156 + 14, 0)))),
				("a root of less than a sector, past the end", dict(iso=patched((16 * S + 156 + 6, 0xFFFFFF), (16 * S + 156 + 14, 1)))),
				("a file past the end", dict(iso=image()[:-S], cut=True)),
			],
			"hardware-id": [("another", dict(iso=patched((3, b"X"))))],
			"security": [("its first byte", dict(iso=patched(flip(0x100)))), ("its last byte", dict(iso=patched(flip(0xDFF))))],
			"area": [
				("a code of another area", dict(iso=patched((0x40, b"JTUE"), (0xE40, CODES["sys_aree.bin"])))),
				("a code past the symbols", dict(iso=patched((0x40, b"U   ")))),
				("no area", dict(iso=patched((0x40, b"    ")))),
				("a symbol that isn't one", dict(iso=patched((0x40, b"JTUX")))),
			],
			"ip-size": [("past the 16 sectors", dict(iso=patched((0xE0, 0x8001))))],
			"first-file": [
				("a folder first", dict(iso=image(files=[("AAA", None), ("GAME.BIN;1", BINARY)]))),
				("another file first", dict(iso=image(files=[("A.TXT;1", b"text"), ("GAME.BIN;1", BINARY)]), program=BINARY)),
				("no file", dict(iso=image(files=[("0.BIN;1", b"")]))),
			],
			"load-address": [
				("over the IP.BIN", dict(iso=patched((0xF0, 0x06003000)))),
				("past the end", dict(iso=patched((0xF0, 0x06100000 - len(BINARY) + 1)))),
			],
			"file-names": [
				("lower case", dict(iso=image(files=[("0.BIN;1", BINARY), ("readme.txt;1", b"text")]))),
				("two dots", dict(iso=image(files=[("0.BIN;1", BINARY), ("A.B.C;1", b"text")]))),
				("32 characters", dict(iso=image(files=[("0.BIN;1", BINARY), ("A" * 28 + ".TXT;1", b"text")]))),
			],
			"audio-tracks": [
				("a cut sector", dict(cue=CUE + AUDIO, audio=bytes(2352 * 200 - 1))),
				("nothing", dict(cue=CUE + AUDIO, audio=b"")),
			],
		}
		then = {"cue": [n for n in names if n != "cue"], "volume": [*volume_first, "file-names"], "first-file": volume_first[1:]}
		check(sorted(broken) == sorted(names), f"a requirement with no broken disc, or the reverse: {sorted(set(broken) ^ set(names))}")
		for name, cases in broken.items():
			for what, disc in cases:
				if disc.pop("cut", False):	# the volume's own size agrees with the image: only the file's says it was cut
					disc["iso"][16 * S + 80:16 * S + 88] = both(len(disc["iso"]) // S)
				got, code, text = verdicts(disc.pop("iso", None) or image(), **disc)
				expected = {n: "FAIL" if n == name else "-" if n in then.get(name, ()) else "ok" for n in names}
				check(code == 1 and got == expected, f"{name}, {what}: exit {code}, {text}")

		# What stops it before it asks: 2, and nothing written.
		project = base / "project"
		(project / "build/saturn").mkdir(parents=True)
		for what, args, says in (
			("no disc built", [str(project), "--no-build"], b"no disc in"),
			("--disc with a project", [str(project), "--disc", "x.cue"], b"goes alone"),
			("no such disc", ["--disc", str(base / "none.cue")], b"no such disc"),
			("a folder name with a '/'", [str(project), "--saroo", "a/b"], b"a folder's name"),
			("an unknown option", [str(project), "--fast"], b"unknown option"),
		):
			r = run(janus, "release", *args)
			check(r.returncode == 2 and says in r.stderr, f"{what}: exit {r.returncode}, {r.stderr!r}")
		check(not (project / "release").exists(), "a command that failed wrote a release folder")

	for failure in failures:
		print("FAIL:", failure)
	print(f"release_test: {len(names)} requirements, {count} discs, {len(failures)} failures")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
