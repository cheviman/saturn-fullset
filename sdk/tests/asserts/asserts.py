#!/usr/bin/env python3
"""
Name:         asserts.py
Description:  The asserts test (#1149): reads sdk/tests/asserts' builds for the words of the libraries' asserts (a
              file's name, a message, an expression, taken from the libraries' sources), and with --run runs
              asserts_stop on the native emulator with --sci-out: a library's assert in a QUIET program stops it, with
              "?" for the words and a PR.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

The build with words is the control: every run finds its words, so the search that finds none in QUIET and NONE can
find them. --control runs the check of a program without words on it, which must fail.
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

JANUS = HERE.parent.parent / "janus"
# Shorter expressions ("n > 0") may be somebody else's text.
EXPRESSION_LENGTH_MIN = 16
# What the build with words must hold at least, for the search to mean something.
FOUND_MIN = 10
FRAMES = 1200

failures = []


def check(ok, name, why=""):
	print("%s: %s%s" % ("ok" if ok else "FAIL", name, "" if ok else " (%s)" % why))
	if not ok:
		failures.append(name)


def library_words():
	"""The messages and the one-line expressions of the libraries' asserts, as a binary holds them."""
	words = set()
	for path in sorted(JANUS.glob("lib*/**/*")):
		if path.suffix not in (".c", ".h", ".cpp") or "lz4" in path.parts:
			continue
		text = path.read_text(encoding="utf-8", errors="replace")
		words.update(re.findall(r'(?:&&|\|\|\s*!)\s*"([^"\\\n]{8,})"', text))
		for expression in re.findall(r"^\s*assert\((.*)\);$", text, re.M):
			if len(expression) >= EXPRESSION_LENGTH_MIN and '"' not in expression:
				words.add(expression)
	return sorted(words)


def words_in(binary):
	"""What of an assert's words a binary holds: the libraries' file names, messages and expressions."""
	files = [f.decode() for f in re.findall(rb"(lib[a-z0-9]+/[\w./-]+\.(?:c|h|cpp))\0", binary)]
	return files + [w for w in library_words() if w.encode() in binary]


def main():
	parser = argparse.ArgumentParser(description="The asserts test (#1149).")
	parser.add_argument("build", help="the build of the sdk, with the tests/asserts discs")
	parser.add_argument("--control", action="store_true", help="check the build with words as one without: must fail")
	parser.add_argument("--run", action="store_true", help="run asserts_stop on the native emulator")
	import framecheck
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	folder = Path(args.build).resolve() / "tests" / "asserts"

	sizes = {}
	for way in ("words", "quiet", "none"):
		binary = (folder / ("asserts_%s.bin" % way)).read_bytes()
		members = (folder / ("asserts_%s.map" % way)).read_text(encoding="utf-8", errors="replace")
		sizes[way] = len(binary)
		found = words_in(binary)
		if way == "words" and not args.control:
			check(len(found) >= FOUND_MIN and "libjanus.a(assert." in members,
				"control: the build with words has them (%d)" % len(found), "%d found" % len(found))
			continue
		name = "words" if args.control else way
		check(not found, "%s: no word of a library's assert" % name, "%d, as %s" % (len(found), found[:3]))
		if args.control:
			break
		# The archives the link took are that way's.
		check("asserts-%s" % way in members.replace("\\", "/"), "%s: linked from lib/asserts-%s" % (way, way),
			"not in the map")
		quiet = "(assert_quiet." in members
		check(quiet == (way == "quiet"), "%s: __assert_no_args is %slinked" % (way, "" if way == "quiet" else "not "),
			"assert_quiet %s" % quiet)
	if not args.control:
		print("sizes: words %(words)d, quiet %(quiet)d, none %(none)d bytes" % sizes)

	if args.run and not args.control:
		from sci_out import parse_sci_out

		run = framecheck.resolve_run(args)
		with tempfile.TemporaryDirectory(prefix="janus-asserts-") as base:
			out = Path(base) / "stop.sci.txt"
			code, lines, stderr = framecheck.run_emulator(run, folder / "asserts_stop.cue", FRAMES,
				Path(base) / "stop.png", extra_args=["--sci-out", out])
			if code not in (0, 1) or not out.is_file():
				print("FAIL: asserts_stop: exit %d\n%s\n%s" % (code, "\n".join(lines), stderr[-2000:]))
				return 1
			sent = parse_sci_out(out)
		text = bytes(byte for _, cpu, _, byte in sent if cpu == "master").decode("latin-1")
		check('Assertion "?" failed' in text, "asserts_stop: the quiet assert stops it", "the SCI sent %r" % text[:300])
		print(text[:600])

	if failures:
		print("asserts: %d checks failed" % len(failures))
		return 1
	print("asserts: every check passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
