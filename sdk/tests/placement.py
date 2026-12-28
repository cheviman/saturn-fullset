#!/usr/bin/env python3
"""
Name:         placement.py
Description:  Links a disc of an SDK build again with its functions in another order, and with sources of a library or
              of its own compiled with other options, for an A/B over relative placements (#880): where two functions
              that call each other fall in the SH-2's instruction cache decides a few per cent of a program's time, so
              one link of each side compares the placements as much as the code.
Version:      0.2.2
Created:      24-12-2026
Modified:     28-12-2026 (0.2.2: the list the disc's files are copied by, #1053);
              24-12-2026 (0.2.1: a disc of saturn_assets, #700);
              24-12-2026 (0.2.0: put_first, and a disc's FUNCTION_ORDER kept, #703)
Author:       Sebastian Toyos

    py sdk/tests/placement.py build/sdk samples/demo3d/demo3d_lists_master --orders 4 --out FOLDER
        [--define render.c:CONFIG_MIC3D_SPLIT_FACES_COUNT=64]

Leaves FOLDER/order<k>/<disc>.cue, the k-th disc with the functions in the order random.Random(k) shuffles them into;
order 0 is the linker's own. demo3d.py --layouts measures them.

How: the build's own commands for the disc are taken from ninja (-t commands), and run again with the disc's folder
replaced. Janus compiles each function into a section of its own, and with LTO too the sections reach ld one a function
(.text.<name>, the disc's .map has them), so ld's --section-ordering-file (binutils 2.43 and later) puts them in the
order it is given. The code is the same instructions with other addresses: what a program computes can't change, which
the caller checks (demo3d.py by the frames' lists), and its time can.

A pad before the library (demo3d_pad<N>, #871) moves everything after it by the same amount, so two of libmic3d's
functions keep falling on the same lines of the cache or on different ones. The SH-2's cache is 4 KB in 4 ways of 64
lines of 16 bytes (SH7604 hardware manual 8.1.1, p. 211): functions 1 KB apart, and more than 4 of them, take each
other's lines out.

The order the linker gives, 0, is written out too when a source is compiled with other defines, so a define that
changes no code gives every function at the build's own address at every order (the assert's strings alone move).

An order names the functions the disc has, so discs of two versions of the code get the same order where the names are
the same, and a function only one has goes after them.

A disc with a FUNCTION_ORDER (#703) keeps its functions first, in its order, in every link: only the rest is shuffled.
put_first does the same with a file the disc doesn't have, to measure one.
"""

import argparse
import fnmatch
import os
import random
import re
import shutil
import subprocess
import sys
from pathlib import Path

SECTION = re.compile(r"^ \.text\.(\S+)", re.M)
ORDERING = re.compile(r' "?-Wl,--section-ordering-file=([^"\s]+)"?')
ORDERED = re.compile(r"^\s*\*\(\.text\.(\S+)\)", re.M)


class Disc:
	"""A disc of a build: `target` is its path in the build without suffix, as samples/demo3d/demo3d."""

	def __init__(self, build, target):
		self.build = Path(build).resolve()
		self.target = target.replace("\\", "/")
		self.name = self.target.rsplit("/", 1)[-1]
		self.folder = self.build / self.target.rsplit("/", 1)[0]
		cache = (self.build / "CMakeCache.txt").read_text(encoding="utf-8")
		self.ninja = re.search(r"^CMAKE_MAKE_PROGRAM:\w+=(.*)$", cache, re.M).group(1)
		commands = self._commands(self.target + "_disc")
		elf = re.compile(r"-o \S*" + re.escape(self.name) + r"\.elf(?=\s|$)")
		at = [i for i, c in enumerate(commands) if elf.search(c.replace("\\", "/"))]
		if len(at) != 1:
			raise ValueError(f"placement: {len(at)} link commands of {self.target}")
		# The link, and what makes the disc of its ELF, which are the disc's own and go on to the end.
		self.link = self._inner(commands[at[0]])
		self.after = [self._inner(c) for c in commands[at[0] + 1:]]
		self.compiles = [c for c in commands if " -c " in c]
		self.map = (self.folder / f"{self.name}.map").read_text(encoding="utf-8", errors="replace")
		# The functions that go first in every order: a FUNCTION_ORDER's (#703), the disc's own or one put_first gives.
		self.first = []
		own = ORDERING.search(self.link)
		if own:
			self.put_first(own.group(1))

	def _commands(self, target):
		r = subprocess.run([self.ninja, "-t", "commands", target], cwd=self.build, capture_output=True, text=True)
		if r.returncode:
			raise ValueError(f"placement: ninja has no {target}: {(r.stdout + r.stderr)[-500:]}")
		return r.stdout.splitlines()

	@staticmethod
	def _inner(command):
		"""The command without the shell CMake wraps it in on Windows, which subprocess's own shell takes the place of."""
		m = re.match(r'^\S*cmd\.exe /C "(.*)"$', command)
		return m.group(1) if m else command

	def functions(self):
		"""The names of the functions with a section of their own in the disc's link, in its order."""
		linked = self.map[self.map.index("Linker script and memory map"):]
		seen = {}
		for name in SECTION.findall(linked):
			seen.setdefault(name)
		return list(seen)

	def put_first(self, path):
		"""A file of satsym order's (#703): its functions go first in every order, and only the rest is shuffled."""
		names = self.functions()
		for pattern in ORDERED.findall(Path(path).read_text(encoding="utf-8")):
			self.first += [n for n in names if fnmatch.fnmatchcase(n, pattern) and n not in self.first]
		if not self.first:
			raise ValueError(f"placement: {path} names no function of {self.name}")

	def order(self, seed):
		"""The functions' order of a seed; None for 0, the linker's own."""
		if seed == 0:
			return None
		names = sorted(self.functions())
		random.Random(seed).shuffle(names)
		return names

	def _run(self, command, what):
		r = subprocess.run(command, cwd=self.build, shell=True, capture_output=True, text=True)
		if r.returncode:
			raise ValueError(f"placement: {what} of {self.name}:\n{(r.stdout + r.stderr)[-3000:]}")

	def compile(self, source, defines, out):
		"""One of the sources the disc is made of (its own, or a library's by its file name, as render.c) compiled with
		more defines, as the build compiles it. Returns the object."""
		found = [c for c in self.compiles if re.search(r"-c \S*/" + re.escape(source) + r"$", c.replace("\\", "/"))]
		# The disc's own first: other discs' of the same name aren't in its commands, but a library's can be.
		if not found:
			raise ValueError(f"placement: {self.name} isn't made of a {source}")
		command = found[-1]
		obj = Path(out) / (source + ".o")
		command = re.sub(r"-MF \S+", lambda _: f"-MF {(Path(out) / (source + '.d')).as_posix()}", command)
		command = re.sub(r" -o \S+", lambda _: f" -o {obj.as_posix()} " + " ".join(f"-D{d}" for d in defines), command)
		self._run(self._inner(command), f"compiling {source}")
		return obj

	def relink(self, out, order=None, objects=()):
		"""The disc linked in the folder `out` with the functions in `order` (names) and `objects` before its own (one of
		main.c's name in main.c's place, a library's before the library, which then leaves its own out). Returns its .cue."""
		out = Path(out).resolve()
		out.mkdir(parents=True, exist_ok=True)
		link = self.link
		for obj in objects:
			own = re.compile(r"\S*/" + re.escape(Path(obj).name[:-len(".o")]) + r"\.obj?(?=\s)")
			link, replaced = own.subn(lambda _: Path(obj).as_posix(), link)
			if not replaced:
				link = re.sub(r"(?= -o )", lambda _: " " + Path(obj).as_posix(), link, count=1)
		extra = ""
		if self.first:
			order = [*self.first, *(n for n in order or self.functions() if n not in self.first)]
		if order is not None:
			link = ORDERING.sub("", link)
			ordering = out / "order.txt"
			# .text itself first, as the linker's own order has it: it begins with the program's entry, at the address
			# the disc's boot jumps to.
			ordering.write_text(".text :\n{\n  *(.text)\n" + "".join(f"  *(.text.{name})\n" for name in order) + "}\n",
				encoding="utf-8", newline="\n")
			extra = f" -Wl,--section-ordering-file={ordering.as_posix()}"
		link = re.sub(r" -o \S+", lambda _: f"{extra} -o {(out / (self.name + '.elf')).as_posix()}", link, count=1)
		self._run(self._moved(link, out), "linking")
		# What the disc's files are made of besides the ELF is made once, by the build.
		# asset_files is saturn_assets's (saturn_asset.cmake): the converted files the disc's packing reads.
		for made in (self.folder / f"{self.name}.default", self.folder / "asset_files"):
			if made.is_dir():
				shutil.copytree(made, out / made.name, dirs_exist_ok=True)
		# The list the copy reads (#1053) is written when the build is configured, by none of the commands run again.
		files = self.folder / f"{self.name}.files.txt"
		if files.is_file():
			shutil.copy(files, out / files.name)
		for command in self.after:
			self._run(self._moved(command, out), "making the disc")
		return out / f"{self.name}.cue"

	def _moved(self, command, out):
		"""The command with the disc's folder replaced by `out`, however its slashes are."""
		for old, new in ((self.folder.as_posix(), out.as_posix()), (str(self.folder), str(out))):
			command = command.replace(old, new)
		return command


def parse_define(text):
	source, _, define = text.partition(":")
	if not define:
		raise argparse.ArgumentTypeError(f"{text}: SOURCE:DEFINE[=VALUE]")
	return source, define


def build(disc, out, seed, defines=(), order=None):
	"""One disc: the seed's order (or `order`, given), with `defines` as (source, define) pairs. Returns its .cue."""
	out = Path(out).resolve()
	out.mkdir(parents=True, exist_ok=True)
	sources = {}
	for source, define in defines:
		sources.setdefault(source, []).append(define)
	objects = [disc.compile(source, d, out) for source, d in sources.items()]
	if order is None:
		order = disc.order(seed)
	if order is None and objects:
		# A source compiled apart is linked before its library, so the linker would put its functions elsewhere.
		order = disc.functions()
	return disc.relink(out, order, objects)


def main():
	parser = argparse.ArgumentParser(description="A disc linked again with its functions in other orders.")
	parser.add_argument("build", help="the SDK's build folder, built")
	parser.add_argument("target", help="the disc's path in it, without suffix: samples/demo3d/demo3d")
	parser.add_argument("--orders", type=int, default=4, help="how many, the linker's own the first")
	parser.add_argument("--define", type=parse_define, action="append", default=[], metavar="SOURCE:DEFINE",
		help="compile this source of the disc or of a library with this define too")
	parser.add_argument("--out", required=True)
	args = parser.parse_args()
	try:
		disc = Disc(args.build, args.target)
		for seed in range(args.orders):
			print(build(disc, os.path.join(args.out, f"order{seed}"), seed, args.define))
	except ValueError as e:
		print(e)
		return 1
	return 0


if __name__ == "__main__":
	sys.exit(main())
