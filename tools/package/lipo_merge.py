#!/usr/bin/env python3
"""
Name:         lipo_merge.py
Description:  Makes one macOS "universal" folder out of two builds of the same toolchain
              folder, one built on an arm64 Mac and one on an x86_64 Mac.
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

Usage:
    py lipo_merge.py <arm64 folder> <x86_64 folder> <out folder>
                     [--take-first <glob>]... [--lipo <path>]

Most of a toolchain folder is the same on both architectures (scripts, resources, data) and is
copied as-is; the Mach-O binaries differ only by architecture and are fused with lipo(1) into
one fat file. Files that differ but are not Mach-O (a baked-in build path, a log) can be
settled by hand with --take-first, which keeps the arm64 copy when the relative path matches
the glob. The out folder must not exist, or exist and be empty, so a half-finished run is
never silently merged into.
"""

import argparse
import fnmatch
import os
import shutil
import subprocess
import sys

# Mach-O magic numbers, from <mach-o/loader.h> and <mach-o/fat.h>. A fat file already holds
# several architectures, so fusing one with another would nest a fat inside a fat.
MH_MAGIC = 0xfeedface
MH_CIGAM = 0xcefaedfe
MH_MAGIC_64 = 0xfeedfacf
MH_CIGAM_64 = 0xcffaedfe
FAT_MAGIC = 0xcafebabe

# How many bytes we need to read to tell a thin Mach-O from a fat one.
MAGIC_SIZE = 4

# The four thin magics as raw bytes, so the answer does not depend on the host byte order.
THIN_BYTES = (
	b"\xcf\xfa\xed\xfe",  # MH_CIGAM_64
	b"\xfe\xed\xfa\xce",  # MH_MAGIC
	b"\xfe\xed\xfa\xcf",  # MH_MAGIC_64
	b"\xce\xfa\xed\xfe",  # MH_CIGAM
)
FAT_BYTES = b"\xca\xfe\xba\xbe"  # FAT_MAGIC

# Exit codes: 2 means the command line or the out folder is unusable, 1 means the walk found
# something it could not merge.
EXIT_OK = 0
EXIT_ERRORS = 1
EXIT_USAGE = 2


def macho_kind(path):
	"""Return "thin", "fat" or None for the Mach-O kind of a file, None if it is not Mach-O."""
	try:
		with open(path, "rb") as f:
			magic = f.read(MAGIC_SIZE)
	except OSError:
		return None
	if len(magic) < MAGIC_SIZE:
		return None
	if magic == FAT_BYTES:
		return "fat"
	if magic in THIN_BYTES:
		return "thin"
	return None


def _walk(root):
	"""Relative paths under root, sorted, as a dict path -> kind ("dir", "file", "symlink")."""
	entries = {}
	for dirpath, dirnames, filenames in os.walk(root, followlinks=False):
		dirnames.sort()
		filenames.sort()
		for name in dirnames:
			full = os.path.join(dirpath, name)
			# Relative paths are compared with "/" separators on every platform.
			rel = os.path.relpath(full, root).replace(os.sep, "/")
			# os.walk lists a symlink to a folder among the folders (and, with followlinks=False, doesn't enter it):
			# it is a link to make again, not a folder to create.
			entries[rel] = "symlink" if os.path.islink(full) else "dir"
		for name in filenames:
			full = os.path.join(dirpath, name)
			rel = os.path.relpath(full, root).replace(os.sep, "/")
			if os.path.islink(full):
				entries[rel] = "symlink"
			else:
				entries[rel] = "file"
	return entries


def merge(arm64, x86_64, out, lipo=("lipo",), take_first=()):
	"""Build the universal folder. Returns (counts, errors) where counts has the keys
	"identical", "merged" and "taken", and errors is the list of messages found."""
	counts = {"identical": 0, "merged": 0, "taken": 0}
	errors = []

	left = _walk(arm64)
	right = _walk(x86_64)

	# The two trees must agree on shape, otherwise the output would be a folder nobody built.
	for rel in sorted(left):
		if rel not in right:
			errors.append("only in arm64: %s" % rel)
	for rel in sorted(right):
		if rel not in left:
			errors.append("only in x86_64: %s" % rel)

	os.makedirs(out, exist_ok=True)

	for rel in sorted(left):
		if rel not in right:
			continue
		src_a = os.path.join(arm64, *rel.split("/"))
		src_x = os.path.join(x86_64, *rel.split("/"))
		dst = os.path.join(out, *rel.split("/"))
		kind = left[rel]

		if kind == "dir":
			os.makedirs(dst, exist_ok=True)
			continue

		if kind != right[rel]:
			# Same relative path, different kind: nothing sensible can be written here.
			errors.append("kind differs: %s" % rel)
			continue

		if kind == "symlink":
			target_a = os.readlink(src_a)
			target_x = os.readlink(src_x)
			if target_a != target_x:
				errors.append("symlink targets differ: %s" % rel)
				continue
			if os.path.lexists(dst):
				os.unlink(dst)
			os.symlink(target_a, dst)
			continue

		# Regular file.
		if _same_bytes(src_a, src_x):
			shutil.copy2(src_a, dst)
			counts["identical"] += 1
			continue

		kind_a = macho_kind(src_a)
		kind_x = macho_kind(src_x)
		if kind_a == "fat" or kind_x == "fat":
			errors.append("already universal: %s" % rel)
			continue
		if kind_a == "thin" and kind_x == "thin":
			# lipo wants the verb first, then the inputs, then -output and the result.
			if not _lipo_create(list(lipo) + ["-create", src_a, src_x, "-output", dst]):
				errors.append("lipo failed on %s" % rel)
				continue
			# lipo writes a fresh file with its own mode; keep the arm64 one's permissions.
			shutil.copymode(src_a, dst)
			counts["merged"] += 1
			continue
		if any(fnmatch.fnmatchcase(rel, pattern) for pattern in take_first):
			shutil.copy2(src_a, dst)
			counts["taken"] += 1
			continue
		errors.append("differs and is not Mach-O: %s" % rel)

	return counts, errors


def _same_bytes(a, b, chunk=1 << 20):
	"""Compare two files by content without loading them whole; sizes first, it is cheap."""
	if os.path.getsize(a) != os.path.getsize(b):
		return False
	with open(a, "rb") as fa, open(b, "rb") as fb:
		while True:
			la = fa.read(chunk)
			lb = fb.read(chunk)
			if la != lb:
				return False
			if not la:
				return True


def _lipo_create(cmd):
	"""Run lipo -create. Returns True on success; the failure reason goes to stderr."""
	proc = subprocess.run(cmd, capture_output=True, text=True)
	if proc.returncode == 0:
		return True
	sys.stderr.write(proc.stderr)
	return False


def main(argv):
	parser = argparse.ArgumentParser(
		description="Merge an arm64 and an x86_64 build folder into one universal folder."
	)
	parser.add_argument("arm64", help="folder built on the arm64 Mac")
	parser.add_argument("x86_64", help="folder built on the x86_64 Mac")
	parser.add_argument("out", help="destination folder, must not exist or be empty")
	parser.add_argument("--take-first", action="append", default=[], metavar="GLOB",
		help="copy the arm64 file when the relative path matches GLOB")
	parser.add_argument("--lipo", default="lipo", metavar="PATH", help="path to lipo")
	args = parser.parse_args(argv)

	if not os.path.isdir(args.arm64):
		print("not a directory: %s" % args.arm64, file=sys.stderr)
		return EXIT_USAGE
	if not os.path.isdir(args.x86_64):
		print("not a directory: %s" % args.x86_64, file=sys.stderr)
		return EXIT_USAGE
	if os.path.lexists(args.out):
		if not os.path.isdir(args.out) or os.listdir(args.out):
			print("out folder must not exist or be empty: %s" % args.out, file=sys.stderr)
			return EXIT_USAGE

	counts, errors = merge(args.arm64, args.x86_64, args.out, lipo=[args.lipo],
		take_first=args.take_first)
	for message in errors:
		print(message)
	print("lipo_merge: %d identical, %d merged with lipo, %d taken from arm64, %d errors" % (
		counts["identical"], counts["merged"], counts["taken"], len(errors)))
	return EXIT_ERRORS if errors else EXIT_OK


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
