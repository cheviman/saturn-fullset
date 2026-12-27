#!/usr/bin/env python3
"""
Name:         check_disc.py
Description:  Reads a disc back, a build's or a disc maker's (#1099), as the console does, and compares it with the folder
              it was made from: the cue's lines, the system area with its IP.BIN, the volume descriptors, the tree of
              folders, each file's bytes, and the size of each audio track. The names compared are the Joliet tree's,
              which keep the folder's own; an image without one gives the primary tree's, in capitals.
Version:      0.1.0
Created:      27-12-2026
Author:       Sebastian Toyos

    py tools/disc/check_disc.py <disc.cue> <folder> [--without NAME]...

<folder> is the disc's folder as satdisc or the kit had it: IP.BIN and the files. --without is a file of it that the disc
goes without (an optional one the player didn't have): the disc must not have it. Exit code 0 when they are the same.

From OutRunners Saturn's own check, whose author gives it here under this repository's MIT licence. It shares no code with
satdisc_iso.c, which writes the image.
"""
import argparse
import re
import struct
import sys
from pathlib import Path

SECTOR = 2048
SYSTEM_SECTORS = 16
AUDIO_SECTOR = 2352
PRIMARY, SUPPLEMENTARY, TERMINATOR = 1, 2, 255
ROOT_RECORD = 156
FOLDER_FLAG = 2
# ECMA-119's escape sequences that say a supplementary descriptor is Joliet, one for each of UCS-2's levels.
JOLIET = (b"%/@", b"%/C", b"%/E")


class Failed(Exception):
	pass


def expect(condition, what):
	if not condition:
		raise Failed(what)


def read_cue(cue):
	"""The image's path and the audio tracks' paths, from the cue's lines."""
	lines = [line.strip() for line in cue.read_text(encoding="utf-8").splitlines() if line.strip()]
	name = re.fullmatch(r'FILE "([^"]+)" BINARY', lines[0]) if lines else None
	expect(name and lines[1:3] == ["TRACK 01 MODE1/2048", "INDEX 01 00:00:00"], f"{cue.name}: its first track isn't a data image's")
	tracks = []
	for line in lines[3:]:
		file, track = re.fullmatch(r'FILE "([^"]+)" BINARY', line), re.fullmatch(r"TRACK (\d+) (\S+)", line)
		if file:
			tracks.append(cue.parent / file.group(1))
		elif track:
			expect(int(track.group(1)) == len(tracks) + 1 and track.group(2) == "AUDIO", f"{cue.name}: {line}")
	return cue.parent / name.group(1), tracks


def check_audio(tracks):
	for number, path in enumerate(tracks, 2):
		expect(path.is_file(), f"track {number}: no {path.name}")
		size = path.stat().st_size
		expect(size and size % AUDIO_SECTOR == 0, f"track {number}: {path.name} isn't whole sectors ({size} bytes)")
		print(f"track {number}: {size // AUDIO_SECTOR} sectors")


def walk(image, record, decode, folder=""):
	"""Each file under a folder's record: its path, first sector and size."""
	start, size = struct.unpack_from("<I", record, 2)[0], struct.unpack_from("<I", record, 10)[0]
	expect((start * SECTOR + size) <= len(image), f"the folder {folder or '/'} runs past the image's end")
	at = start * SECTOR
	end = at + size
	while at < end:
		length = image[at]
		if not length:    # (a record doesn't cross a sector: the rest of this one is empty)
			at = (at // SECTOR + 1) * SECTOR
			continue
		entry = image[at:at + length]
		at += length
		identifier = entry[33:33 + entry[32]]
		if identifier in (b"\0", b"\1"):    # (the folder itself and its parent)
			continue
		name = folder + decode(identifier).split(";")[0].removesuffix(".")
		if entry[25] & FOLDER_FLAG:
			yield from walk(image, entry, decode, name + "/")
		else:
			yield name, struct.unpack_from("<I", entry, 2)[0], struct.unpack_from("<I", entry, 10)[0]


def read_trees(image):
	"""The files of the primary tree and of the Joliet one (None without it)."""
	trees = {}
	for sector in range(SYSTEM_SECTORS, len(image) // SECTOR):
		volume = image[sector * SECTOR:(sector + 1) * SECTOR]
		expect(volume[1:6] == b"CD001", f"sector {sector} isn't a volume descriptor")
		if volume[0] == TERMINATOR:
			break
		if volume[0] == PRIMARY:
			trees[PRIMARY] = list(walk(image, volume[ROOT_RECORD:], lambda name: name.decode("ascii")))
		elif volume[0] == SUPPLEMENTARY and volume[88:91] in JOLIET:
			trees[SUPPLEMENTARY] = list(walk(image, volume[ROOT_RECORD:], lambda name: name.decode("utf-16-be")))
	expect(PRIMARY in trees, "the image has no primary volume descriptor")
	return trees[PRIMARY], trees.get(SUPPLEMENTARY)


def check(cue, folder, without):
	path, tracks = read_cue(cue)
	expect(path.is_file(), f"no {path.name} beside the cue")
	image = path.read_bytes()
	expect(len(image) > SYSTEM_SECTORS * SECTOR and len(image) % SECTOR == 0, f"{path.name} isn't whole sectors")
	check_audio(tracks)

	expect((folder / "IP.BIN").is_file(), f"no IP.BIN in {folder}")
	system = (folder / "IP.BIN").read_bytes()
	expect(image[:SYSTEM_SECTORS * SECTOR] == system.ljust(SYSTEM_SECTORS * SECTOR, b"\0"), "the system area isn't IP.BIN")

	primary, joliet = read_trees(image)
	if joliet is not None:
		extents = [sorted((start, size) for _, start, size in tree) for tree in (primary, joliet)]
		expect(extents[0] == extents[1], "the primary tree and the Joliet one don't hold the same files")
	spelled = str if joliet is not None else str.upper
	names = {file.relative_to(folder).as_posix(): file for file in folder.rglob("*") if file.is_file()}
	given = {spelled(name): file for name, file in names.items() if name != "IP.BIN"}
	left_out = {spelled(name) for name in without}
	different = 0
	for name, start, size in joliet if joliet is not None else primary:
		file = given.pop(name, None)
		if name in left_out:
			problem = "on the disc, which was to go without it"
		elif file is None:
			problem = "on the disc and not in the folder"
		elif start * SECTOR + size > len(image):
			problem = "runs past the image's end"
		elif image[start * SECTOR:start * SECTOR + size] != file.read_bytes():
			problem = "differs"
		else:
			continue
		print(f"{name}: {problem}")
		different += 1
	for name in sorted(set(given) - left_out):
		print(f"{name}: in the folder and not on the disc")
		different += 1
	expect(not different, f"the disc and the folder differ: {different} files")
	print(f"the disc and the folder are the same: {len(primary)} files")


def main():
	parser = argparse.ArgumentParser(description="Compares a disc with the folder it was made from")
	parser.add_argument("cue", type=Path)
	parser.add_argument("folder", type=Path)
	parser.add_argument("--without", action="append", default=[], metavar="NAME", help="a file of the folder the disc goes without")
	options = parser.parse_args()
	try:
		check(options.cue, options.folder, options.without)
	except (Failed, OSError, struct.error, IndexError, UnicodeDecodeError) as problem:
		print(problem, file=sys.stderr)
		return 1
	return 0


if __name__ == "__main__":
	sys.exit(main())
