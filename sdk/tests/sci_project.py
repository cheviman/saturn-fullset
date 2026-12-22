"""
Name:         sci_project.py
Description:  Builds a test project of sdk/tests as the repository's build of the sdk was built, runs its discs on the
              native emulator with --sci-out and gives back the lines each disc's master printed; until_args()
              stops a run on its program's last lines (#621, saturn-chevoz#257); the project links the reference tree's
              Janus (#622)
Version:      0.3.0
Created:      08-12-2026
Modified:     21-12-2026 (0.3.0: until_args() takes a line's start, lines in a row and several waits,
              cheviman/saturn-chevoz#257),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: until_args() and run_disc's until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

memalign.py's steps (#334), taken out for the start and C library tests of #497, #498 and #499, which build one
project and read its stdout: the sdk, the toolchain and the other settings come from the reference's CMakeCache.txt,
and the cmake that configured it builds the project (CMAKE in the environment overrides it).

A check that reads nothing but the SCI output stops its runs on its program's last line (#621): until_args(run, line)
gives the native headless's --sci-until, and the run ends with the frame in which that line went out whole, the
frame count only a cap. Most of a run's frames came after the program had finished (cxx_new.py: about 500 of its
1380). The emulated machine runs the same frames up to there, so the output the check reads is the same. With
SATURN_SCI_UNTIL=off in the environment every run goes to its frame count, as before #621: the side of the
comparison that shows a check's output is the same both ways.

A last line that isn't one exact text is still a wait (cheviman/saturn-chevoz#257): Prefix(start) for a line that ends on
the values the program measured, a tuple for lines that must come in a row on one CPU (Unity's summary and then its
verdict, where the cases print the verdict alone too), and several waits for a program whose CPUs race to their
ends, the run stopping when every one has come.
"""

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

import buildlog
import buildtree
from sci_out import parse_sci_out, read_cache

# The environment variable, and its value, that send every run to its frame count (#621's comparison).
UNTIL_ENV = "SATURN_SCI_UNTIL"
UNTIL_OFF = "off"


class Prefix(str):
	"""A line known by its start, the rest the values the program measured (--sci-until-prefix,
	cheviman/saturn-chevoz#257)."""


def until_args(run, *waits):
	"""The headless's arguments that stop a run at the end of the frame in which the last of waits came (#621,
	cheviman/saturn-chevoz#257). A wait is a line (a str: either CPU's SCI sends it whole), a Prefix, or a tuple of them,
	lines that come in a row on one CPU, the first of which may be a Prefix. [] with framecheck's other emulator kind,
	which has no such option, or with SATURN_SCI_UNTIL=off."""
	if run.kind != "native" or os.environ.get(UNTIL_ENV, "").lower() == UNTIL_OFF:
		return []
	args = []
	for wait in waits:
		lines = wait if isinstance(wait, tuple) else (wait,)
		if not lines or any(isinstance(line, Prefix) for line in lines[1:]):
			raise ValueError(f"until_args: {wait!r}: a wait is one line or more, only its first a Prefix")
		args += ["--sci-until-prefix" if isinstance(lines[0], Prefix) else "--sci-until", lines[0]]
		for line in lines[1:]:
			args += ["--sci-until-then", line]
	return args


class ProjectError(Exception):
	"""A step that failed, with what to print."""


def sdk_folder(build):
	"""The sdk folder and the cache entries of the repository's build of the sdk. Raises ProjectError."""
	cache = Path(build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		raise ProjectError(f"not found: {cache}")
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			raise ProjectError(f"FAIL: {name} not in CMakeCache.txt")
	# The sdk folder comes from the build's own cache, never from the script's location.
	return Path(entries["CMAKE_HOME_DIRECTORY"]), entries


def build(entries, project, base, extra=()):
	"""Configures and builds the project in base/build, linking the reference tree's Janus (#622) unless extra
	changes Janus (buildtree.janus_args). Raises ProjectError."""
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	try:
		janus = buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], extra)
	except buildtree.JanusError as e:
		raise ProjectError(f"FAIL: {e}")
	configure = [cmake, "-S", str(project), "-B", str(base / "build"),
		"-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
		f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF", *extra, *janus]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	for cmd in (configure, [cmake, "--build", str(base / "build")]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			raise ProjectError(buildlog.command_failure(cmd, r))


def run_disc(run, base, disc, frames, extra=(), until=None):
	"""Runs base/build/<disc>.cue for frames frames and returns the master's text split into lines. With until, the
	run stops at the end of the frame that wait came in (until_args). Raises ProjectError."""
	return [line for (_, line) in run_disc_frames(run, base, disc, frames, extra, until)]


def run_disc_frames(run, base, disc, frames, extra=(), until=None):
	"""As run_disc, each line with the frame its first character left the master's SCI in (the frame of the line's
	newline for an empty line; None for the text after the last newline). Raises ProjectError."""
	cue = base / "build" / f"{disc}.cue"
	if not cue.is_file():
		raise ProjectError(f"FAIL: {cue} was not built")
	out_file = base / f"{disc}-sci-out.txt"
	cmd = [str(run.path), str(cue), str(frames), run.bios, "--sci-out", str(out_file), *extra]
	if until is not None:
		cmd += until_args(run, until)
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		raise ProjectError(f"FAIL {disc}: exit {r.returncode}\n{r.stderr[-4096:]}")
	if not out_file.is_file():
		raise ProjectError(f"FAIL {disc}: {out_file} was not written")
	try:
		chars = [(frame, b) for (frame, cpu, _, b) in parse_sci_out(out_file) if cpu == "master"]
	except ValueError as e:
		raise ProjectError(f"FAIL {disc}: {e}")
	lines = []
	current = bytearray()
	first = None
	for frame, b in chars:
		if first is None:
			first = frame
		if b == ord("\n"):
			lines.append((first, current.decode("ascii", errors="replace")))
			current = bytearray()
			first = None
		else:
			current.append(b)
	lines.append((first, current.decode("ascii", errors="replace")))
	return lines


def folder(keep, prefix):
	"""The folder to build and run in: keep's, or a temporary one (removed by remove())."""
	base = Path(keep).resolve() if keep else Path(tempfile.mkdtemp(prefix=prefix))
	base.mkdir(parents=True, exist_ok=True)
	return base


def remove(keep, base):
	if not keep:
		shutil.rmtree(base, ignore_errors=True)
