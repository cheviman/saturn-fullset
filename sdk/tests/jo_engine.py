#!/usr/bin/env python3
"""
Name:         jo_engine.py
Description:  A witness of the toolchain and of the native emulator: Jo Engine's samples, its sources unchanged,
              compiled and linked with our sh2eb-elf GCC, each made a disc, and its frames on the native held
              against Jo Engine's own Mednafen references.
Version:      0.1.1
Created:      05-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot; the window and the sound's
              shifts after it, #832),
              05-12-2026
Author:       Sebastian Toyos

Jo Engine (https://github.com/johannes-fetz/joengine, MIT) runs no Sega library: its own startup, linker script,
68k sound driver and CD file system, and only libgcc, libc and libstdc++ from the toolchain (#81). So it asks of
us what a program of no SDK asks: a compiler, a linker, a disc and a machine.

Its makefile is never run. What it would compile, and with which flags, is read from it by a reader of the part of
GNU make it uses (conditionals, assignments, include and a few functions), so the lists are never copied by hand and
a sample's makefile says what it says. The makefile is read as on Windows (OS=Windows_NT), whatever the system: that
branch takes the headers and libraries of the compiler, where the others take Jo Engine's own newlib from
Compiler/WINDOWS/sh-elf, and so the three platforms compile the same program. The commands of its rules are then
done here: the compiles, the link, objcopy to cd/0.bin, the image and the audio tracks. The tracks' WAVs go to satdisc without their headers (cdda_samples).

Jo Engine's boot area (Compiler/COMMON/IP.BIN and ip.S) is not read: its discs carry the IP.BIN Janus builds, with
the sample's title, version, date and peripherals (saturn_make_ip.cmake, as saturn_add_disc runs it). The image is
satdisc's, in 2048-byte sectors with full ISO 9660 names, as Jo's mkisofs is asked for them; the files' order is
satdisc's, not cd.sort's, which only places them for the drive's seeks.

--run holds the native's frames against tests/golden/samples/<sample>/frame_NNNNN.png, Mednafen 1.29's recordings,
and its sound against audio.json. The two boot the BIOS in a different number of frames, so each reference is looked
for in a window of the native's frames around its number, frame by frame until one is the same dot for dot; what is
reported is the nearest and how far from the reference's number it is. The sound is judged as Jo Engine judges it,
in 100 ms blocks of loudness, at the shift where fewest differ.
A recording is 704x480; a picture of half its width or height or less was doubled on that axis, and sits centred.
Pixels are compared in 5 bits a channel, as the SDK's other frame checks do (framecheck.py): the two emulators
widen RGB555 to 8 bits differently. "same" is at most SAME_PERCENT of the pixels apart, Jo's own tolerance
(tests/config.json, image_max_pixels_percent).

    py sdk/tests/jo_engine.py <installed Janus> <joengine> <work folder> [--only <sample>[,<sample>...]] [-j N]
                              [--run [--control]] [--window <before>,<after>] [--emulator ...] [--bios ...] [--bios-dir ...]

<installed Janus> is the toolchain folder Janus was installed into (as examples.py takes it). <joengine> is a
checkout, which this never writes. <work folder> gets a folder per sample (objects, game.elf, game.map, the disc,
build.log, shots/) and jo_engine.md, the table. CMAKE in the environment picks the cmake that fills the IP.BIN.
Exit 0: every sample asked for built (and, with --run, every one with references matched them all).
"""

import argparse
import array
import base64
import concurrent.futures
import fnmatch
import hashlib
import importlib.util
import json
import math
import os
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

import framecheck

MAKEFILE_NAME = "makefile"
SAMPLES_DIR = "Samples"
GOLDEN_DIR = "tests/golden/samples"
BUDGETS = "tests/golden/budgets.json"
# The IP.BIN's fields saturn_add_disc fills by default (sdk/cmake/saturn.cmake). Jo Engine's own start code sets
# its stacks again; the program is linked at 06004000H (Compiler/COMMON/jo.linker), where the IP.BIN loads it.
IP_PRODUCT_ID = "JANUS"
IP_AREAS = "JTUBKAEL"
IP_MASTER_STACK_ADDR = "0x06004000"
IP_SLAVE_STACK_ADDR = "0x06001E00"
IP_FIRST_READ_ADDR = "0x06004000"
IP_FIRST_READ_SIZE = "0"
# Jo Engine's tolerance (tests/config.json, image_max_pixels_percent).
SAME_PERCENT = 0.05
# The window of the native's frames searched around a reference's number. Jo's harness allows 30 frames of shift
# between two of its own runs (tests/config.json, max_shift_frames); after is wider, for the boot: the native reaches
# an SDK disc's program near frame 855 with the console's drive (docs/decisions.md), Jo's README puts Mednafen's at
# about 700. Measured 16-12-2026 (#832): demo - 3D's and demo - 3D water's nearest frames, -19 and +0 with the ODE
# (near 664), were the same pictures at +148 and +167 with the console's drive.
WINDOW_BEFORE = 30
WINDOW_AFTER = 210
CHANNEL_SHIFT = 3
# The sound, as Jo Engine measures and judges it (tests/harness/media.py; tests/config.json, audio_db and
# audio_max_blocks_percent; audio.json's block_ms).
AUDIO_BLOCK_MS = 100
AUDIO_STRIDE = 4
AUDIO_SILENCE_DB = -90.0
AUDIO_FLOOR_DB = -50.0
AUDIO_DB = 3.0
AUDIO_MAX_BLOCKS_PERCENT = 5.0
# The shifts tried, in blocks either way: the boot's difference and Jo's max_shift_frames (WINDOW_AFTER, 3.5 s).
AUDIO_SHIFT_BLOCKS = 35
FRAMES_PER_SECOND = 60
# A CD audio sector's samples (the Red Book's: sdk/README.md, #177): PCM (a WAV's format 1), 2 channels,
# 44,100 Hz, 16 bits. The format Jo Engine's makefile asks of its WAVs too.
CDDA_FORMAT = (1, 2, 44100, 16)
ASSIGNMENT = re.compile(r"^([A-Za-z0-9_.\-]+)\s*(::=|:=|\?=|\+=|=)\s*(.*)$", re.S)
DIRECTIVE = re.compile(r"^(ifeq|ifneq|ifdef|ifndef|else|endif)(?:\s+(.*))?$", re.S)
INCLUDE = re.compile(r"^(-?include)\s+(.*)$", re.S)


class MakeError(Exception):
	pass


def split_args(text, count=0):
	"""The comma-separated arguments of a make function: commas inside parentheses or braces don't count. count
	arguments at most (0: any), the last one keeping its commas."""
	args, depth, start = [], 0, 0
	for i, c in enumerate(text):
		if c in "({":
			depth += 1
		elif c in ")}":
			depth -= 1
		elif c == "," and depth == 0 and (count == 0 or len(args) < count - 1):
			args.append(text[start:i])
			start = i + 1
	args.append(text[start:])
	return args


def closing(text, at):
	"""The index of the parenthesis or brace that closes the one at text[at]."""
	pair = {"(": ")", "{": "}"}[text[at]]
	depth = 0
	for i in range(at, len(text)):
		if text[i] == text[at]:
			depth += 1
		elif text[i] == pair:
			depth -= 1
			if depth == 0:
				return i
	raise MakeError("unbalanced: " + text)


def outside_references(text):
	"""A line without its $(...) and ${...}, where a colon belongs to a reference, not to a rule."""
	out, i = [], 0
	while i < len(text):
		if text[i] == "$" and i + 1 < len(text) and text[i + 1] in "({":
			i = closing(text, i + 1) + 1
		else:
			out.append(text[i])
			i += 1
	return "".join(out)


def pattern_match(word, patterns):
	return any(fnmatch.fnmatchcase(word, p.replace("%", "*")) for p in patterns)


class Make:
	"""The part of GNU make that Jo Engine's makefiles use: their variables after reading them. Rules and their
	recipes are skipped. Anything else it doesn't know is an error, so a new construct is seen, not guessed."""

	def __init__(self, folder, variables):
		self.folder = Path(folder)
		self.vars = {name: ("simple", value) for name, value in variables.items()}

	def value(self, name):
		flavor, raw = self.vars.get(name, ("simple", ""))
		return self.expand(raw) if flavor == "recursive" else raw

	def set(self, name, value):
		self.vars[name] = ("simple", value)

	def expand(self, text):
		out, i = [], 0
		while i < len(text):
			c = text[i]
			if c != "$" or i + 1 >= len(text):
				out.append(c)
				i += 1
			elif text[i + 1] == "$":
				out.append("$")
				i += 2
			elif text[i + 1] in "({":
				end = closing(text, i + 1)
				out.append(self.reference(text[i + 2:end]))
				i = end + 1
			else:
				out.append(self.value(text[i + 1]))
				i += 2
		return "".join(out)

	def reference(self, inner):
		m = re.match(r"^([a-z\-]+)[ \t](.*)$", inner, re.S)
		if m:
			return self.function(m.group(1), m.group(2).lstrip(" \t"))
		m = re.match(r"^([^:$]+):([^=]*)=(.*)$", inner, re.S)
		if m:   # $(NAME:.c=.o)
			old, new = m.group(2), m.group(3)
			return " ".join(w[:len(w) - len(old)] + new if w.endswith(old) else w for w in self.value(m.group(1)).split())
		return self.value(self.expand(inner).strip())

	def function(self, name, text):
		if name == "if":
			args = split_args(text, 3)
			if self.expand(args[0].strip()):
				return self.expand(args[1])
			return self.expand(args[2]) if len(args) > 2 else ""
		if name == "error":
			raise MakeError(self.expand(text))
		if name in ("filter", "filter-out"):
			args = split_args(text, 2)
			patterns = self.expand(args[0]).split()
			keep = name == "filter"
			return " ".join(w for w in self.expand(args[1]).split() if pattern_match(w, patterns) == keep)
		if name == "strip":
			return " ".join(self.expand(text).split())
		if name == "subst":
			args = [self.expand(a) for a in split_args(text, 3)]
			return args[2].replace(args[0], args[1])
		if name == "patsubst":
			pat, repl, words = (self.expand(a) for a in split_args(text, 3))
			head, _, tail = pat.strip().partition("%")
			result = []
			for w in words.split():
				if w.startswith(head) and w.endswith(tail) and len(w) >= len(head) + len(tail):
					w = repl.strip().replace("%", w[len(head):len(w) - len(tail)], 1)
				result.append(w)
			return " ".join(result)
		if name == "wildcard":
			found = []
			for pattern in self.expand(text).split():
				found += sorted(p.relative_to(self.folder).as_posix() for p in self.folder.glob(pattern)) \
					if not os.path.isabs(pattern) else ([pattern] if os.path.exists(pattern) else [])
			return " ".join(found)
		if name == "file":
			# The makefile's record of the last build's options (jo_options.txt): nothing is read or written.
			return ""
		raise MakeError("make function not read: $(%s %s)" % (name, text))

	def condition(self, kind, text):
		if kind in ("ifdef", "ifndef"):
			defined = bool(self.vars.get(self.expand(text).strip(), ("", ""))[1])
			return defined == (kind == "ifdef")
		text = text.strip()
		if text.startswith("("):
			args = split_args(text[1:closing(text, 0)], 2)
			if len(args) != 2:
				raise MakeError("not read: %s %s" % (kind, text))
			left, right = args[0].rstrip(), args[1].lstrip()
		else:
			m = re.match(r"""^(["'])(.*?)\1\s+(["'])(.*?)\3$""", text)
			if not m:
				raise MakeError("not read: %s %s" % (kind, text))
			left, right = m.group(2), m.group(4)
		return (self.expand(left) == self.expand(right)) == (kind == "ifeq")

	def read(self, path):
		lines, pending = [], None
		for line in Path(path).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n").split("\n"):
			if pending is not None:
				line = pending.rstrip() + " " + line.lstrip()
				pending = None
			if line.endswith("\\"):
				pending = line[:-1]
				continue
			lines.append(line)
		# The open conditionals: [the lines above them run, a branch already ran, this branch runs].
		stack, recipe = [], False
		for line in lines:
			running = not stack or stack[-1][2]
			if recipe and line.startswith("\t"):
				continue
			text = re.sub(r"(?<!\\)#.*$", "", line).lstrip()
			if not text.strip():
				continue
			d = DIRECTIVE.match(text.rstrip())
			if d:
				word, rest = d.group(1), (d.group(2) or "").strip()
				if word == "endif":
					stack.pop()
				elif word == "else":
					frame = stack[-1]
					if frame[1] or not frame[0]:
						frame[2] = False
					elif rest:
						inner = DIRECTIVE.match(rest)
						frame[1] = frame[2] = self.condition(inner.group(1), inner.group(2) or "")
					else:
						frame[1] = frame[2] = True
				else:
					result = running and self.condition(word, rest)
					stack.append([running, result, result])
				continue
			if not running:
				continue
			recipe = False   # a conditional doesn't end a recipe, any other line without a tab does
			m = INCLUDE.match(text.rstrip())
			if m:
				for name in self.expand(m.group(2)).split():
					included = self.folder / name
					if included.is_file() or m.group(1) == "include":
						self.read(included)
				continue
			m = ASSIGNMENT.match(text)
			if m:
				self.assign(m.group(1), m.group(2), m.group(3))
				continue
			if ":" in outside_references(text):   # a rule: its recipe's lines start with a tab
				recipe = True
				continue
			if text.startswith("$"):
				if self.expand(text).strip():
					raise MakeError("not read: " + text)
				continue
			raise MakeError("not read: " + text)
		if stack:
			raise MakeError("%s: a conditional left open" % path)

	def assign(self, name, op, value):
		if op == "?=":
			if name not in self.vars:
				self.vars[name] = ("recursive", value)
		elif op == "=":
			self.vars[name] = ("recursive", value)
		elif op in (":=", "::="):
			self.vars[name] = ("simple", self.expand(value))
		else:
			if name not in self.vars:
				self.vars[name] = ("recursive", value)
				return
			flavor, old = self.vars[name]
			add = self.expand(value) if flavor == "simple" else value
			self.vars[name] = (flavor, old + " " + add if old else add)


def slug(sample):
	"""The folder of the golden references: "demo - 3D" is demo_3d."""
	return re.sub(r"[^a-z0-9]+", "_", sample.lower()).strip("_")


class Tools:
	def __init__(self, prefix):
		self.prefix = Path(prefix).resolve()
		exe = ".exe" if os.name == "nt" else ""
		bin_dir = self.prefix / "bin"
		self.gcc = bin_dir / ("sh2eb-elf-gcc" + exe)
		self.asm = bin_dir / ("sh2eb-elf-as" + exe)
		self.objcopy = bin_dir / ("sh2eb-elf-objcopy" + exe)
		self.satdisc = bin_dir / ("satdisc" + exe)
		self.cmake = os.environ.get("CMAKE", "cmake")
		self.make_ip = self.prefix / "share" / "janus" / "cmake" / "saturn_make_ip.cmake"
		self.ip_dir = self.prefix / "share" / "janus" / "ip"
		self.stage_lib = self.prefix / "sh2eb-elf" / "lib"
		for needed in (self.gcc, self.asm, self.objcopy, self.satdisc, self.make_ip, self.ip_dir / "ip.sx",
				self.stage_lib / "ip.specs"):
			if not needed.is_file():
				raise FileNotFoundError("not found: %s (is Janus installed in %s?)" % (needed, self.prefix))


def words(make, name):
	return shlex.split(make.value(name))


def step(log, command, cwd):
	"""Runs one command, its line and output into the log; raises with the first error line."""
	command = [str(c) for c in command]
	log.write("$ " + " ".join(command) + "\n")
	r = subprocess.run(command, cwd=str(cwd), capture_output=True, text=True, errors="replace")
	log.write(r.stdout + r.stderr)
	if r.returncode:
		lines = (r.stdout + r.stderr).splitlines()
		first = next((l for l in lines if re.search(r"error|undefined reference|cannot find|will not fit|overlap", l, re.I)),
			lines[-1] if lines else "exit %d" % r.returncode)
		raise MakeError(first.strip()[:200])


def cdda_samples(wav):
	"""The samples of a WAV that a CD's audio sectors can hold, which is what satdisc track takes (#177: the data
	without the RIFF header). Jo's cue maker leaves the WAV as it is and says FILE ... WAVE, which the emulator
	reads past the header; the same samples reach the disc this way."""
	data = Path(wav).read_bytes()
	if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
		raise MakeError("not a WAV: %s" % Path(wav).name)
	form, at = None, 12
	while at + 8 <= len(data):
		kind, size = data[at:at + 4], int.from_bytes(data[at + 4:at + 8], "little")
		body = data[at + 8:at + 8 + size]
		if kind == b"fmt " and len(body) >= 16:
			fields = [int.from_bytes(body[a:b], "little") for a, b in ((0, 2), (2, 4), (4, 8), (14, 16))]
			form = tuple(fields)
		elif kind == b"data":
			if form != CDDA_FORMAT:
				raise MakeError("%s is not CD audio (PCM, 2 channels, 44100 Hz, 16 bits): %s" % (Path(wav).name, form))
			if len(body) != size:
				raise MakeError("%s is cut short" % Path(wav).name)
			return body
		# A chunk of odd size is followed by a byte of padding (RIFF).
		at += 8 + size + (size & 1)
	raise MakeError("no audio data: %s" % Path(wav).name)


def build(tools, engine, sample, out):
	"""One sample down to game.cue in out/; returns (bytes of game.raw, count of warnings)."""
	folder = engine / SAMPLES_DIR / sample
	if out.exists():
		shutil.rmtree(out)
	(out / "obj").mkdir(parents=True)
	with open(out / "build.log", "w", encoding="utf-8") as log:
		make = Make(folder, {"OS": "Windows_NT"})
		make.read(folder / MAKEFILE_NAME)
		make.set("MPFILE", (out / "game.map").as_posix())
		cc = tools.gcc
		objects = []
		sources = [(s[:-2] + ".S", ["-m2", "-c"]) for s in words(make, "SYSOBJS")]
		for source in words(make, "SRCS"):
			if source.endswith(".c"):
				flags = words(make, "DFLAGS") + words(make, "CCFLAGS") + words(make, "_CCFLAGS")
			elif source.endswith(".cpp"):
				flags = words(make, "DFLAGS") + words(make, "CXXFLAGS") + words(make, "_CXXFLAGS")
			else:
				raise MakeError("a source of no rule: " + source)
			sources.append((source, flags))
		for number, (source, flags) in enumerate(sources):
			obj = out / "obj" / ("%02d_%s.o" % (number, Path(source).stem))
			step(log, [cc, source] + flags + ["-o", obj.as_posix()], folder)
			objects.append(obj.as_posix())
		elf = out / "game.elf"
		step(log, [cc] + words(make, "LDFLAGS") + objects + words(make, "LIBS") + ["-o", elf.as_posix()], folder)
		step(log, [tools.objcopy, "-O", "binary", elf, out / "game.raw"], folder)
		size = (out / "game.raw").stat().st_size

		cd = out / "cd"
		shutil.copytree(folder / "cd", cd)
		shutil.copyfile(out / "game.raw", cd / "0.bin")

		step(log, [tools.cmake, "-DIP_SX_IN=" + (tools.ip_dir / "ip.sx").as_posix(),
			"-DIP_SX_OUT=" + (out / "ip.sx").as_posix(), "-DFIRST_READ_BINARY=" + (out / "game.raw").as_posix(),
			"-DIP_PRODUCT_ID=" + IP_PRODUCT_ID, "-DIP_VERSION=" + make.value("JO_GAME_VERSION").strip(),
			"-DIP_RELEASE_DATE=" + make.value("JO_GAME_RELEASE_DATE").strip(), "-DIP_AREAS=" + IP_AREAS,
			"-DIP_PERIPHERALS=" + make.value("JO_GAME_PERIPHERALS").strip(),
			"-DIP_TITLE=" + make.value("JO_GAME_TITLE").strip(),
			"-DIP_MASTER_STACK_ADDR=" + IP_MASTER_STACK_ADDR, "-DIP_SLAVE_STACK_ADDR=" + IP_SLAVE_STACK_ADDR,
			"-DIP_1ST_READ_ADDR=" + IP_FIRST_READ_ADDR, "-DIP_1ST_READ_SIZE=" + IP_FIRST_READ_SIZE,
			"-P", tools.make_ip], out)
		step(log, [tools.asm, "--fatal-warnings", "-I" + tools.ip_dir.as_posix(), "-o", out / "ip.o", out / "ip.sx"], out)
		step(log, [cc, "-nostdlib", "-m2", "-mb", "-nostartfiles", "-B" + tools.stage_lib.as_posix(), "-specs=ip.specs",
			"-Wl,-Map," + (out / "IP.BIN.map").as_posix(), out / "ip.o", "-o", out / "IP.BIN"], out)

		step(log, [tools.satdisc, "iso", "--full-names", cd, out / "IP.BIN", out, "game"], out)
		audio = out / "game.audio"
		audio.mkdir()
		# The tracks: the audio files of JO_CD_AUDIO_DIR in alphabetical order, the case ignored (the makefile).
		track_dir = folder / make.value("JO_CD_AUDIO_DIR").strip()
		tracks = sorted((p for p in track_dir.iterdir() if p.suffix.lower() in (".wav", ".mp3")),
			key=lambda p: p.name.lower())
		for number, track in enumerate(tracks, 1):
			if track.suffix.lower() != ".wav":
				raise MakeError("%s: a CD can't hold an MP3" % track.name)
			samples = out / ("track%02d.raw" % number)
			samples.write_bytes(cdda_samples(track))
			step(log, [tools.satdisc, "track", samples, audio / ("%02d.bin" % number)], out)
		step(log, [tools.satdisc, "cue", audio, out / "game.iso"], out)
	warnings = len(re.findall(r"\bwarning:", (out / "build.log").read_text(encoding="utf-8")))
	return size, warnings


# ============================================================================
#   THE NATIVE'S FRAMES AGAINST JO ENGINE'S REFERENCES
# ============================================================================
def mcp_client():
	"""The MCP client the emulator's own test drives chevoz_headless with (emu/tests/debug/mcp.py)."""
	path = Path(__file__).resolve().parents[2] / "emu" / "tests" / "debug" / "mcp.py"
	spec = importlib.util.spec_from_file_location("emu_mcp_test", path)
	module = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(module)
	return module


def five_bits(rgba):
	"""RGBA bytes to RGB, each channel in 5 bits."""
	table = bytes(v >> CHANNEL_SHIFT for v in range(256))
	rgb = bytearray(len(rgba) // 4 * 3)
	for channel in range(3):
		rgb[channel::3] = rgba[channel::4].translate(table)
	return bytes(rgb)


class Reference:
	def __init__(self, path):
		self.w, self.h, rgba = framecheck.read_rgba(str(path))
		self.rgb = five_bits(rgba)
		self.cache = {}

	def region(self, w, h):
		"""The reference as a picture of w x h would be recorded: doubled on the axes it is small on, centred."""
		if (w, h) not in self.cache:
			sx = 2 if w * 2 <= self.w else 1
			sy = 2 if h * 2 <= self.h else 1
			if w * sx > self.w or h * sy > self.h:
				self.cache[(w, h)] = None
			else:
				left = (self.w // sx - w) // 2
				top = (self.h // sy - h) // 2
				rows = []
				for y in range(h):
					at = ((top + y) * sy * self.w + left * sx) * 3
					row = self.rgb[at:at + w * sx * 3]
					rows.append(row if sx == 1 else bytes(b for p in range(0, len(row), 6) for b in row[p:p + 3]))
				self.cache[(w, h)] = rows
		return self.cache[(w, h)]

	def apart(self, w, h, rgb):
		"""The percent of a picture's pixels that differ from the reference's; 100 when the sizes can't match."""
		rows = self.region(w, h)
		if rows is None:
			return 100.0
		count = 0
		for y in range(h):
			mine = rgb[y * w * 3:(y + 1) * w * 3]
			if mine != rows[y]:
				count += sum(mine[p:p + 3] != rows[y][p:p + 3] for p in range(0, w * 3, 3))
		return 100.0 * count / (w * h)


def run_sample(mcp, run, out, golden, before, after):
	"""The sample's disc on the native; per reference, a dict of what was found in its window."""
	shots = out / "shots"
	if shots.exists():
		shutil.rmtree(shots)
	shots.mkdir()
	references = sorted(golden.glob("frame_*.png"), key=lambda p: int(p.stem.split("_")[1]))
	client = mcp.Client(str(run.path), str(out / "mcp.log"))
	results = []
	try:
		client.request("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
			"clientInfo": {"name": "jo_engine.py", "version": "0.1.0"}})
		client.send_line('{"jsonrpc": "2.0", "method": "notifications/initialized"}')
		client.tool("load", {"disc": str(out / "game.cue"), "bios": run.bios})
		frame = 0
		for path in references:
			number = int(path.stem.split("_")[1])
			reference = Reference(path)
			start = max(number - before, frame, 1)
			if start > frame:
				client.tool("run", {"frames": start - frame})
				frame = start
			seen, best = {}, None
			# Frame by frame until one is the reference dot for dot, or the window ends: the nearest is kept.
			while True:
				png = base64.b64decode(client.tool("screenshot")["content"][0]["data"])
				key = hashlib.sha256(png).digest()
				if key not in seen:
					shot = shots / "probe.png"
					shot.write_bytes(png)
					w, h, rgba = framecheck.read_rgba(str(shot))
					seen[key] = (reference.apart(w, h, five_bits(rgba)), "%dx%d" % (w, h))
				percent, size = seen[key]
				shift = frame - number
				if best is None or (percent, abs(shift)) < (best[0], abs(best[1])):
					best = (percent, shift, size, png)
				if percent == 0.0 or frame >= number + after:
					break
				client.tool("step")
				frame += 1
			(shots / ("best_%05d.png" % number)).write_bytes(best[3])
			results.append({"frame": number, "percent": best[0], "shift": best[1], "size": best[2],
				"pictures": len(seen), "same": best[0] <= SAME_PERCENT})
		fault = client.data("status").get("fault")
	finally:
		client.close()
		probe = shots / "probe.png"
		if probe.exists():
			probe.unlink()
	return results, fault


def envelope(wav):
	"""The loudness of the native's --audio (32-bit float stereo, headless.cpp) in blocks of AUDIO_BLOCK_MS, in dB,
	measured as Jo Engine measures its own (tests/harness/media.py, audio_envelope): the first channel, one sample in
	AUDIO_STRIDE, silence AUDIO_SILENCE_DB."""
	data = Path(wav).read_bytes()
	if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
		raise MakeError("not a WAV: %s" % wav)
	at, channels, rate, bits = 12, 0, 0, 0
	while at + 8 <= len(data):
		kind, length = data[at:at + 4], int.from_bytes(data[at + 4:at + 8], "little")
		if kind == b"fmt ":
			channels = int.from_bytes(data[at + 10:at + 12], "little")
			rate = int.from_bytes(data[at + 12:at + 16], "little")
			bits = int.from_bytes(data[at + 22:at + 24], "little")
		elif kind == b"data":
			if bits != 32 or not channels:
				raise MakeError("not the native's 32-bit float WAV: %s" % wav)
			body = data[at + 8:at + 8 + length]
			samples = array.array("f", body[:len(body) // (4 * channels) * 4 * channels])
			if sys.byteorder == "big":
				samples.byteswap()
			left = samples[::channels]
			block = max(1, rate * AUDIO_BLOCK_MS // 1000)
			out = []
			for p in range(0, len(left) - block + 1, block):
				chunk = left[p:p + block:AUDIO_STRIDE]
				power = sum(s * s for s in chunk) / len(chunk)
				out.append(max(AUDIO_SILENCE_DB, 10 * math.log10(power)) if power > 0 else AUDIO_SILENCE_DB)
			return out
		at += 8 + length + (length & 1)
	raise MakeError("no audio data: %s" % wav)


def blocks_apart(golden, mine):
	"""(blocks that differ, blocks with sound, the dB differences of those): Jo's compare_envelopes, without its
	count of the blocks one of the two lacks, since the native's run is cut where the reference ends."""
	bad, heard = 0, []
	for a, b in zip(golden, mine):
		if a < AUDIO_FLOOR_DB and b < AUDIO_FLOOR_DB:
			continue
		difference = max(b, AUDIO_FLOOR_DB) - max(a, AUDIO_FLOOR_DB)
		heard.append(difference)
		bad += abs(difference) > AUDIO_DB
	return bad, len(heard), heard


def compare_audio(run, out, golden):
	"""The native's sound against audio.json, at the shift in whole blocks where fewest differ."""
	reference = json.loads((golden / "audio.json").read_text(encoding="utf-8"))
	theirs = reference["envelope"]
	frames = (len(theirs) + AUDIO_SHIFT_BLOCKS) * AUDIO_BLOCK_MS * FRAMES_PER_SECOND // 1000 + 1
	wav = out / "audio.wav"
	if wav.exists():
		wav.unlink()
	code, lines, err = framecheck.run_emulator(run, out / "game.cue", frames, out / "shots" / "audio_end.png",
		extra_args=["--audio", wav])
	if code != 0:
		raise MakeError("the audio run ended with %d: %s" % (code, " ".join(lines[-2:] + err.splitlines()[-2:])))
	mine = envelope(wav)
	best = None
	for shift in range(-AUDIO_SHIFT_BLOCKS, AUDIO_SHIFT_BLOCKS + 1):
		a, b = (theirs[-shift:], mine) if shift < 0 else (theirs, mine[shift:])
		bad, heard, differences = blocks_apart(a, b)
		score = (bad / heard if heard else 0.0, abs(shift))
		if best is None or score < best[0]:
			best = (score, shift, bad, heard, differences)
	_, shift, bad, heard, differences = best
	ok = bad <= max(1, int(heard * AUDIO_MAX_BLOCKS_PERCENT / 100.0))
	if not heard:
		return True, "silent both"
	median = sorted(differences)[len(differences) // 2]
	return ok, "%s: %d of %d blocks apart at %+d ms, median %+.1f dB" % ("same" if ok else "apart", bad, heard,
		shift * AUDIO_BLOCK_MS, median)


def describe(r):
	if r["same"]:
		return "%05d same at %+d%s" % (r["frame"], r["shift"], " (%.2f%%)" % r["percent"] if r["percent"] else "")
	return "%05d %.2f%% apart at %+d (%s)" % (r["frame"], r["percent"], r["shift"], r["size"])


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[2])
	parser.add_argument("prefix", help="the toolchain folder Janus is installed in")
	parser.add_argument("joengine", help="a Jo Engine checkout")
	parser.add_argument("work", help="the work folder")
	parser.add_argument("--only", help="sample folders, comma separated (default: all of Samples/)")
	parser.add_argument("-j", "--jobs", type=int, default=4, help="samples at once")
	parser.add_argument("--run", action="store_true", help="run each disc on the native against its references")
	parser.add_argument("--window", default="%d,%d" % (WINDOW_BEFORE, WINDOW_AFTER),
		help="frames searched before and after a reference's number")
	parser.add_argument("--control", action="store_true", help="with --run: hold each sample's frames against another "
		"sample's references, which must come out apart")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	engine = Path(args.joengine).resolve()
	work = Path(args.work).resolve()
	work.mkdir(parents=True, exist_ok=True)
	try:
		tools = Tools(args.prefix)
		run = framecheck.resolve_run(args) if args.run else None
	except (FileNotFoundError, ValueError) as e:
		print("FAIL", e)
		return 2
	if run and run.kind != "native":
		print("FAIL --run reads frames through the native's --mcp")
		return 2
	before, after = (int(v) for v in args.window.split(","))
	samples = sorted(p.parent.name for p in (engine / SAMPLES_DIR).glob("*/" + MAKEFILE_NAME))
	if args.only:
		asked = [s for s in args.only.split(",") if s]
		unknown = [s for s in asked if s not in samples]
		if unknown:
			print("FAIL no such sample: " + ", ".join(unknown))
			return 2
		samples = asked
	if not samples:
		print("FAIL no samples in %s" % (engine / SAMPLES_DIR))
		return 2

	# The control of --run: every sample's disc is held against the references of the next sample that has them (round
	# the list), so a comparison that finds the picture there too proves nothing. Not the sound: nearly every
	# reference is the BIOS's boot sound and silence after it, the same under any sample.
	referenced = sorted(p.name for p in (engine / GOLDEN_DIR).iterdir() if any(p.glob("frame_*.png")))
	def references_of(sample):
		name = slug(sample)
		if args.control and name in referenced:
			name = referenced[(referenced.index(name) + 1) % len(referenced)]
		return engine / GOLDEN_DIR / name

	# Jo Engine's own sizes of each program, built by its GCC: shown beside ours, never judged.
	budgets = engine / BUDGETS
	sizes = json.loads(budgets.read_text(encoding="utf-8")).get("sizes", {}) if budgets.is_file() else {}

	def one(sample):
		out = work / slug(sample)
		row = {"sample": sample, "build": "", "frames": "", "audio": "", "ok": False}
		try:
			size, warnings = build(tools, engine, sample, out)
			theirs = sizes.get(sample + " [default]", {}).get("bin")
			against = " (Jo's %d, %+.1f%%)" % (theirs, 100.0 * (size - theirs) / theirs) if theirs else ""
			row["build"] = "built, %d bytes%s, %d warnings" % (size, against, warnings)
			row["ok"] = True
		except (MakeError, OSError) as e:
			row["build"] = "FAILED: %s" % str(e).replace(engine.as_posix() + "/", "")
		golden = references_of(sample)
		if run and row["ok"]:
			if not any(golden.glob("frame_*.png")):
				row["frames"] = "no reference"
			else:
				try:
					results, fault = run_sample(mcp, run, out, golden, before, after)
					row["frames"] = "; ".join(describe(r) for r in results) + ("; FAULT %s" % fault if fault else "")
					row["ok"] = all(r["same"] for r in results) and not fault
				except Exception as e:
					row["frames"] = "FAILED: %s" % str(e)[:200]
					row["ok"] = False
				if (golden / "audio.json").is_file() and not args.control:
					try:
						same, row["audio"] = compare_audio(run, out, golden)
						row["audio_ok"] = same
					except Exception as e:
						row["audio"] = "FAILED: %s" % str(e)[:200]
						row["audio_ok"] = False
		print(" | ".join(v for v in ("%s: %s" % (sample, row["build"]), row["frames"], row["audio"]) if v), flush=True)
		return row

	mcp = mcp_client() if run else None
	with concurrent.futures.ThreadPoolExecutor(max_workers=max(args.jobs, 1)) as pool:
		rows = list(pool.map(one, samples))

	built = sum(not r["build"].startswith("FAILED") for r in rows)
	lines = ["| Sample | Build |" + (" Frames against Jo's references | Sound |" if run else ""),
		"|---|---|" + ("---|---|" if run else "")]
	lines += ["| %s | %s |%s" % (r["sample"], r["build"], " %s | %s |" % (r["frames"], r["audio"]) if run else "")
		for r in rows]
	summary = "built %d of %d" % (built, len(rows))
	if run:
		compared = [r for r in rows if r["frames"] and r["frames"] != "no reference"]
		heard = [r for r in rows if "audio_ok" in r]
		summary += ", every frame found in %d of %d with references, the sound the same in %d of %d" % (
			sum(r["ok"] for r in compared), len(compared), sum(r["audio_ok"] for r in heard), len(heard))
	lines += ["", summary]
	if args.control:
		summary = "CONTROL (another sample's references): " + summary
	(work / "jo_engine.md").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
	print(summary)
	return 0 if all(r["ok"] and r.get("audio_ok", True) for r in rows) else 1


if __name__ == "__main__":
	sys.exit(main())
