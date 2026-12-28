#!/usr/bin/env python3
"""
Name:         pack_disc_maker.py
Description:  Writes the .zip a player downloads: a game's disc maker for each computer, its kit and the licences (#1099).
              In the zip, under a folder with its own name: README.txt, "<title>.exe", "<title> (macOS)" and
              "<title> (Linux)" for the programs given, the kit in the folder <programs>, and licences/. A kit with a file
              missing or cut, by image.txt's list, stops it, and so does one with a file the list
              doesn't name (image.txt apart), or one that has a
              file or an audio track image.txt says is the player's, so no package carries anything of a ROM. The same input gives
              the same zip byte for byte, dated by SOURCE_DATE_EPOCH, or 1980 without it. It is written beside its place
              and moved there once whole.
Version:      0.4.0
Created:      27-12-2026
Modified:     28-12-2026 (0.4.0: a file image.txt doesn't list is refused, #1132); 28-12-2026 (0.3.0: a packed file and an audio track of the player's, #1101); 28-12-2026 (0.2.0: every file of the kit checked, #1103)
Author:       Sebastian Toyos

    py tools/maker/pack_disc_maker.py --title "Tower" --kit KIT --readme README.txt --out DIST/tower-1.0.zip
        [--programs saturn] [--windows PROGRAM.exe] [--macos PROGRAM] [--linux PROGRAM]
        [--licence NAME.txt=FILE]... [--licences FOLDER]...

From OutRunners Saturn's packaging, whose author gives it here under this repository's MIT licence.
"""
import argparse
import datetime
import os
import stat
import sys
import time
import zipfile
import zlib

PROGRAM = 0o755
FILE = 0o644
# satdisc_iso.h's SATDISC_KIT_VERSION: the version whose image.txt lists the kit's files
KIT_VERSION = 2
# the kit's files that are not the player's own ROM
REQUIRED = ("image.txt", "cd/IP.BIN", "cd/A.BIN")
# 1980-01-01 00:00:00, the minimum a zip's date can carry: the date with no SOURCE_DATE_EPOCH
MINIMUM = (1980, 1, 1, 0, 0, 0)


def die(message):
	sys.stderr.write("pack_disc_maker: " + message + "\n")
	sys.exit(1)


def date():
	"""The zip's date: SOURCE_DATE_EPOCH (seconds, UTC) when it is set, else 1980-01-01 00:00:00"""
	epoch = os.environ.get("SOURCE_DATE_EPOCH")
	if epoch:
		try:
			stamp = time.gmtime(int(epoch))
		except ValueError:
			die("SOURCE_DATE_EPOCH is not a number of seconds: " + epoch)
		# a zip's date cannot go before 1980: the epoch's own seconds are kept, the date is not
		if stamp[:6] < MINIMUM:
			return MINIMUM
		return stamp
	return MINIMUM


def add(archive, source, name, mode, stamp):
	"""A file into the zip as a Unix entry with 'mode' and 'stamp', so that a program keeps its permission
	on macOS and Linux (as ports/pack_devices.py's add: create_system 3, the mode in external_attr)"""
	info = zipfile.ZipInfo(name, stamp)
	info.create_system = 3
	info.external_attr = (stat.S_IFREG | mode) << 16
	info.compress_type = zipfile.ZIP_DEFLATED
	with open(source, "rb") as data:
		archive.writestr(info, data.read(), compresslevel=9)


def need(path, what):
	"""A path that is there: one that isn't stops it, naming it"""
	if not os.path.exists(path):
		die("missing " + what + ": " + path)
	return path


def kit_files(kit):
	"""The kit's files as (path inside the kit, path on the disk), sorted: the order the entries come in"""
	found = []
	for root, folders, files in os.walk(kit):
		folders.sort()
		for file in sorted(files):
			path = os.path.join(root, file)
			found.append((os.path.relpath(path, kit).replace(os.sep, "/"), path))
	found.sort()
	return found


def kit_lines(kit):
	"""image.txt's lines, as satdisc_iso.c reads them: (the line, its key, its value, what is after the first space)"""
	with open(os.path.join(kit, "image.txt"), "rb") as text:
		lines = [line.removesuffix(b"\r") for line in text.read().split(b"\n")]
	found = []
	for line in (line for line in lines if line):
		key, _, value = line.decode("utf-8", "surrogateescape").partition(" ")
		found.append((line, key, value))
	return found


def roms(lines, files):
	"""Stops when the kit holds a file the player's own ROM gives, one that a line "player ..." of image.txt names:
	"player NAME" and "player packed/NAME" a file of cd/, "player audio/FILE NAME" a track of audio/ (satdisc_iso.h). A
	line it doesn't know stops too: skipped, it could be the one that names the file. Capitals and small letters are the
	same name."""
	inside = {name.lower(): name for name, path in files}
	for number, (line, key, value) in enumerate(lines, 1):
		known = ("satdisc-kit",) if number == 1 else ("names", "order", "player", "track", "file", "end")
		if not value or key not in known:
			die("image.txt: a line that isn't known, so what the player gives isn't either: %r" % line)
		if key != "player":
			continue
		if value.startswith("audio/"):
			held, _, track = value.partition(" ")
			if held.lower() in inside:
				die("the kit holds %s (%s), an audio track the player's own ROM gives" % (inside[held.lower()], track))
			continue
		held = "cd/" + value.removeprefix("packed/")
		if held.lower() in inside:
			die("the kit holds %s, a file the player's own ROM gives" % inside[held.lower()])


def whole(lines, files):
	"""Stops when the kit isn't whole: image.txt cut or changed (its last line sums the others), or a file it lists
	missing or with other bytes (satdisc_kit_check's rules, satdisc_iso.c)"""
	version = lines[0][2] if lines and lines[0][1] == "satdisc-kit" else ""
	if version != str(KIT_VERSION):
		die("image.txt: not a kit of this Janus, which lists its files (satdisc-kit %d): build the kit again" % KIT_VERSION)
	summed = b"".join(line + b"\n" for line, key, value in lines[:-1])
	if lines[-1][1] != "end" or lines[-1][2] != "%08x" % zlib.crc32(summed):
		die("image.txt is cut or changed")
	inside = dict(files)
	for line, key, value in lines:
		if key != "file":
			continue
		size, crc, name = (value.split(" ", 2) + ["", ""])[:3]
		if name not in inside:
			die("the kit lacks %s" % name)
		with open(inside[name], "rb") as data:
			bytes_of = data.read()
		if str(len(bytes_of)) != size or "%08x" % zlib.crc32(bytes_of) != crc:
			die("the kit's %s is cut or changed" % name)


def unlisted(lines, files):
	"""Stops when the kit holds a file that image.txt doesn't list, naming it: nothing says what it is, and it could be
	the player's own ROM under another name (#1132). image.txt is the one file the list can't hold; every other file the
	build leaves in the kit is in cd/ or audio/, and satdisc kit lists all of those, hidden ones too."""
	listed = {value.split(" ", 2)[-1] for line, key, value in lines if key == "file"}
	for name, path in files:
		if name != "image.txt" and name not in listed:
			die("the kit holds %s, which image.txt doesn't list: take it out, or build the kit again" % name)


def licences(licences, folders):
	"""The entries of the folder licences as (name inside it, path on the disk), sorted; two licences with
	one name stop it, naming it. Each --licence is NAME.txt=FILE, each --licences a folder: every file of
	it under its own name. Empty folders are left out: they give no file."""
	given = {}
	for entry in licences:
		if "=" not in entry:
			die("--licence is NAME.txt=FILE, not " + entry)
		name, path = entry.split("=", 1)
		if not name:
			die("--licence has no name: " + entry)
		if name in given:
			die("two licences with one name: " + name)
		given[name] = need(path, "--licence " + name)
	for folder in folders:
		root = need(folder, "--licences")
		for found_root, found_folders, files in os.walk(root):
			found_folders.sort()
			for file in sorted(files):
				name = os.path.relpath(os.path.join(found_root, file), root).replace(os.sep, "/")
				if name in given:
					die("two licences with one name: " + name)
				given[name] = os.path.join(found_root, file)
	return sorted(given.items())


def pack(title, kit, readme, programs, windows, macos, linux, licence_list, licence_folders, out):
	top = os.path.basename(out)
	if top.endswith(".zip"):
		top = top[:-4]
	if not top:
		die("no name in the zip's file name: " + out)
	kit = need(kit, "--kit")
	readme = need(readme, "--readme")
	for path, what in ((windows, "--windows"), (macos, "--macos"), (linux, "--linux")):
		if path:
			need(path, what)
	found = kit_files(kit)
	inside = dict((name, path) for name, path in found)
	for name in REQUIRED:
		if name not in inside:
			die("the kit has no " + name + ": " + kit)
	lines = kit_lines(kit)
	# the player's files first: a line added for one would otherwise be told as a changed image.txt
	roms(lines, found)
	whole(lines, found)
	# after whole(), which has checked that the list is the one satdisc kit wrote
	unlisted(lines, found)
	given = licences(licence_list, licence_folders)
	# the programs beside the kit's folder: the title with the system in its name on macOS and Linux
	tools = []
	if windows:
		tools.append((title + ".exe", windows))
	if macos:
		tools.append((title + " (macOS)", macos))
	if linux:
		tools.append((title + " (Linux)", linux))
	entries = [(top + "/README.txt", readme, FILE)]
	entries += [(top + "/" + name, path, PROGRAM) for name, path in tools]
	entries += [(top + "/" + programs + "/" + name, path, FILE) for name, path in found]
	entries += [(top + "/licences/" + name, path, FILE) for name, path in given]
	entries.sort()
	stamp = date()
	folder = os.path.dirname(os.path.abspath(out))
	os.makedirs(folder, exist_ok=True)
	part = out + ".part"
	try:
		with zipfile.ZipFile(part, "w") as archive:
			for name, path, mode in entries:
				add(archive, path, name, mode, stamp)
	except Exception:
		# the .part is removed when it fails: no half a package left beside the place
		if os.path.exists(part):
			os.remove(part)
		raise
	os.replace(part, out)
	print("%s: %d files, %d bytes" % (out, len(entries), os.path.getsize(out)))
	for name, path, mode in entries:
		print("   %s (%d bytes)" % (name, os.path.getsize(path)))


def main():
	parser = argparse.ArgumentParser(description="A game's disc maker for each computer, its kit and its licences")
	parser.add_argument("--title", required=True, help="the game's title: the programs' names in the zip")
	parser.add_argument("--kit", required=True, help="the kit: image.txt, cd/IP.BIN and cd/A.BIN")
	parser.add_argument("--readme", required=True, help="the package's README.txt")
	parser.add_argument("--out", required=True, help="the zip to write: its file name without .zip is the top folder")
	parser.add_argument("--programs", default="saturn", help="the folder of the kit in the zip (saturn)")
	parser.add_argument("--windows", help="the Windows program: <title>.exe in the zip")
	parser.add_argument("--macos", help="the macOS program: <title> (macOS) in the zip")
	parser.add_argument("--linux", help="the Linux program: <title> (Linux) in the zip")
	parser.add_argument("--licence", action="append", default=[], metavar="NAME.txt=FILE",
						help="a licence under the name given in the folder licences")
	parser.add_argument("--licences", action="append", default=[], metavar="FOLDER",
						help="a folder whose every file goes under its own name in the folder licences")
	arguments = parser.parse_args()
	if not (arguments.windows or arguments.macos or arguments.linux):
		die("no program: give --windows, --macos or --linux")
	if not arguments.programs:
		die("no name for the programs' folder: --programs")
	pack(arguments.title, arguments.kit, arguments.readme, arguments.programs, arguments.windows,
		 arguments.macos, arguments.linux, arguments.licence, arguments.licences, arguments.out)


if __name__ == "__main__":
	try:
		main()
	except SystemExit:
		raise
	except Exception as error:
		die(str(error))
