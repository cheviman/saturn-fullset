#!/usr/bin/env python3
"""
Name:         sources_stamp.py
Description:  Reads a build folder's sources stamp (tools/cmake/sources_stamp.cmake, #736, #748) and checks it
              against a tree: every file the programs were built from with its SHA-256, and values such as the SDK's
              version. framecheck.py checks the native emulator's with it (#748); sdk/CMakeLists.txt checks the host
              tools' in CMake with the same rules.
Version:      0.1.0
Created:      13-12-2026
Modified:     13-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sources_stamp.py <stamp> [--root DIR] [--expect KEY=VALUE]...

Exit 0 when every file the stamp names has its hash in the tree (default: this repository) and every value expected
is the stamp's, 1 when not (what differs on stdout), 2 for a usage error.

The format, as sources_stamp.cmake writes it: one fact a line, paths from the tree's root with '/'.
    # a comment
    value <key>=<value>
    <64 hexadecimal digits of SHA-256>  <path>
"""

import argparse
import hashlib
import pathlib
import re
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent.parent
# A file line: SHA-256's 64 hexadecimal digits, two spaces and the path, as sha256sum and CMake's file(SHA256) give.
FILE_LINE = re.compile(r"^([0-9a-f]{64})  (.+)$")
VALUE_LINE = re.compile(r"^value ([^=]+)=(.*)$")
# The first few differences say which; the count says how many (sources_stamp.cmake shows as many).
SHOWN = 5


def sha256(path):
	h = hashlib.sha256()
	with open(path, "rb") as f:
		for block in iter(lambda: f.read(1 << 20), b""):
			h.update(block)
	return h.hexdigest()


def check(stamp, root=REPO, expect=None):
	"""What differs between the stamp and the tree at root, as a list of sentences: empty when the programs were
	built from this tree. expect is {key: value} the stamp's values must hold."""
	stamp, root = pathlib.Path(stamp), pathlib.Path(root)
	if not stamp.is_file():
		return ["not there (built before #736 and #748, or not by this tree's CMakeLists.txt)"]
	problems, values, files = [], {}, 0
	for line in stamp.read_text(encoding="utf-8").splitlines():
		m = FILE_LINE.match(line)
		if m:
			files += 1
			path = root / m.group(2)
			if not path.is_file():
				problems.append("%s is not in this tree" % m.group(2))
			elif sha256(path) != m.group(1):
				problems.append("%s differs" % m.group(2))
			continue
		m = VALUE_LINE.match(line)
		if m:
			values[m.group(1)] = m.group(2)
		elif line and not line.startswith("#"):
			problems.append("a line this file doesn't write: '%s'" % line)
	if files == 0:
		problems.append("no file in it")
	for key, value in (expect or {}).items():
		if key not in values:
			problems.append("no value %s in it (this tree's is %s)" % (key, value))
		elif values[key] != value:
			problems.append("%s is %s in it, %s in this tree" % (key, values[key], value))
	return problems


def describe(stamp, problems):
	"""One sentence for a stamp that differs: the first few differences and how many in all."""
	text = "; ".join(problems[:SHOWN])
	if len(problems) > SHOWN:
		text += "; and %d in all" % len(problems)
	return "%s: %s" % (stamp, text)


def main():
	ap = argparse.ArgumentParser(description="Checks a sources stamp against a tree (#736, #748).")
	ap.add_argument("stamp", help="the stamp: host_tools.sources, chevoz_headless.sources")
	ap.add_argument("--root", default=str(REPO), help="the tree (default: this repository)")
	ap.add_argument("--expect", action="append", default=[], metavar="KEY=VALUE", help="a value the stamp must hold")
	args = ap.parse_args()
	expect = {}
	for item in args.expect:
		if "=" not in item:
			print("sources_stamp: --expect %s is not KEY=VALUE" % item, file=sys.stderr)
			return 2
		key, value = item.split("=", 1)
		expect[key] = value
	problems = check(args.stamp, args.root, expect)
	if problems:
		print(describe(args.stamp, problems))
		return 1
	print("%s: every file is this tree's" % args.stamp)
	return 0


if __name__ == "__main__":
	sys.exit(main())
