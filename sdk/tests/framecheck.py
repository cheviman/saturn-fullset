#!/usr/bin/env python3
# Name:         framecheck.py
# Description:  Checks a frame against expected.json, the same way on every emulator (#154): the whole frame against
#               a reference PNG (its pixels of alpha 0 left undecided, #120) and/or named regions, in 5 bits a
#               channel. The emulator only runs the disc and writes the frame, the dump and the input steps; the
#               check is janus framecheck's (tools/frame/framecheck.c, #658), the one janus check runs in a project
#               outside this repository, so htmlsaturn's frame.mjs, the native chevoz_headless and an SDK user's
#               disc are judged alike. Every run starts with no frame and no dump from an earlier one (#405).
# Version:      0.6.1
# Created:      22-11-2026
# Modified:     26-12-2026 (0.6.1: --drive saroo, cheviman/saturn-chevoz#333),
#               24-12-2026 (0.6.0: a count of frames from the program's start, #1017),
#               24-12-2026 (0.5.1: report_open's holds, for replay_check.py's report, #1002),
#               24-12-2026 (0.5.0: --report, what a failed check leaves for a pull request's comment, #690),
#               21-12-2026 (0.4.1: the headless's stamp checked against emu/, whose root its paths start at since
#               cheviman/saturn-chevoz#300),
#               16-12-2026 (0.4.0: the tests run the native's own drive, the console's, and count from its boot, #832),
#               16-12-2026 (0.3.0: the native's drive, --drive or [emulator] drive, ode for the tests until #832, #634),
#               13-12-2026 (0.2.1: a warning when the native wasn't built from this tree's emu/, #748),
#               12-12-2026 (0.2.0: expected.json read and the frame checked by janus framecheck, #658),
#               10-12-2026 (0.1.4: the PNG reader loaded once under a lock, whole before any thread sees it, #612)
# Author:       Sebastian Toyos

import argparse
import configparser
import importlib.util
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import threading
import zlib
from pathlib import Path

import chipcheck
import sources_stamp

# The native's drives (its --drive, #634): the console's own with its measured times, the native's default since
# 16-12-2026, an ODE in its place, the native's drive before, and a SAROO as homebrew meets it
# (cheviman/saturn-chevoz#333). The tests run the native's default, the console's, and count their frames from power on with its boot: an SDK disc's program starts near frame 855 (851-861 on six
# samples: hello, files, tiles, pong, palette, primitives), 169-177 frames after the ODE's 682-688 (ODE). Their
# counts moved by 180 when they left the ODE (#832). A --drive or [emulator] drive given is passed on, and to
# every headless a test starts itself through CHEVOZ_DRIVE; with neither, nothing is set and the headless's own
# default runs.
DRIVES = ("console", "ode", "saroo")
DRIVE_ENV = "CHEVOZ_DRIVE"

# The PNG reader is the asset sample's (sdk/samples/asset/make_expected.py), as emu/tests/compare/frame_png.py's:
# one reader of the format, so the frames, the reference PNGs and the sample's picture are read alike.
# Loaded once, under a lock, and published only once it has run: the slow checks call read_rgba from threads (#612),
# and a module published before its code ran had no read_png yet for the thread that came second (modes.py on Linux,
# the join of round s484c).
_make_expected_module = None
_make_expected_lock = threading.Lock()

def _get_make_expected():
	global _make_expected_module
	with _make_expected_lock:
		if _make_expected_module is None:
			path = Path(__file__).resolve().parent.parent / "samples" / "asset" / "make_expected.py"
			spec = importlib.util.spec_from_file_location("make_expected", path)
			module = importlib.util.module_from_spec(spec)
			spec.loader.exec_module(module)
			_make_expected_module = module
	return _make_expected_module

def read_rgba(path):
	"""
	Reads a PNG as (w, h, rgba), rgba a bytes object of w*h*4, RGBA row after row.
	Uses the reader from sdk/samples/asset/make_expected.py, which returns rows of 3 or 4 values;
	3-value rows (colour type 2) get alpha 255, as frame.mjs's readPng does.
	"""
	mod = _get_make_expected()
	w, h, rows = mod.read_png(path)
	rgba = bytearray(w * h * 4)
	for y in range(h):
		row = rows[y]
		for x in range(w):
			p = row[x]
			i = (y * w + x) * 4
			rgba[i] = p[0]
			rgba[i + 1] = p[1]
			rgba[i + 2] = p[2]
			rgba[i + 3] = p[3] if len(p) > 3 else 255
	return w, h, bytes(rgba)

def write_rgba_png(path, w, h, rgba):
	"""
	Writes an 8-bit RGBA PNG (colour type 6), each row led by filter byte 0, IDAT = zlib.compress of
	the raw rows, chunks built with chipcheck._chunk, as chipcheck.write_png does.
	"""
	ihdr = w.to_bytes(4, "big") + h.to_bytes(4, "big") + bytes([8, 6, 0, 0, 0])
	raw = bytearray()
	for y in range(h):
		raw.append(0)
		start = y * w * 4
		raw.extend(rgba[start:start + w * 4])
	idat = zlib.compress(bytes(raw))
	data = b"\x89PNG\r\n\x1a\n"
	data += chipcheck._chunk(b"IHDR", ihdr)
	data += chipcheck._chunk(b"IDAT", idat)
	data += chipcheck._chunk(b"IEND", b"")
	with open(path, "wb") as f:
		f.write(data)

def scale_rgba(w, h, rgba, n):
	"""
	Every pixel repeated n times across and n times down (frame.mjs's --scale).
	"""
	sw, sh = w * n, h * n
	out = bytearray(sw * sh * 4)
	for y in range(h):
		for x in range(w):
			src = (y * w + x) * 4
			sr, sg, sb, sa = rgba[src], rgba[src + 1], rgba[src + 2], rgba[src + 3]
			for dy in range(n):
				for dx in range(n):
					dst = ((y * n + dy) * sw + (x * n + dx)) * 4
					out[dst] = sr
					out[dst + 1] = sg
					out[dst + 2] = sb
					out[dst + 3] = sa
	return bytes(out)

# ============================================================================
#   THE CHECK: janus framecheck (#658)
# ============================================================================
# expected.json is read and the frame checked by janus framecheck (tools/frame/framecheck.c), not here: the SDK's
# package carries no Python, so janus check judges a user's disc with that C, and these tests judge with the same
# code instead of a second copy (moved from this file on 12-12-2026, its lines kept character for character).
# Which janus: SATURN_JANUS in the environment, else [tools] janus in emulator.ini, else build/tools/ of this
# repository (tools/CMakeLists.txt's own folder).
def find_janus(config=None):
	"""The janus executable that checks the frame; raises ValueError with where it looked."""
	env = os.environ.get("SATURN_JANUS")
	if env:
		path = pathlib.Path(env)
	else:
		ini = configparser.ConfigParser()
		config = pathlib.Path(config) if config else DEFAULT_CONFIG
		if config.is_file():
			ini.read(config, encoding="utf-8")
		where = ini.get("tools", "janus", fallback="").strip()
		path = _config_path(where) if where else _REPO / "build" / "tools" / ("janus.exe" if os.name == "nt" else "janus")
	if not path.is_file():
		raise ValueError("%s: no janus to check the frame with (#658): build tools/ (cmake -S tools -B build/tools), "
			"or give its path in SATURN_JANUS or [tools] janus in %s" % (path, (config or DEFAULT_CONFIG)))
	return path


def janus_frames(janus, expected_path):
	"""expected.json's count of frames, read and validated by janus framecheck, and whether it is counted from the
	program's start (#1017): (frames, from_program). Raises ValueError with its reason."""
	proc = subprocess.run([str(janus), "framecheck", str(expected_path)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
	m = re.fullmatch(r"frames (\d+)( from the program)?\s*", proc.stdout)
	if proc.returncode != 0 or not m:
		raise ValueError(proc.stderr.strip().removeprefix("framecheck: ") or "janus framecheck %s ended with %d" % (expected_path, proc.returncode))
	return int(m.group(1)), m.group(2) is not None


# The runs that look for a program's start last these many frames, the second when the first had none (framecheck.h's
# FC_START_FRAMES says why).
START_FRAMES = (1000, 4000)


def program_start(run, cue, trace, extra_args=None):
	"""The frame the disc's program starts in (#1017): what comes before it, the BIOS's logo and its read of the program,
	lasts what the emulator's drive and the program's size say. From the native's --trace, left in the file trace, by
	janus framecheck --program-start. Raises ValueError when it doesn't start, or the emulator isn't the native."""
	if run.kind != "native":
		raise ValueError("a count from the program's start needs the native's --trace, not %s" % run.kind)
	janus = getattr(run, "janus", None) or find_janus(getattr(run, "config", None))
	for frames in START_FRAMES:
		# --trace is the native's fourth argument or none
		cmd = [str(run.path), str(cue), str(frames), run.bios, "--trace"]
		if run.cdblock_firmware:
			cmd += ["--cdblock-firmware", run.cdblock_firmware]
		if run.drive:
			cmd += ["--drive", run.drive]
		cmd += [str(a) for a in extra_args or []]
		with open(trace, "wb") as out:
			proc = subprocess.run(cmd, stdout=out, stderr=subprocess.PIPE)
		if proc.returncode != 0:
			raise ValueError("the emulator ended with %d before the program started: %s" % (proc.returncode,
				proc.stderr.decode("utf-8", "replace").strip()))
		found = subprocess.run([str(janus), "framecheck", "--program-start", str(trace)], capture_output=True, text=True)
		m = re.fullmatch(r"program (\d+)\s*", found.stdout)
		if found.returncode == 0 and m:
			return int(m.group(1))
		if found.returncode != 1:
			raise ValueError(found.stderr.strip() or "janus framecheck --program-start ended with %d" % found.returncode)
	raise ValueError("%s: its program didn't start in %d frames" % (cue, START_FRAMES[-1]))


def check_input(input_path, frames):
	"""
	Validates the input steps file and returns the list of steps.
	"""
	with open(input_path, "r", encoding="utf-8") as f:
		steps = json.load(f)

	if not isinstance(steps, list) or len(steps) == 0:
		raise ValueError(input_path + ": must be a non-empty list")
	for i, s in enumerate(steps):
		if not isinstance(s, dict):
			s = {}   # frame.mjs reads s.frame of a non-object as undefined: the same message
		if not (isinstance(s.get("frame"), (int, float)) and not isinstance(s.get("frame"), bool) and float(s["frame"]).is_integer()) or s["frame"] < 0 or s["frame"] >= frames:
			raise ValueError(input_path + ": step " + str(i) + " 'frame' must be an integer between 0 and " + str(frames - 1))
		if not s.get("set") or not isinstance(s["set"], dict) or isinstance(s["set"], list) or len(s["set"]) == 0:
			raise ValueError(input_path + ": step " + str(i) + " 'set' must be a non-empty object")
	return steps

# ============================================================================
#   WHICH EMULATOR, WHICH BIOS: emulator.ini, and the command line over it.
# ============================================================================
# The parameters that are the same for every test on a machine (where the emulators and the BIOS files are) live in
# an INI file, so each test's command line only says what is its own; a command-line option overrides the file. INI
# and not YAML or JSON (Sebas, 22-11-2026): comments for the paths, configparser in Python's standard library on the
# three platforms, and a dozen lines to read it in C++; it is what emulators keep their settings in.
_REPO = pathlib.Path(__file__).resolve().parent.parent.parent
DEFAULT_CONFIG = pathlib.Path(__file__).resolve().parent / "emulator.ini"
EMULATORS = ("native", "htmlsaturn")
# frame.mjs's default BIOS was us; the regions' files are htmlsaturn's headless.mjs's BIOSES table, the dumps both
# emulators are measured with.
DEFAULT_BIOS = "us"
BIOS_FILES = {
	"us": "Bios Saturn 1.01a (U) [!].bin",
	"eur": "Sega Saturn BIOS (EUR).bin",
	"jp": "Bios Saturn 1.00 (J) [!].bin",
}


class Run:
	"""What a test runs on: kind is "native" (path the chevoz_headless executable) or "htmlsaturn" (path the
	checkout), bios the BIOS file, cdblock_firmware the CD block's SH-1 firmware the native runs its board with
	(#465), None for its high-level CD block."""
	def __init__(self, kind, path, bios, cdblock_firmware=None, janus=None, drive=None):
		self.kind, self.path, self.bios, self.cdblock_firmware = kind, path, bios, cdblock_firmware
		self.janus = janus
		self.drive = None
		if drive:
			use_drive(self, drive)

	def __repr__(self):
		board = ", CD block firmware %s" % self.cdblock_firmware if self.cdblock_firmware else ""
		return "%s %s, BIOS %s%s" % (self.kind, self.path, self.bios, board)


def use_drive(run, drive):
	"""The native's drive for run (#634), "console", "ode" or "saroo": run_emulator passes it as --drive, and
	CHEVOZ_DRIVE in this process's environment gives it to every headless a test starts itself (#832). The tests that measure the
	drive (cd_auth, cd_onoff, cd_reads) set the console's, whatever the config says."""
	if drive not in DRIVES:
		raise ValueError("drive %s: one of %s" % (drive, ", ".join(DRIVES)))
	if run.kind != "native":
		raise ValueError("--drive: the drive is the native's (#634), not %s's" % run.kind)
	run.drive = drive
	os.environ[DRIVE_ENV] = drive


def add_emulator_args(parser):
	"""The options every frame-checked test takes: they override emulator.ini."""
	parser.add_argument("--emulator", metavar="native|htmlsaturn|PATH",
		help="the emulator: native or htmlsaturn (its path from the config), or a path: chevoz_headless, or "
		"htmlsaturn's checkout folder (default: the config's [emulator] use)")
	parser.add_argument("--config", metavar="INI", help="the parameters file (default: %s)" % DEFAULT_CONFIG.name)
	parser.add_argument("--bios", metavar="us|eur|jp|PATH", help="the BIOS (default: the config's [bios] default, else us)")
	parser.add_argument("--bios-dir", metavar="DIR", help="where us, eur and jp are (default: the config's [bios] dir; "
		"for htmlsaturn, its bios folder)")
	parser.add_argument("--cdblock-firmware", metavar="FILE", help="the native's CD block on its SH-1 board with this "
		"firmware (#465); 'none' for the high-level CD block (default: the config's [cdblock] firmware, else none)")
	parser.add_argument("--drive", choices=DRIVES, help="the native's CD drive (#634): the console's own, with its "
		"measured times, an ODE or a SAROO in its place (default: the config's [emulator] drive, else the native's own, the "
		"console's; the tests count their frames with its boot, #832)")


def _config_path(value):
	"""A path from the config: relative ones are from the repository's root, as the README's commands are."""
	p = pathlib.Path(value)
	return p if p.is_absolute() else _REPO / p


def resolve_run(args):
	"""The Run for these options and the config; raises ValueError with what is missing."""
	ini = configparser.ConfigParser()
	config = pathlib.Path(args.config) if args.config else DEFAULT_CONFIG
	if args.config and not config.is_file():
		raise ValueError("%s: no such config" % config)
	if config.is_file():
		ini.read(config, encoding="utf-8")
	get = lambda section, key: ini.get(section, key, fallback="").strip() or None

	choice = args.emulator or get("emulator", "use")
	if choice is None:
		raise ValueError("no emulator: give --emulator, or [emulator] use in %s (see emulator.example.ini)" % config)
	if choice in EMULATORS:
		where = get("emulator", choice)
		if where is None:
			raise ValueError("--emulator %s: no [emulator] %s in %s" % (choice, choice, config))
		kind, path = choice, _config_path(where)
	else:
		path = pathlib.Path(choice)
		kind = "htmlsaturn" if path.is_dir() else "native"
	if kind == "htmlsaturn" and not (path / "headless.mjs").is_file():
		raise ValueError("%s: not an htmlsaturn checkout (no headless.mjs)" % path)
	if kind == "native" and not path.is_file():
		raise ValueError("%s: no such chevoz_headless" % path)
	if kind == "native":
		warn_stale_native(path)

	bios = args.bios or get("bios", "default") or DEFAULT_BIOS
	if bios in BIOS_FILES:
		bios_dir = args.bios_dir or get("bios", "dir")
		if bios_dir is None and kind == "htmlsaturn":
			bios_dir = path / "bios"
		if bios_dir is None:
			raise ValueError("--bios %s: no BIOS folder: give --bios-dir, or [bios] dir in %s" % (bios, config))
		bios = str(_config_path(bios_dir) / BIOS_FILES[bios])
	if not pathlib.Path(bios).is_file():
		raise ValueError("%s: no such BIOS" % bios)

	firmware = getattr(args, "cdblock_firmware", None) or get("cdblock", "firmware")
	if firmware == "none":
		firmware = None
	if firmware is not None:
		if kind != "native":
			raise ValueError("--cdblock-firmware: the CD block's SH-1 board is the native's (#465), not %s's" % kind)
		firmware = str(_config_path(firmware))
	drive = getattr(args, "drive", None) or get("emulator", "drive")
	run = Run(kind, path, bios, firmware, drive=drive)
	run.config = config   # where check_disc looks for [tools] janus (#658)
	return run


# The native another tree built (#748): a worktree's emulator.ini, copied from main's, named main's headless of 01-12,
# and clocks.py failed 6 of 28 with nothing saying the emulator was older than the tree. emu/CMakeLists.txt writes
# chevoz_headless.sources beside the headless (tools/cmake/sources_stamp.cmake): every file it was compiled from with
# its SHA-256, checked here against this tree's emu/. Its paths start at chevoz's own root, since chevoz builds with no
# saturn-fullset beside it (cheviman/saturn-chevoz#300). A warning and not an error: an A/B of two emulator builds runs an
# older one on purpose. Once per headless and process, under a lock, as the slow checks resolve from threads (#612).
_stale_checked = set()
_stale_lock = threading.Lock()


def native_stamp(path):
	"""Where the headless's sources stamp is: beside it, chevoz_headless.sources."""
	path = pathlib.Path(path)
	return path.with_name(path.stem + ".sources")


def warn_stale_native(path):
	"""Says on stderr when the headless at path wasn't built from this tree's emu/ (#748), once per headless; returns
	what differs (empty when it was, or when this tree has no emu/ to compare with)."""
	key = str(pathlib.Path(path).resolve())
	with _stale_lock:
		if key in _stale_checked or not (_REPO / "emu" / "CMakeLists.txt").is_file():
			return []
		_stale_checked.add(key)
		problems = sources_stamp.check(native_stamp(path), _REPO / "emu")
		if problems:
			print("WARNING %s wasn't built from this tree's emu/ (#748), its results may be another emulator's: %s"
				% (path, sources_stamp.describe(native_stamp(path), problems)), file=sys.stderr, flush=True)
		return problems


# ============================================================================
#   RUN AND CHECK
# ============================================================================
def run_emulator(run, cue, frames, out_png, input_path=None, dump_dir=None, extra_args=None):
	"""Runs the disc `frames` frames and writes the frame, the dump and the input steps. Both emulators take the
	same arguments after their own: <disc.cue> <frames> <bios> --png <file> [--input <file>] [--dump <dir>], print
	the input and dump lines and, with no frame to check, a FAIL line on stdout, and exit 0 (the frame written), 1
	(no frame) or 2 (a usage or load error). extra_args go after those, for an option one emulator has and the
	other doesn't (the native's --smem and --smem-file, #151). Returns (code, stdout lines, stderr). The frame and the
	dump's files of an earlier run are deleted first, and an exit 0 without them is 1 with a FAIL line (#405): an
	output that extra_args names (the native's --audio) is the caller's to delete."""
	if run.kind == "native":
		cmd = [str(run.path)]
	else:
		node = shutil.which("node")
		if node is None:
			return 2, [], "node is not on PATH\n"
		cmd = [node, str(pathlib.Path(__file__).resolve().parent / "frame.mjs"), str(run.path)]
	cmd += [str(cue), str(frames), run.bios, "--png", str(out_png)]
	if input_path:
		cmd += ["--input", str(input_path)]
	if dump_dir:
		cmd += ["--dump", str(dump_dir)]
	if getattr(run, "cdblock_firmware", None):
		cmd += ["--cdblock-firmware", run.cdblock_firmware]
	if getattr(run, "drive", None):
		cmd += ["--drive", run.drive]
	if extra_args:
		cmd += [str(a) for a in extra_args]
	outputs_clear(out_png, dump_dir)
	proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
	code, lines = proc.returncode, proc.stdout.splitlines()
	# Exit 0 says the frame was written (and the dump before it): an emulator that ends with 0 and leaves none is a
	# failure of its own, not a pass on nothing (#405).
	if code == 0 and not outputs_written(out_png, dump_dir):
		code = 1
		lines.append("FAIL the emulator ended with 0 and wrote no frame or no dump")
	return code, lines, proc.stderr


def outputs_clear(png, dump_dir=None):
	"""What an earlier run left goes before a run, so that one that writes nothing can't be judged by it (#405, as
	#374 did for game2d's scripts): the frame, and the files in the dump's folder, which are the emulator's. The folder
	itself stays, with any folder inside it."""
	if png:
		Path(png).unlink(missing_ok=True)
	if dump_dir and Path(dump_dir).is_dir():
		for entry in Path(dump_dir).iterdir():
			if entry.is_file():
				entry.unlink()


def outputs_written(png, dump_dir=None):
	"""The frame is there, and the dump's folder has a file, when the run was asked for them."""
	if png and not Path(png).is_file():
		return False
	return not dump_dir or (Path(dump_dir).is_dir() and any(e.is_file() for e in Path(dump_dir).iterdir()))


def report_open(folder, name, expected_path, holds=None):
	"""The folder a failed check's report goes in (#690), empty but for check.json: the check's name and the file that
	holds what it expects, expected.json or the PNG it names, from the repository's root: what a change that is right
	updates (holds, when that is neither: a replay's hashes, #1002). janus framecheck --report adds the pictures and report.json, frame_comment.py reads them all."""
	folder = Path(folder)
	shutil.rmtree(folder, ignore_errors=True)
	folder.mkdir(parents=True)
	if holds is None:
		expected = Path(expected_path).resolve()
		png = json.loads(expected.read_text(encoding="utf-8")).get("png")
		holds = expected.parent / png if png else expected
	try:
		holds = holds.resolve().relative_to(Path(__file__).resolve().parents[2])
	except ValueError:
		pass			# a project's, outside the repository: its whole path
	(folder / "check.json").write_text(json.dumps({"check": name, "expected": holds.as_posix()}) + "\n", encoding="utf-8")
	return folder


def check_disc(run, cue, expected_path, out_png=None, scale=None, input_path=None, dump_dir=None, extra_args=None,
		report=None, report_name=None):
	"""frame.mjs's whole job on either emulator: reads expected.json (and the input file), runs the disc, checks
	the frame. Prints every line as frame.mjs did; returns (code, FAIL lines, stderr), code 0 everything matches, 1
	the frame or a region differs or there is no frame, 2 a usage or load error. extra_args go to the emulator as
	run_emulator takes them (the native's --smem, #38). report is a folder that is there afterwards only when the frame
	was checked and failed, with what report_open says; report_name the check's name in it (the disc's)."""
	if report:
		shutil.rmtree(report, ignore_errors=True)
	try:
		janus = getattr(run, "janus", None) or find_janus(getattr(run, "config", None))
		frames, from_program = janus_frames(janus, expected_path)
		if out_png is None:
			out_png = os.path.join(os.path.dirname(cue), pathlib.Path(cue).stem + ".f%d.png" % frames)
		steps = check_input(input_path, frames) if input_path else None
		if from_program:
			# The input's steps count from where the frames do
			start = program_start(run, cue, str(out_png) + ".trace", extra_args)
			print("program starts in frame %d, %d more" % (start, frames))
			frames += start
			if steps:
				input_path = str(out_png) + ".input.json"
				Path(input_path).write_text(json.dumps([dict(s, frame=s["frame"] + start) for s in steps]), encoding="utf-8")
	except (OSError, ValueError) as e:
		return 2, [], "framecheck: %s\n" % e
	code, lines, stderr = run_emulator(run, cue, frames, out_png, input_path, dump_dir, extra_args)
	for line in lines:
		print(line)
	fail_lines = [l for l in lines if l.startswith("FAIL")]
	if code != 0:
		return code, fail_lines, stderr

	w, h, rgba = read_rgba(out_png)
	scaled = None
	if scale:
		scaled = re.sub(r"\.png$", ".x%d.png" % scale, str(out_png))
		write_rgba_png(scaled, w * scale, h * scale, scale_rgba(w, h, rgba, scale))
	proc = subprocess.run([str(janus), "framecheck", str(expected_path), str(out_png)], stdout=subprocess.PIPE,
		stderr=subprocess.PIPE, text=True)
	if proc.returncode not in (0, 1):
		return 2, fail_lines, proc.stderr
	if report and proc.returncode == 1:
		folder = report_open(report, report_name or pathlib.Path(cue).stem, expected_path)
		again = subprocess.run([str(janus), "framecheck", str(expected_path), str(out_png), "--report", str(folder)],
			stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
		if again.returncode != 1:
			return 2, fail_lines, again.stderr
	all_ok = proc.returncode == 0
	check_lines = proc.stdout.splitlines()
	for line in check_lines:
		print(line)
	fail_lines += [l for l in check_lines if l.startswith("FAIL")]
	frame_line = "frame %dx%d, %d frames, png %s" % (w, h, frames, out_png)
	if scaled:
		frame_line += ", scaled " + scaled
	print(frame_line)
	return (0 if all_ok else 1), fail_lines, stderr


def main():
	parser = argparse.ArgumentParser(description="Run a disc on an emulator and check its frame against expected.json.")
	parser.add_argument("cue", help="the disc: its image (.cue), or on the native a disc folder (<name>.cd, #70)")
	parser.add_argument("expected", help="expected.json")
	parser.add_argument("out_png", nargs="?", help="where the frame goes (default: <disc>.f<frames>.png beside the disc)")
	add_emulator_args(parser)
	parser.add_argument("--scale", type=int, choices=range(2, 9), metavar="N", help="also write the frame N times larger (2 to 8)")
	parser.add_argument("--input", metavar="FILE.json", help="input steps: [{frame, set: {bus field: value}}]")
	parser.add_argument("--dump", metavar="DIR", help="write the chips' memories at the last frame there")
	parser.add_argument("--report", metavar="DIR", help="when the frame fails, leave there the expected, obtained and "
		"diff pictures and what differs, for sdk/tests/frame_comment.py (#690)")
	parser.add_argument("--report-name", metavar="NAME", help="the check's name in the report (default the disc's)")
	args = parser.parse_args()
	try:
		run = resolve_run(args)
	except ValueError as e:
		sys.stderr.write("framecheck: %s\n" % e)
		return 2
	code, _, stderr = check_disc(run, args.cue, args.expected, args.out_png, args.scale, args.input, args.dump,
		report=args.report, report_name=args.report_name)
	if code == 2:
		sys.stderr.write(stderr)
	return code


if __name__ == "__main__":
	sys.exit(main())
