#!/usr/bin/env python3
"""
Name:         satdisc_test.py
Description:  Test satdisc against independent ISO 9660 readers: xorriso/osirrox, and for the folders and Joliet
              names of #195 a reader of our own written from ECMA-119 and the Joliet specification; the full
              ISO 9660 names of #248 against that reader and, where it is installed, against xorrisofs's own;
              the files' order of #912 against that reader's extents;
              the directory records' dates of #315 against that reader and, where it is installed, osirrox's.
              Our reader runs on every system, so no check is skipped for want of a program.
Version:      0.7.1
Created:      17-11-2026
Modified:     30-12-2026 (0.7.1: satdisc by a relative path, on Windows too);
              30-12-2026 (0.7.0: the plain disc is read by our reader everywhere, and no longer exits 77 without
              xorriso);
              28-12-2026 (0.6.0: every path under a folder whose name no ANSI code page writes, #1094);
              24-12-2026 (0.5.0: the files' order, #912); 30-11-2026
Author:       Sebastian Toyos

Why the reference is xorriso: an independent reader. A test written against satdisc's own output
would fossilize its bugs. Windows and macOS have no xorriso, so there the reader is read_tree, written from
ECMA-119 and not from satdisc; where xorriso is installed both read the same images against the same sources, which
is what checks our reader.
"""

import datetime
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def windows_stack():
	"""Gives satdisc Windows' default 1 MB stack (POSIX only, run before exec). On 18-11-2026 MSVC's
	satdisc died with a stack overflow (0xC00000FD) on hello's disc, while Linux's 8 MB stack hid it:
	this way the Linux and macOS CI catch it too."""
	import resource
	resource.setrlimit(resource.RLIMIT_STACK, (1024 * 1024, resource.getrlimit(resource.RLIMIT_STACK)[1]))


SATDISC_PREEXEC = windows_stack if os.name == "posix" else None

# An audio track's sector: 2352 bytes, 588 stereo samples of 16 bits (#177).
AUDIO_SECTOR = 2352
# The pregap satdisc's cue gives every audio track: INDEX 00 at 00:00:00 and INDEX 01 at 00:02:00 of its
# file, 2 seconds of 75 sectors (#177).
PREGAP_SECTORS = 150


def run_satdisc(satdisc_path, *args, env=None):
	return subprocess.run([satdisc_path, *args], preexec_fn=SATDISC_PREEXEC, env=env, capture_output=True, text=True)


# WAVE_FORMAT_EXTENSIBLE's fields past the 16 bytes of the plain format: their size, the valid bits, the speakers
# and the PCM sub-format's GUID.
PCM_EXTENSION = struct.pack("<HHI", 22, 16, 3) + bytes.fromhex("0100000000001000800000aa00389b71")


def wav_chunk(kind, data):
	"""A RIFF chunk, with the byte of padding an odd size takes."""
	return kind + struct.pack("<I", len(data)) + data + bytes(len(data) & 1)


def wav_format(tag=1, channels=2, rate=44100, bits=16):
	"""A fmt chunk's 16 bytes; CD audio's by default."""
	frame = channels * bits // 8
	return struct.pack("<HHIIHH", tag, channels, rate, rate * frame, frame, bits)


def wav_file(chunks):
	return b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks


def check_tracks(satdisc_path, tmp):
	"""satdisc track and the cue of its files (#177): no ISO reader needed, so it runs everywhere. The
	reference is the rule written here: the pregap's silence, the file as it is, the last sector padded
	with silence; and the cue's lines for each track, in its files' order."""
	failures = []
	# A file with a partial last sector, and one of whole sectors; the bytes are random so a shift shows.
	cases = [("tracks-01.bin", os.urandom(AUDIO_SECTOR * 3 + 100)), ("tracks-02.bin", os.urandom(AUDIO_SECTOR * 2))]
	for name, data in cases:
		source = tmp / (name + ".raw")
		source.write_bytes(data)
		res = run_satdisc(satdisc_path, "track", str(source), str(tmp / name))
		if res.returncode != 0:
			failures.append(f"satdisc track {name} exited {res.returncode}: {res.stderr.strip()}")
			continue
		padding = (-len(data)) % AUDIO_SECTOR
		want = bytes(PREGAP_SECTORS * AUDIO_SECTOR) + data + bytes(padding)
		got = (tmp / name).read_bytes()
		if got != want:
			failures.append(f"satdisc track {name}: {len(got)} bytes, want {len(want)} (the pregap, the file, "
				f"{padding} bytes of padding), first difference at {next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))}")

	# What a track can't be: an empty file, and one that isn't whole stereo samples of 16 bits (4 bytes).
	for name, data in [("empty.raw", b""), ("odd.raw", bytes(AUDIO_SECTOR + 2))]:
		source = tmp / name
		source.write_bytes(data)
		out = tmp / (name + ".bin")
		res = run_satdisc(satdisc_path, "track", str(source), str(out))
		if res.returncode == 0:
			failures.append(f"satdisc track {name} ({len(data)} bytes) must be refused (exit 1)")
		if out.exists():
			failures.append(f"satdisc track {name}: refused, but it left {out.name} behind")

	# A WAV's samples, not its header (#494), whatever its size: every one here is a multiple of 4, the case that was
	# taken as raw samples. A chunk before the samples and one after, one of an odd size with its byte of padding, and
	# the extensible format ffmpeg and others write.
	samples = os.urandom(AUDIO_SECTOR + 100)
	extra = wav_chunk(b"LIST", b"INFOx")
	for name, body in [("plain", wav_chunk(b"fmt ", wav_format()) + wav_chunk(b"data", samples)),
			("chunks", extra + wav_chunk(b"fmt ", wav_format()) + wav_chunk(b"data", samples) + extra),
			("extensible", wav_chunk(b"fmt ", wav_format(tag=0xFFFE) + PCM_EXTENSION) + wav_chunk(b"data", samples))]:
		source = tmp / (name + ".wav")
		source.write_bytes(wav_file(body))
		if source.stat().st_size % 4:
			failures.append(f"the test's {name}.wav isn't a multiple of 4 bytes: it doesn't check the case")
		out = tmp / (name + ".wav.bin")
		res = run_satdisc(satdisc_path, "track", str(source), str(out))
		want = bytes(PREGAP_SECTORS * AUDIO_SECTOR) + samples + bytes(-len(samples) % AUDIO_SECTOR)
		if res.returncode != 0:
			failures.append(f"satdisc track {name}.wav exited {res.returncode}: {res.stderr.strip()}")
		elif out.read_bytes() != want:
			failures.append(f"satdisc track {name}.wav: not the pregap, the WAV's samples and their padding")

	# A WAV that isn't CD audio, one cut short and one with no samples are refused, and say why.
	for name, body, reason in [
			("mono", wav_chunk(b"fmt ", wav_format(channels=1)) + wav_chunk(b"data", samples), "CD audio"),
			("rate", wav_chunk(b"fmt ", wav_format(rate=48000)) + wav_chunk(b"data", samples), "CD audio"),
			("bits", wav_chunk(b"fmt ", wav_format(bits=24)) + wav_chunk(b"data", samples), "CD audio"),
			("float", wav_chunk(b"fmt ", wav_format(tag=3)) + wav_chunk(b"data", samples), "CD audio"),
			("cut", wav_chunk(b"fmt ", wav_format()) + wav_chunk(b"data", samples)[:-4], "cut short"),
			("nodata", wav_chunk(b"fmt ", wav_format()), "no samples")]:
		source = tmp / (name + ".wav")
		source.write_bytes(wav_file(body))
		out = tmp / (name + ".wav.bin")
		res = run_satdisc(satdisc_path, "track", str(source), str(out))
		if res.returncode == 0 or reason not in res.stderr:
			failures.append(f"satdisc track {name}.wav: exit {res.returncode}, [{res.stderr.strip()}], want a refusal with \"{reason}\"")
		if out.exists():
			failures.append(f"satdisc track {name}.wav: refused, but it left {out.name} behind")

	# The cue of the two tracks: the data track, then each file in the order given, with its pregap; every name with
	# no folder, as Mednafen takes them (#1116).
	iso = tmp / "tracks.iso"
	iso.write_bytes(bytes(2048 * 16))
	res = run_satdisc(satdisc_path, "cue", str(iso), "tracks-01.bin", "tracks-02.bin")
	if res.returncode != 0:
		failures.append(f"satdisc cue of the tracks exited {res.returncode}: {res.stderr.strip()}")
	else:
		want_cue = (b'FILE "tracks.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
			b'FILE "tracks-01.bin" BINARY\n  TRACK 02 AUDIO\n    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n'
			b'FILE "tracks-02.bin" BINARY\n  TRACK 03 AUDIO\n    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n')
		got_cue = (tmp / "tracks.cue").read_bytes()
		if got_cue != want_cue:
			failures.append(f"the cue of the tracks is not the expected text: got [{got_cue!r}]")

	# A track in a folder, one that isn't there, and the arguments of before #1116 (the tracks' folder first) are
	# refused, and leave the cue there was.
	(tmp / "tracks").mkdir()
	(tmp / "tracks" / "01.bin").write_bytes(bytes(AUDIO_SECTOR))
	before = (tmp / "tracks.cue").read_bytes() if (tmp / "tracks.cue").exists() else None
	for what, args in [("a track in a folder", (iso, "tracks/01.bin")), ("a track that isn't there", (iso, "tracks-03.bin")),
			("the tracks' folder first", (tmp / "tracks", iso))]:
		res = run_satdisc(satdisc_path, "cue", *map(str, args))
		if res.returncode != 1:
			failures.append(f"satdisc cue with {what} exited {res.returncode}, want a refusal (1)")
		if ((tmp / "tracks.cue").read_bytes() if (tmp / "tracks.cue").exists() else None) != before or (tmp / "tracks.cue").parent.joinpath("tracks.cue.cue").exists():
			failures.append(f"satdisc cue with {what}: refused, but it wrote a cue")
	return failures


# The tree of #195: folders, names that aren't 8.3 (lower case, long, '-', a non-ASCII letter), a file of no
# bytes and one of exactly a sector, and folders down to ISO 9660's eighth level (the root is the first).
TREE = {
	"A.BIN": 3000, "ABS.TXT": 6, "BIB.TXT": 6, "CPY.TXT": 6,
	"inputs/test1": 700, "inputs/test1.expected": 900, "inputs/test10.expected": 2048,
	"json-patch-tests/cjson-utils-tests.json": 5000, "json-patch-tests/spec_tests.json": 0,
	"Ñandú.txt": 10, "deep/a/b/c/d/e/f/leaf.bin": 1,
}


def d_chars(s, n):
	"""d-characters (ECMA-119 7.4.1), as docs/decisions.md says satdisc makes them (#195): capitals for lower
	case, '_' for every other byte that isn't A-Z, 0-9 or _; the first n."""
	out = ""
	for b in s.encode("utf-8"):
		c = chr(b).upper() if chr(b).isascii() and chr(b).isalpha() else chr(b)
		out += c if c.isascii() and (c.isupper() or c.isdigit() or c == "_") else "_"
	return out[:n]


def level1(name, is_dir):
	"""A name's ISO 9660 Level 1 identifier by #195's rule, written here from docs/decisions.md: d-characters,
	the name cut to 8 and the extension to 3, and a file's "NAME.EXT;1" with the '.' even when there is no
	extension."""
	if is_dir:
		return d_chars(name, 8)
	base, dot, ext = name.rpartition(".") if "." in name else (name, "", "")
	return f"{d_chars(base, 8)}.{d_chars(ext, 3)};1"


def full_name(name, is_dir):
	"""A name's full ISO 9660 identifier by #248's rule, written here from docs/decisions.md: d-characters; a
	folder's cut to 30; a file's name and extension 30 together, the extension cut first but not below 3 (one
	of 3 or fewer stays whole), then the name to what is left."""
	if is_dir:
		return d_chars(name, 30)
	base, dot, ext = name.rpartition(".") if "." in name else (name, "", "")
	lb, le = len(base.encode("utf-8")), len(ext.encode("utf-8"))
	keep = le if le <= 3 or lb + le <= 30 else max(3, 30 - lb)
	return f"{d_chars(base, 30 - keep)}.{d_chars(ext, keep)};1"


def read_tree(image, joliet, extents=None):
	"""Our own reader of a volume's tree, written from ECMA-119 (9.1 directory records, 9.4 path tables) and the
	Joliet specification, independent of satdisc's code: {path: bytes} for files and the set of folders, from
	the directory records; and the path tables' folders, (L, M), each {path: extent}, checked to agree. extents, when
	given, gets each file's (first sector, sectors), an empty file taking one."""
	vd = None
	for sector in range(16, 32):
		d = image[sector * 2048:(sector + 1) * 2048]
		if d[1:6] != b"CD001" or d[0] == 255:
			break
		if (d[0] == 1 and not joliet) or (d[0] == 2 and joliet and d[88:91] == b"%/E"):
			vd = d
	if vd is None:
		return None
	decode = (lambda b: b.decode("utf-16-be")) if joliet else (lambda b: b.decode("ascii"))
	files, folders = {}, {}

	def walk(extent, length, path):
		folders[path] = extent
		data = image[extent * 2048:extent * 2048 + length]
		off = 0
		while off < len(data):
			n = data[off]
			if n == 0:
				off = (off // 2048 + 1) * 2048
				continue
			rec = data[off:off + n]
			ext, size, flags, idl = struct.unpack("<I", rec[2:6])[0], struct.unpack("<I", rec[10:14])[0], rec[25], rec[32]
			ident = rec[33:33 + idl]
			if ident not in (b"\x00", b"\x01"):
				name = decode(ident)
				full = f"{path}/{name}" if path else name
				if flags & 2:
					walk(ext, size, full)
				else:
					files[full] = image[ext * 2048:ext * 2048 + size]
					if extents is not None:
						extents[full] = (ext, max(1, (size + 2047) // 2048))
			off += n

	root = vd[156:190]
	walk(struct.unpack("<I", root[2:6])[0], struct.unpack("<I", root[10:14])[0], "")
	size = struct.unpack("<I", vd[132:136])[0]
	tables = []
	for big, where in ((False, 140), (True, 148)):
		loc = struct.unpack(">I" if big else "<I", vd[where:where + 4])[0]
		pt = image[loc * 2048:loc * 2048 + size]
		entries, off = [], 0
		while off < len(pt):
			idl = pt[off]
			ext = struct.unpack(">I" if big else "<I", pt[off + 2:off + 6])[0]
			parent = struct.unpack(">H" if big else "<H", pt[off + 6:off + 8])[0]
			ident = pt[off + 8:off + 8 + idl]
			entries.append((ident, ext, parent))
			off += 8 + idl + (idl & 1)
		paths = {}
		for i, (ident, ext, parent) in enumerate(entries):
			if i == 0:
				paths[i + 1] = ""
				continue
			pp = paths.get(parent)
			paths[i + 1] = decode(ident) if pp == "" else f"{pp}/{decode(ident)}"
		tables.append({paths[i + 1]: e[1] for i, e in enumerate(entries)})
	return files, folders, tables


def check_tree(satdisc_path, tmp, env):
	"""#195's tree: satdisc writes it, and both its trees read back with our reader and, where it is installed,
	with xorriso; the names satdisc refuses, each one change from a tree it takes."""
	failures = []
	ip = tmp / "IP.BIN"
	ip.write_bytes(os.urandom(4352))
	src = tmp / "tree"
	want = {}
	for rel, size in TREE.items():
		p = src / rel
		p.parent.mkdir(parents=True, exist_ok=True)
		data = os.urandom(size)
		p.write_bytes(data)
		want[rel] = data
	(src / ".hidden").write_bytes(b"x")
	out = tmp / "tree-out"
	out.mkdir()
	res = run_satdisc(satdisc_path, "iso", str(src), str(ip), str(out), "tree")
	if res.returncode != 0:
		return [f"satdisc iso of #195's tree exited {res.returncode}: {res.stderr.strip()}"]
	image = (out / "tree.iso").read_bytes()
	if len(image) // 2048 != struct.unpack("<I", image[16 * 2048 + 80:16 * 2048 + 84])[0]:
		failures.append("the tree's volume space size is not its image's sectors")

	want_folders = {""} | {"/".join(rel.split("/")[:i]) for rel in TREE for i in range(1, rel.count("/") + 1)}
	got = read_tree(image, True)
	if got is None:
		failures.append("the tree has no Joliet SVD (type 2, escape %/E)")
	else:
		files, folders, tables = got
		strip = {k[:-2] if k.endswith(";1") else k: v for k, v in files.items()}
		if strip != want:
			failures.append(f"the Joliet tree's files: {sorted(strip)} with their bytes; want {sorted(want)}")
		for name, table in zip(("L", "M"), tables):
			if table != folders or set(table) != want_folders:
				failures.append(f"the Joliet {name} path table {table} doesn't give the directories' folders {folders}")

	got = read_tree(image, False)
	want_iso = {}
	for rel, data in want.items():
		parts = rel.split("/")
		want_iso["/".join([level1(p, True) for p in parts[:-1]] + [level1(parts[-1], False)])] = data
	if got is None:
		failures.append("the tree has no PVD")
	else:
		files, folders, tables = got
		if files != want_iso:
			failures.append(f"the primary tree's files: {sorted(files)} with their bytes; want {sorted(want_iso)}")
		for name, table in zip(("L", "M"), tables):
			if table != folders:
				failures.append(f"the primary {name} path table {table} doesn't give the directories' folders {folders}")
		root = sorted(k for k in files if "/" not in k) + sorted(k for k in folders if k and "/" not in k)
		if min(root) != "A.BIN;1":
			failures.append(f"the root's first entry is {min(root)}, not A.BIN")

	# A disc folder's own IP.BIN (#70): the SDK writes it into the root, where it is the system area's and not a file
	# of the disc, so the image is the one without it (the system area from the IP.BIN given, which another one there
	# doesn't change). One in a subfolder is a file like any other.
	src_ip = tmp / "tree-ip"
	shutil.copytree(src, src_ip)
	(src_ip / "IP.BIN").write_bytes(os.urandom(4352))
	(src_ip / "inputs" / "IP.BIN").write_bytes(b"sub")
	res = run_satdisc(satdisc_path, "iso", str(src_ip), str(ip), str(out), "tree-ip")
	if res.returncode != 0:
		failures.append(f"satdisc iso of the tree with its IP.BIN exited {res.returncode}: {res.stderr.strip()}")
	else:
		got = read_tree((out / "tree-ip.iso").read_bytes(), False)
		files = got[0] if got else {}
		if "IP.BIN;1" in files or files.get("INPUTS/IP.BIN;1") != b"sub" or (out / "tree-ip.iso").read_bytes()[:32768] != image[:32768]:
			failures.append(f"with an IP.BIN in the root and one in inputs/, the image's files are {sorted(files)}: want the "
				"root's left out (the system area the IP.BIN given) and inputs/IP.BIN kept")

	if shutil.which("xorriso") and shutil.which("osirrox"):
		# -read_fs before -indev picks the tree xorriso loads: norock the Joliet one, ecma119 the primary one.
		# xorriso shows "NAME.;1" as NAME, as readers do: no version, no '.' before an empty extension.
		for joliet, expect in ((True, want), (False, {k[:-2].rstrip("."): v for k, v in want_iso.items()})):
			x = tmp / ("x-joliet" if joliet else "x-iso")
			res = subprocess.run(["osirrox", "-read_fs", "norock" if joliet else "ecma119", "-indev", str(out / "tree.iso"),
				"-extract", "/", str(x)], capture_output=True, text=True)
			if res.returncode != 0:
				failures.append(f"osirrox {'(Joliet) ' if joliet else '(primary) '}failed: {res.stderr.strip()[-500:]}")
				continue
			read = {p.relative_to(x).as_posix(): p.read_bytes() for p in x.rglob("*") if p.is_file()}
			if read != expect:
				failures.append(f"osirrox {'(Joliet)' if joliet else '(primary)'} extracts {sorted(read)}; want {sorted(expect)}")

	# Refused, exit 1, naming what: each tree is the one above with one thing added.
	refused = {
		"collision": ({"a-b.bin": 1, "a_b.bin": 1}, "A_B.BIN"),
		"folder-first": ({"0data/x.bin": 1}, "0data"),
		"file-first": ({"01TITLE.BIN": 1}, "01TITLE.BIN"),
		"too-deep": ({"deep/a/b/c/d/e/f/g/leaf.bin": 1}, "g"),
		"joliet-long": ({"x" * 61 + ".bin": 1}, "x" * 61),
	}
	if os.name == "posix":
		refused["joliet-char"] = ({"what?.txt": 1}, "what?.txt")
	for case, (extra, holds) in refused.items():
		d = tmp / f"refused-{case}"
		shutil.copytree(src, d)
		for rel, size in extra.items():
			(d / rel).parent.mkdir(parents=True, exist_ok=True)
			(d / rel).write_bytes(bytes(size))
		res = run_satdisc(satdisc_path, "iso", str(d), str(ip), str(out), case)
		if res.returncode != 1 or holds not in res.stderr:
			failures.append(f"satdisc iso must refuse {case} (exit 1, naming {holds!r}); exit {res.returncode}, {res.stderr.strip()!r}")
	return failures


def check_order(satdisc_path, tmp, env):
	"""satdisc iso --order (#912): the files the order names follow one another, after the program; the rest keep their
	order; the directories' records and every file's bytes are the disc's without it, in both volumes. The control is
	that disc, whose files must not be in the order asked for. And the orders satdisc refuses."""
	failures = []
	ip = tmp / "IP.BIN"
	ip.write_bytes(bytes(4352))
	src = tmp / "order"
	for rel, size in TREE.items():
		p = src / rel
		p.parent.mkdir(parents=True, exist_ok=True)
		p.write_bytes(os.urandom(size))
	out = tmp / "order-out"
	out.mkdir()
	# Files of folders and of the root by turns, in no order of names.
	order = sorted((rel for rel in TREE if rel != "A.BIN"), key=lambda rel: rel[::-1])[:5]
	listing = tmp / "order.txt"

	def image(name, lines, newline="\n"):
		listing.write_text("".join(line + newline for line in lines), encoding="utf-8", newline="")
		return run_satdisc(satdisc_path, "iso", *(("--order", str(listing)) if lines else ()), str(src), str(ip), str(out),
			name, env=env)

	def chained(extents, first):
		"""Whether the order's files follow one another, the first right after the file first."""
		at = sum(extents[first])
		for rel in order:
			if extents[rel + ";1"][0] != at:
				return False
			at = sum(extents[rel + ";1"])
		return True

	read = {}
	for name, lines, newline in (("plain", [], ""), ("ordered", order, "\n"), ("crlf", order, "\r\n")):
		res = image(name, lines, newline)
		if res.returncode != 0:
			return [f"satdisc iso of {name} exited {res.returncode}: {res.stderr.strip()}"]
		data = (out / f"{name}.iso").read_bytes()
		extents = {}
		# The Joliet tree has the names of the folder, which the order's are.
		joliet = read_tree(data, True, extents)
		read[name] = (joliet, read_tree(data, False), extents, data)
	if chained(read["plain"][2], "A.BIN;1"):
		failures.append("the control: the disc with no order has its files in the order asked for")
	if not chained(read["ordered"][2], "A.BIN;1"):
		failures.append(f"with --order the files {order} don't follow A.BIN and one another: {read['ordered'][2]}")
	if read["crlf"][3] != read["ordered"][3]:
		failures.append("an order with CRLF line ends gives another image")
	for at, what in ((0, "Joliet"), (1, "primary")):
		if read["plain"][at][0] != read["ordered"][at][0] or list(read["plain"][at][0]) != list(read["ordered"][at][0]):
			failures.append(f"the order changes the {what} tree's files or their records' order")
	rest = [[k for k, _ in sorted(read[n][2].items(), key=lambda kv: kv[1]) if k[:-2] not in order] for n in ("plain", "ordered")]
	if rest[0] != rest[1]:
		failures.append(f"the files the order doesn't name are {rest[1]}, not in the order they had: {rest[0]}")
	extents = read["ordered"][2]
	at = min(e for e, _ in extents.values())
	for _, (e, n) in sorted(extents.items(), key=lambda kv: kv[1]):
		if e != at:
			failures.append("with --order the files leave a gap or overlap")
			break
		at = e + n
	# The program where the order puts it, when it names it.
	res = image("program", [order[0], "A.BIN"])
	extents = {}
	if res.returncode == 0:
		read_tree((out / "program.iso").read_bytes(), True, extents)
	if res.returncode != 0 or extents["A.BIN;1"][0] != sum(extents[order[0] + ";1"]):
		failures.append(f"an order that names A.BIN second doesn't put it there: exit {res.returncode}, {extents}")
	folder = next(rel for rel in TREE if "/" in rel).split("/")[0]
	for case, lines, holds in (("a name that isn't on the disc", [order[0], "NOT/THERE.BIN"], "NOT/THERE.BIN"),
			("a folder", [folder], folder), ("a file twice", [order[0], order[1], order[0]], order[0])):
		res = image("refused", lines)
		if res.returncode != 1 or holds not in res.stderr or (out / "refused.iso").exists():
			failures.append(f"satdisc iso must refuse an order with {case}, naming {holds!r}: exit {res.returncode}, "
				f"{res.stderr.strip()!r}")
	return failures


# The tree of #248: the data folder of SaturnRingLib's sample "VDP2 - RBG0 Rotation Parameters" (796552f) as its
# names are, where testgrass.aseprite and testgrass2.aseprite are one name in Level 1 and
# overworld_tileset_grass.aseprite is past 31 characters; and names at each edge of the full names' rule, each
# one that xorriso 1.5.6 was measured on (docs/decisions.md, #248). The sizes are in thousands of bytes.
FULL_TREE = {
	"A.BIN": 3, "ABS.TXT": 1, "BIB.TXT": 1, "CPY.TXT": 1,
	"data/CLOUDS.bin": 5, "data/GROUND.bin": 4, "data/TILE.bin": 1,
	"data/testgrass.aseprite": 1, "data/testgrass2.aseprite": 2, "data/overworld_tileset_grass.aseprite": 3,
	"edge/" + "n" * 27 + ".eee": 1,                        # 30: whole
	"edge/" + "r" * 29 + ".e": 2,                          # 30: whole
	"edge/" + "m" * 31 + ".txt": 3,                        # an extension of 3 stays: the name cut to 27
	"edge/" + "t" * 35 + ".longext": 4,                    # the extension cut to 3, the name to 27
	"edge/" + "p" * 20 + "." + "q" * 11: 5,                # the extension cut to 10
	"edge/x.abcdefghijklmnopqrstuvwxyz0123456789": 6,      # the extension cut to 29
	"edge/" + "s" * 35: 7,                                 # no extension: the name cut to 30
	"edge/01 Backbeat.ogg": 8, "edge/a-b.c.d": 9, "edge/noext": 10,
	"a_folder_name_of_thirty_five_chars/f.txt": 11,        # a folder cut to 30
}


def check_full_names(satdisc_path, tmp, env):
	"""#248: satdisc iso --full-names writes full ISO 9660 names in the primary volume, by the rule written in
	docs/decisions.md and as xorrisofs -full-iso9660-filenames (SaturnRingLib's line) writes them; without the
	switch the same tree is refused as before, and a tree of 8.3 names gives the same image either way. A folder
	with a '.' is not in the tree: xorrisofs keeps the '.', which isn't a d-character, and satdisc makes it '_'."""
	failures = []
	ip = tmp / "IP.BIN"
	ip.write_bytes(os.urandom(4352))
	src = tmp / "full-tree"
	want = {}
	for rel, size in FULL_TREE.items():
		p = src / rel
		p.parent.mkdir(parents=True, exist_ok=True)
		data = os.urandom(size * 1000)
		p.write_bytes(data)
		want[rel] = data
	out = tmp / "full-out"
	out.mkdir()

	# Level 1, the default: refused as SaturnRingLib's sample was (#248's report), naming the shared name.
	res = run_satdisc(satdisc_path, "iso", str(src), str(ip), str(out), "level1", env=env)
	if res.returncode != 1 or "are both TESTGRAS.ASE;1 in ISO 9660 Level 1" not in res.stderr:
		failures.append(f"satdisc iso without --full-names must refuse #248's tree (exit 1, TESTGRAS.ASE;1 in Level 1); "
			f"exit {res.returncode}, {res.stderr.strip()!r}")

	res = run_satdisc(satdisc_path, "iso", "--full-names", str(src), str(ip), str(out), "full", env=env)
	if res.returncode != 0:
		return failures + [f"satdisc iso --full-names of #248's tree exited {res.returncode}: {res.stderr.strip()}"]
	image = (out / "full.iso").read_bytes()
	want_iso = {}
	for rel, data in want.items():
		parts = rel.split("/")
		want_iso["/".join([full_name(p, True) for p in parts[:-1]] + [full_name(parts[-1], False)])] = data
	got = read_tree(image, False)
	if got is None:
		failures.append("#248's tree has no PVD")
	else:
		files, folders, tables = got
		if files != want_iso:
			failures.append(f"the primary tree's files: {sorted(files)} with their bytes; want {sorted(want_iso)}")
		for name, table in zip(("L", "M"), tables):
			if table != folders:
				failures.append(f"the primary {name} path table {table} doesn't give the directories' folders {folders}")
	got = read_tree(image, True)
	if got is None:
		failures.append("#248's tree has no Joliet SVD: its names as they are must still be there")
	else:
		strip = {k[:-2] if k.endswith(";1") else k: v for k, v in got[0].items()}
		if strip != want:
			failures.append(f"the Joliet tree's files: {sorted(strip)}; want {sorted(want)}")

	# SaturnRingLib's own line (saturnringlib/shared.mk, 796552f): its primary tree is the reference for the names.
	if shutil.which("xorrisofs"):
		ref = out / "xorrisofs.iso"
		res = subprocess.run(["xorrisofs", "--norock", "-quiet", "-full-iso9660-filenames", "-o", str(ref), str(src)],
			capture_output=True, text=True)
		if res.returncode != 0:
			failures.append(f"xorrisofs -full-iso9660-filenames failed: {res.stderr.strip()[-500:]}")
		else:
			theirs = read_tree(ref.read_bytes(), False)
			ours = read_tree(image, False)
			if theirs is None or ours is None:
				failures.append("xorrisofs's or satdisc's image has no PVD")
			elif theirs[0] != ours[0] or set(theirs[1]) != set(ours[1]):
				only_theirs = sorted(set(theirs[0]) - set(ours[0])) + sorted(set(theirs[1]) - set(ours[1]))
				only_ours = sorted(set(ours[0]) - set(theirs[0])) + sorted(set(ours[1]) - set(theirs[1]))
				failures.append(f"the primary tree's names differ from xorrisofs -full-iso9660-filenames's: only "
					f"xorrisofs's {only_theirs}, only satdisc's {only_ours}")

	# Refused with --full-names too: two names one when cut, naming the shared one.
	d = tmp / "full-refused"
	shutil.copytree(src, d)
	(d / "edge" / ("m" * 32 + ".txt")).write_bytes(b"x")
	res = run_satdisc(satdisc_path, "iso", "--full-names", str(d), str(ip), str(out), "refused", env=env)
	shared = "M" * 27 + ".TXT;1"
	if res.returncode != 1 or f"are both {shared} in full ISO 9660 names" not in res.stderr:
		failures.append(f"satdisc iso --full-names must refuse two names that are both {shared} (exit 1); "
			f"exit {res.returncode}, {res.stderr.strip()!r}")

	# A tree of 8.3 names is the same image with the switch and without it, byte for byte.
	plain = tmp / "plain-tree"
	for rel in ("A.BIN", "ABS.TXT", "BIB.TXT", "CPY.TXT", "DATA/GROUND.BIN", "DATA/CLOUDS.BIN"):
		(plain / rel).parent.mkdir(parents=True, exist_ok=True)
		(plain / rel).write_bytes(os.urandom(3000))
	images = []
	for args in ((), ("--full-names",)):
		res = run_satdisc(satdisc_path, "iso", *args, str(plain), str(ip), str(out), "plain", env=env)
		if res.returncode != 0:
			failures.append(f"satdisc iso {' '.join(args)} of a tree of 8.3 names exited {res.returncode}: {res.stderr.strip()}")
			return failures
		images.append((out / "plain.iso").read_bytes())
	if images[0] != images[1]:
		failures.append("a tree of 8.3 names gives another image with --full-names")
	return failures


# A directory record's date and time (ECMA-119 9.1.5, the record's BP 19 to 25): seven bytes, the number of years
# since 1900, the month (1-12), the day (1-31), the hour (0-23), the minute, the second, and the offset from Greenwich
# Mean Time in 15-minute intervals, -48 to +52, a signed byte (7.1.2).
DIR_DATE_START = 18
DIR_DATE_BYTES = 7
DIR_DATE_YEAR_BASE = 1900
DIR_DATE_GMT_STEP_MINUTES = 15
# The years the byte holds past DIR_DATE_YEAR_BASE: one unsigned byte (7.1.1), 0 to 255.
DIR_DATE_YEAR_MAX = 255

# SOURCE_DATE_EPOCH and its UTC date, written here from the calendar and not worked out from the epoch: one before 2000,
# the date the other checks master with, and one after, each field different. satdisc before #315 wrote the year's
# byte as tm_year - 100, clamped to 0-99: the first read 1900, the second 1910.
DATES = [
	(820497600, (1996, 1, 1, 12, 0, 0)),
	(1276590645, (2010, 6, 15, 8, 30, 45)),
]
# 2156-01-01 00:00:00 UTC: 256 years past DIR_DATE_YEAR_BASE, one more than the byte holds.
DATE_PAST_BYTE = 5869584000
# The PVD's volume creation date (ECMA-119 8.4.26.1, byte 813 of the PVD, from 8.4.26): YYYYMMDDHHMMSS, hundredths and
# the offset from GMT in 15-minute steps, 0 for UTC. DATE_PAST_BYTE's, from the calendar.
PVD_SECTOR = 16
PVD_CREATION_DATE = 813
DATE_PAST_BYTE_PVD = b"2156010100000000\x00"
# SOURCE_DATE_EPOCH values that aren't the whole number reproducible-builds.org's specification asks for (`date +%s`'s
# digits, '-' before them for a date before 1970): satdisc must refuse each one (#336). Empty; letters; a date; a space
# before; a fraction; '+'; hexadecimal; '-' alone; one past INT64_MAX (9223372036854775807).
EPOCHS_REFUSED = ["", "abc", "1996-01-01", " 820497600", "820497600.5", "+820497600", "0x30E8F340", "-",
	"9223372036854775808"]


def read_dates(image):
	"""Every directory record's date bytes, from our own reader of ECMA-119 (8.4 and 8.5 the volume descriptors from
	sector 16, 9.1 the directory records), independent of satdisc's code: {"<volume> <path>": the 7 bytes} for the
	primary volume and every supplementary one (Joliet's), the root's record in its descriptor and each directory's
	"." and ".." included."""
	dates = {}
	for sector in range(16, 32):
		vd = image[sector * 2048:(sector + 1) * 2048]
		if vd[1:6] != b"CD001" or vd[0] == 255:
			break
		if vd[0] not in (1, 2):
			continue
		volume = "primary" if vd[0] == 1 else "supplementary"
		decode = (lambda b: b.decode("utf-16-be")) if vd[0] == 2 else (lambda b: b.decode("ascii"))
		root = vd[156:190]
		dates[f"{volume} root's record in its descriptor"] = root[DIR_DATE_START:DIR_DATE_START + DIR_DATE_BYTES]

		def walk(extent, length, path):
			data = image[extent * 2048:extent * 2048 + length]
			off = 0
			while off < len(data):
				n = data[off]
				if n == 0:
					off = (off // 2048 + 1) * 2048
					continue
				rec = data[off:off + n]
				ident = rec[33:33 + rec[32]]
				name = {b"\x00": ".", b"\x01": ".."}.get(ident) or decode(ident)
				dates[f"{volume} /{path}{name}"] = rec[DIR_DATE_START:DIR_DATE_START + DIR_DATE_BYTES]
				if rec[25] & 2 and name not in (".", ".."):
					walk(struct.unpack("<I", rec[2:6])[0], struct.unpack("<I", rec[10:14])[0], f"{path}{name}/")
				off += n

		walk(struct.unpack("<I", root[2:6])[0], struct.unpack("<I", root[10:14])[0], "")
	return dates


def dir_date(b):
	"""A directory record's date (ECMA-119 9.1.5) as a UTC datetime: the year counted from DIR_DATE_YEAR_BASE, and the
	offset from Greenwich Mean Time, in DIR_DATE_GMT_STEP_MINUTES intervals, taken out. ValueError if it is no date."""
	local = datetime.datetime(DIR_DATE_YEAR_BASE + b[0], b[1], b[2], b[3], b[4], b[5])
	return local - datetime.timedelta(minutes=DIR_DATE_GMT_STEP_MINUTES * struct.unpack("b", b[6:7])[0])


def check_dates(satdisc_path, tmp):
	"""#315: every directory record's date, the primary volume's and the Joliet one's, is SOURCE_DATE_EPOCH's, read by our
	own reader of ECMA-119 9.1.5 and, where it is installed, by osirrox (each file's time as it extracts it from either
	tree), with a date before 2000 and one after; past what the byte holds, the year is DIR_DATE_YEAR_MAX."""
	failures = []
	ip = tmp / "IP.BIN"
	ip.write_bytes(os.urandom(4352))
	src = tmp / "dates"
	# data/long_name.bin isn't 8.3, so the image carries the Joliet tree too (satdisc writes it only then, #195).
	for rel in ("A.BIN", "ABS.TXT", "BIB.TXT", "CPY.TXT", "data/long_name.bin"):
		(src / rel).parent.mkdir(parents=True, exist_ok=True)
		(src / rel).write_bytes(os.urandom(100))
	out = tmp / "dates-out"
	out.mkdir()

	def master(epoch):
		env = os.environ.copy()
		env["SOURCE_DATE_EPOCH"] = str(epoch)
		res = run_satdisc(satdisc_path, "iso", str(src), str(ip), str(out), f"d{epoch}", env=env)
		if res.returncode != 0:
			failures.append(f"satdisc iso with SOURCE_DATE_EPOCH={epoch} exited {res.returncode}: {res.stderr.strip()}")
			return None
		return out / f"d{epoch}.iso"

	for epoch, fields in DATES:
		iso = master(epoch)
		if iso is None:
			continue
		want = datetime.datetime(*fields)
		dates = read_dates(iso.read_bytes())
		# The two volumes, each with its root's record, ".", "..", the four files, data and data's ".", ".." and file.
		if len(dates) != 2 * 11 or not any(where.startswith("supplementary") for where in dates):
			failures.append(f"SOURCE_DATE_EPOCH={epoch}: our reader finds {len(dates)} directory records, want 22: {sorted(dates)}")
		for where, b in sorted(dates.items()):
			try:
				got = dir_date(b)
			except ValueError as e:
				failures.append(f"SOURCE_DATE_EPOCH={epoch}: the {where} record's date bytes {b.hex()} are no date ({e})")
				continue
			if got != want:
				failures.append(f"SOURCE_DATE_EPOCH={epoch}: the {where} record's date reads {got}, want {want} UTC "
					f"(bytes {b.hex()})")
		if shutil.which("osirrox"):
			# -read_fs before -indev picks the tree osirrox reads, the times with it: ecma119 the primary one, norock the
			# Joliet one. It gives an extracted file the time it reads, to the second.
			for tree in ("ecma119", "norock"):
				x = tmp / f"x-dates-{epoch}-{tree}"
				res = subprocess.run(["osirrox", "-read_fs", tree, "-indev", str(iso), "-extract", "/", str(x)],
					capture_output=True, text=True)
				if res.returncode != 0:
					failures.append(f"osirrox ({tree}) of SOURCE_DATE_EPOCH={epoch}'s image failed: {res.stderr.strip()[-500:]}")
					continue
				extracted = sorted(p for p in x.rglob("*") if p.is_file())
				if len(extracted) != 5:
					failures.append(f"osirrox ({tree}) extracts {[p.relative_to(x).as_posix() for p in extracted]}, want 5 files")
				for p in extracted:
					if p.stat().st_mtime_ns != epoch * 10**9:
						failures.append(f"osirrox ({tree}) reads {p.relative_to(x).as_posix()}'s time as "
							f"{p.stat().st_mtime_ns / 10**9}, want SOURCE_DATE_EPOCH={epoch} ({want} UTC)")

	# Past 2155 the year doesn't fit the byte: it is DIR_DATE_YEAR_MAX, not the year's low byte (256 would be 0, 1900).
	# On every system: until #336 satdisc read SOURCE_DATE_EPOCH with atol, and Windows' long is 32 bits, so there 2156
	# mastered as 2038-01-19 03:14:07 (measured 29-11-2026). The PVD's creation date (ECMA-119 8.4.26.1, 16 digits and
	# the offset byte) holds the whole year, so it says which date satdisc read.
	iso = master(DATE_PAST_BYTE)
	if iso is not None:
		image = iso.read_bytes()
		years = {where: b[0] for where, b in read_dates(image).items()}
		wrong = {where: y for where, y in years.items() if y != DIR_DATE_YEAR_MAX}
		if not years or wrong:
			failures.append(f"SOURCE_DATE_EPOCH={DATE_PAST_BYTE} (2156): the year's byte must be {DIR_DATE_YEAR_MAX} in "
				f"every record; it is {wrong or 'in none'}")
		created = image[PVD_SECTOR * 2048 + PVD_CREATION_DATE:PVD_SECTOR * 2048 + PVD_CREATION_DATE + len(DATE_PAST_BYTE_PVD)]
		if created != DATE_PAST_BYTE_PVD:
			failures.append(f"SOURCE_DATE_EPOCH={DATE_PAST_BYTE} (2156): the PVD's creation date is {created!r}, "
				f"want {DATE_PAST_BYTE_PVD!r}")

	# What isn't a whole number stops satdisc with a message naming SOURCE_DATE_EPOCH, and no image (#336); until then
	# atol read each of these as a number (0, 1970, for most) and mastered it without a word.
	for i, epoch in enumerate(EPOCHS_REFUSED):
		env = os.environ.copy()
		env["SOURCE_DATE_EPOCH"] = epoch
		name = f"refused{i}"
		res = run_satdisc(satdisc_path, "iso", str(src), str(ip), str(out), name, env=env)
		if res.returncode == 0 or "SOURCE_DATE_EPOCH" not in res.stderr:
			failures.append(f"SOURCE_DATE_EPOCH={epoch!r} isn't a whole number: satdisc iso exited {res.returncode} "
				f"with {res.stderr.strip()!r}, want an error naming SOURCE_DATE_EPOCH")
		if (out / f"{name}.iso").exists():
			failures.append(f"SOURCE_DATE_EPOCH={epoch!r} isn't a whole number: satdisc iso wrote {name}.iso")
	return failures


# A folder and file names with letters no one ANSI code page writes together (#1094).
PLAIN_NAMES = ("plain", "disc", "track.bin")
FOREIGN_NAMES = ("\u30bb\u30fc\u30d6 \u00f1 \u6e2c\u8a66", "\u30c7\u30a3\u30b9\u30af", "\u97f3 01.bin")


def check_names(satdisc_path, tmp, env):
	"""A disc built from sources and into an output under a folder outside the ANSI code page is byte for byte the one
	built under a plain folder: iso with --order, track and cue take every path there (#1094)."""
	built = []
	for folder, name, track in (PLAIN_NAMES, FOREIGN_NAMES):
		root = tmp / folder
		src, out = root / "cd", root / "out"
		src.mkdir(parents=True)
		out.mkdir()
		for i, rel in enumerate(("A.BIN", "ABS.TXT", "BIB.TXT", "CPY.TXT", "Z.BIN")):
			(src / rel).write_bytes(bytes([i + 1]) * 3000)
		(root / "IP.BIN").write_bytes(bytes(range(256)) * 17)
		(root / "order.txt").write_bytes(b"Z.BIN\nA.BIN\n")
		(root / "music.wav").write_bytes(wav_file(wav_chunk(b"fmt ", wav_format()) + wav_chunk(b"data", bytes(4 * 1000))))
		iso = out / f"{name}.iso"
		for args in (("iso", "--order", str(root / "order.txt"), str(src), str(root / "IP.BIN"), str(out), name),
				("track", str(root / "music.wav"), str(out / track)), ("cue", str(iso), track)):
			res = run_satdisc(satdisc_path, *args, env=env)
			if res.returncode != 0:
				return [f"satdisc {args[0]} under {folder!a} exited {res.returncode}: {res.stderr.strip()!a}"]
		wanted = sorted([f"{name}.iso", f"{name}.cue", track])
		written = sorted(p.name for p in out.iterdir())
		if written != wanted:
			return [f"under {folder!a} satdisc wrote {written}, want {wanted}"]
		cue = (out / f"{name}.cue").read_bytes().replace(name.encode(), b"<disc>").replace(track.encode(), b"<track>")
		built.append((iso.read_bytes(), (out / track).read_bytes(), cue))
	return [f"the {what} built under {FOREIGN_NAMES[0]!a} differs from the one built under {PLAIN_NAMES[0]!a}"
		for what, plain, foreign in zip(("image", "track", "cue"), *built) if plain != foreign]


def main():
	# The audio tracks first: they need no ISO reader, so they are checked on every system (#177).
	if len(sys.argv) == 2 and os.path.isfile(sys.argv[1]):
		with tempfile.TemporaryDirectory() as tmpdir:
			# Absolute: Windows' CreateProcess doesn't find a relative path written with '/'.
			failures = check_tracks(str(Path(sys.argv[1]).resolve()), Path(tmpdir))
		if failures:
			for f in failures:
				print(f)
			return 1
		print("ok: satdisc track writes the pregap, the file and its padding; the cue lists the tracks in order")
		# Paths outside the ANSI code page (#1094).
		with tempfile.TemporaryDirectory() as tmpdir:
			env = os.environ.copy()
			env["SOURCE_DATE_EPOCH"] = "820497600"
			failures = check_names(str(Path(sys.argv[1]).resolve()), Path(tmpdir), env)
		if failures:
			for f in failures:
				print(f)
			return 1
		print("ok: satdisc iso, track and cue work under a folder named outside the ANSI code page (#1094)")
		# The folders and names of #195: our reader everywhere, xorriso's where it is installed.
		with tempfile.TemporaryDirectory() as tmpdir:
			env = os.environ.copy()
			env["SOURCE_DATE_EPOCH"] = "820497600"
			failures = check_tree(str(Path(sys.argv[1]).resolve()), Path(tmpdir), env)
		if failures:
			for f in failures:
				print(f)
			return 1
		print("ok: satdisc writes folders and names that aren't 8.3 (#195): the Joliet tree and the primary one read "
			"back as their sources, path tables included" + ("" if shutil.which("xorriso") else " (xorriso not installed)"))
		# The files' order of #912, with our reader.
		with tempfile.TemporaryDirectory() as tmpdir:
			env = os.environ.copy()
			env["SOURCE_DATE_EPOCH"] = "820497600"
			failures = check_order(str(Path(sys.argv[1]).resolve()), Path(tmpdir), env)
		if failures:
			for f in failures:
				print(f)
			return 1
		print("ok: satdisc iso --order lays the files out in the order given, after the program (#912)")
		# The full ISO 9660 names of #248: our reader everywhere, xorrisofs's names where it is installed.
		with tempfile.TemporaryDirectory() as tmpdir:
			env = os.environ.copy()
			env["SOURCE_DATE_EPOCH"] = "820497600"
			failures = check_full_names(str(Path(sys.argv[1]).resolve()), Path(tmpdir), env)
		if failures:
			for f in failures:
				print(f)
			return 1
		print("ok: satdisc iso --full-names writes full ISO 9660 names (#248), Level 1 stays the default" +
			(", the names are xorrisofs -full-iso9660-filenames's" if shutil.which("xorrisofs") else " (xorrisofs not installed)"))
		# The directory records' dates of #315: our reader everywhere, osirrox's where it is installed.
		with tempfile.TemporaryDirectory() as tmpdir:
			failures = check_dates(str(Path(sys.argv[1]).resolve()), Path(tmpdir))
		if failures:
			for f in failures:
				print(f)
			return 1
		print("ok: every directory record is dated SOURCE_DATE_EPOCH, before 2000 and after (#315)" +
			", 2156 keeps the byte's last year and the PVD's whole date, what isn't a whole number is refused (#336)" +
			("" if shutil.which("osirrox") else " (osirrox not installed)"))

	if len(sys.argv) != 2:
		print(f"usage: {sys.argv[0]} <path to satdisc>")
		return 1

	# Windows does not start a program by a relative path with /.
	satdisc_path = str(Path(sys.argv[1]).resolve())
	if not os.path.isfile(satdisc_path):
		print(f"satdisc not found at {satdisc_path}")
		return 1

	failures = []
	xorriso = shutil.which("xorriso") is not None and shutil.which("osirrox") is not None

	def fail(msg):
		failures.append(msg)

	with tempfile.TemporaryDirectory() as tmpdir:
		tmp = Path(tmpdir)
		cd_dir = tmp / "cd"
		out_dir = tmp / "out"
		extract_dir = tmp / "x"
		audio_dir = tmp / "audio"
		bad_dir = tmp / "bad"

		for d in [cd_dir, out_dir, extract_dir, audio_dir, bad_dir]:
			d.mkdir(parents=True, exist_ok=True)

		# Create test files
		ip_bin = os.urandom(4352)
		ip_bin_path = tmp / "IP.BIN"
		ip_bin_path.write_bytes(ip_bin)

		(cd_dir / "A.BIN").write_bytes(os.urandom(200000))
		(cd_dir / "DATA.DAT").write_bytes(os.urandom(2048))
		(cd_dir / "ONE.BIN").write_bytes(os.urandom(1))
		(cd_dir / "Z_LAST.BIN").write_bytes(os.urandom(6000))
		(cd_dir / "ABS.TXT").write_bytes(b"empty\n")
		(cd_dir / "BIB.TXT").write_bytes(b"empty\n")
		(cd_dir / "CPY.TXT").write_bytes(b"empty\n")
		(cd_dir / ".hidden").touch()

		env = os.environ.copy()
		env["SOURCE_DATE_EPOCH"] = "820497600"

		# Run satdisc iso: last arg is the base name, satdisc appends .iso
		iso_path = out_dir / "test.iso"
		res = subprocess.run(
			[satdisc_path, "iso", str(cd_dir), str(ip_bin_path), str(out_dir), "test"],
			preexec_fn=SATDISC_PREEXEC,
			env=env,
			capture_output=True,
			text=True
		)
		if res.returncode != 0:
			print(f"satdisc iso exited {res.returncode} (a negative code is the signal that killed it): {res.stdout} {res.stderr}")
			return 1

		if not iso_path.exists():
			print(f"no {iso_path} written")
			return 1

		image = iso_path.read_bytes()
		size = len(image)

		# Check size
		if size % 2048 != 0:
			fail(f"the image is {size} bytes, not a whole number of 2048-byte sectors")

		# Check system area
		if image[:4352] != ip_bin:
			fail("sectors 0-15 don't start with the IP.BIN")

		system_area_tail = image[4352:32768]
		if any(b != 0 for b in system_area_tail):
			fail("the system area after the IP.BIN is not zero")

		# PVD is in sector 16 (offset 32768)
		pvd_offset = 32768
		pvd = image[pvd_offset:pvd_offset + 2048]

		def pvd_read(offset, length):
			return pvd[offset:offset + length]

		def u32le(offset):
			return struct.unpack('<I', pvd[offset:offset + 4])[0]

		def u32be(offset):
			return struct.unpack('>I', pvd[offset:offset + 4])[0]

		# PVD checks
		if pvd_read(0, 1)[0] != 1:
			fail("PVD byte 0 (type) must be 1")

		if pvd_read(1, 5) != b"CD001":
			fail("PVD bytes 1-5 must be CD001")

		if pvd_read(8, 32) != b"SEGA SEGASATURN                 ":
			fail("PVD 8-39 system id must be 'SEGA SEGASATURN' padded with spaces to 32")

		expected_sectors = size // 2048
		if u32le(80) != expected_sectors:
			fail(f"PVD 80 volume space size (LE) is {u32le(80)}, the image has {expected_sectors} sectors")

		if u32be(84) != expected_sectors:
			fail(f"PVD 84 volume space size (BE) is {u32be(84)}, the image has {expected_sectors} sectors")

		if u32le(132) != 10:
			fail(f"PVD 132 path table size (LE) is {u32le(132)}, one root entry is 10 bytes")

		if u32be(136) != 10:
			fail(f"PVD 136 path table size (BE) is {u32be(136)}, must be 10")

		if pvd_read(156, 1)[0] != 34:
			fail("PVD 156: the root directory record must be 34 bytes long")

		root_len_le = u32le(166)
		root_len_be = u32be(170)
		if root_len_le != root_len_be:
			fail(f"root record data length: LE at PVD 166 ({root_len_le}) and BE at 170 ({root_len_be}) differ")
		elif root_len_le <= 0 or root_len_le % 2048 != 0:
			fail(f"root record data length at PVD 166 is {root_len_le}: it must be a positive multiple of 2048")

		root_ext_le = u32le(158)
		root_ext_be = u32be(162)
		if root_ext_le != root_ext_be:
			fail(f"root record extent: LE at PVD 158 ({root_ext_le}) and BE at 162 ({root_ext_be}) differ")

		if pvd_read(318, 22) != b"SEGA ENTERPRISES, LTD.":
			fail("PVD 318 publisher must be 'SEGA ENTERPRISES, LTD.'")

		if pvd_read(702, 7) != b"CPY.TXT":
			fail("PVD 702 copyright file id must be CPY.TXT")

		if pvd_read(739, 7) != b"ABS.TXT":
			fail("PVD 739 abstract file id must be ABS.TXT")

		if pvd_read(776, 7) != b"BIB.TXT":
			fail("PVD 776 bibliographic file id must be BIB.TXT")

		if pvd_read(813, 16) != b"1996010112000000":
			fail(f"PVD 813 creation date must be 1996010112000000 for SOURCE_DATE_EPOCH=820497600, it is '{pvd_read(813, 16).decode('ascii', errors='replace')}'")

		if pvd_read(881, 1)[0] != 1:
			fail("PVD 881 file structure version must be 1")

		# Sector 17 terminator
		term_offset = 17 * 2048
		term = image[term_offset:term_offset + 6]
		if term != b"\xff" + b"CD001":
			fail("sector 17 must be the terminator: 255 CD001")

		# The files, by our reader on every system: each the bytes of its source, the hidden one left out.
		names = ["A.BIN", "ABS.TXT", "BIB.TXT", "CPY.TXT", "DATA.DAT", "ONE.BIN", "Z_LAST.BIN"]
		got = read_tree(image, False)
		if got is None:
			fail("our reader finds no PVD")
		else:
			# A file's identifier is "NAME.EXT;1" (ECMA-119 7.5.1).
			read = {name.split(";")[0]: data for name, data in got[0].items()}
			if sorted(read) != names or got[1].keys() != {""}:
				fail(f"our reader finds the files {sorted(read)} and the folders {sorted(got[1])}; want {names} in the root")
			for f in names:
				if f in read and read[f] != (cd_dir / f).read_bytes():
					fail(f"{f} as our reader reads it differs from its source")

		# The same files by xorriso, where it is installed.
		if xorriso:
			res = subprocess.run(
				["xorriso", "-indev", str(iso_path), "-find", "/", "-type", "f"],
				capture_output=True,
				text=True
			)
			if res.returncode != 0:
				fail(f"xorriso failed: {res.stderr}")
			else:
				files = []
				for line in res.stdout.splitlines():
					line = line.strip()
					if line.startswith("'") and line.endswith("'"):
						line = line[1:-1]
					files.append(line)
				files.sort()
				want = [f"/{f}" for f in names]
				if files != want:
					fail(f"xorriso reads these files: '{' '.join(files)}'; it must read: '{' '.join(want)}' (hidden files skipped)")

			# And each file as osirrox extracts it.
			res = subprocess.run(
				["osirrox", "-indev", str(iso_path), "-extract", "/", str(extract_dir)],
				capture_output=True,
				text=True
			)
			if res.returncode != 0:
				fail(f"osirrox failed: {res.stderr}")
			else:
				for f in names:
					src = cd_dir / f
					dst = extract_dir / f
					if not dst.exists():
						fail(f"osirrox did not extract {f}")
					else:
						if src.read_bytes() != dst.read_bytes():
							fail(f"{f} extracted by osirrox differs from its source")

		# cue check
		cue_path = out_dir / "test.cue"
		res = subprocess.run(
			[satdisc_path, "cue", str(iso_path)],
			preexec_fn=SATDISC_PREEXEC,
			env=env,
			capture_output=True,
			text=True
		)
		if res.returncode != 0:
			fail(f"satdisc cue exited non-zero: {res.stdout} {res.stderr}")
		else:
			want_cue = b'FILE "test.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
			if not cue_path.exists():
				fail("test.cue was not written")
			else:
				got_cue = cue_path.read_bytes()
				if got_cue != want_cue:
					fail(f"test.cue is not make-cue's text: got [{got_cue!r}]")

		# The path tables' one entry, the root (ECMA-119 9.4): its identifier's length (1), 0, its sector, its
		# parent's number (itself, 1) and the identifier (0), padded to even; little-endian at sector 18, big-endian
		# at 19. Before #195 they began with the sector.
		want_l = bytes([1, 0]) + struct.pack("<IH", root_ext_le, 1) + b"\x00\x00"
		want_m = bytes([1, 0]) + struct.pack(">IH", root_ext_le, 1) + b"\x00\x00"
		if image[18 * 2048:18 * 2048 + 10] != want_l or image[19 * 2048:19 * 2048 + 10] != want_m:
			fail(f"the path tables at sectors 18 and 19 are {image[18 * 2048:18 * 2048 + 10].hex()} and "
				f"{image[19 * 2048:19 * 2048 + 10].hex()}; want {want_l.hex()} and {want_m.hex()}")

		# A disc folder with no ABS.TXT, BIB.TXT or CPY.TXT, which the PVD names, is refused.
		(bad_dir / "A.BIN").touch()
		res = subprocess.run(
			[satdisc_path, "iso", str(bad_dir), str(ip_bin_path), str(out_dir), "bad"],
			preexec_fn=SATDISC_PREEXEC,
			env=env,
			capture_output=True,
			text=True
		)
		if res.returncode == 0:
			fail("a disc folder without ABS.TXT must be an error (exit 1)")

	if failures:
		for f in failures:
			print(f)
		return 1

	print("ok: every file reads back identical to its source" + (", by our reader and by xorriso" if xorriso else
		" (our reader; xorriso not installed)") + "; PVD, system area and cue as specified")
	return 0


if __name__ == "__main__":
	sys.exit(main())
