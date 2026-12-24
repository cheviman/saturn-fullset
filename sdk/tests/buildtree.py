# Name:         buildtree.py
# Description:  What the tests that build in a build tree they are given share (#612): one build at a time in that
#               tree, by a lock file inside it, held until what the build made has been read. build() takes it around
#               a cmake --build; lock() is for a test that reads what it built, or puts a disc back after a control.
#               janus_args() gives a test's own project the tree's Janus, built once per tree (#622), and once per
#               set of Janus options for the tests that ask for others (#675).
# Version:      0.3.0
# Created:      09-12-2026
# Modified:     24-12-2026 (0.3.0: a Janus per set of options, #675),
#               09-12-2026 (0.2.0: janus_args, #622)
# Author:       Sebastian Toyos

import contextlib
import hashlib
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

# The lock file, in the build tree's own folder: private to that tree, so it stops no other tree's tests and no
# other program (29-11-2026: a lock on htmlsaturn's roms, a file every session reads, stopped them all).
LOCK_NAME = ".tests-build.lock"

# On Windows the lock is one byte far past what the file holds (msvcrt.locking locks bytes, and a locked byte can't
# be read by another process): the file itself keeps the holder's line, readable while it is held. On Linux and
# macOS flock() locks the whole file and reading it stays free.
LOCK_BYTE = 1 << 20

# How often a waiter tries again, and after how long it says on stderr what it waits for: a run that stops on a lock
# says so, instead of looking hung. Neither is a hardware value: the first only spends a little CPU, the second only
# prints sooner or later.
RETRY_SECONDS = 0.2
WAIT_NOTICE_SECONDS = 60

if os.name == "nt":
	import msvcrt

	def _try_lock(fd):
		os.lseek(fd, LOCK_BYTE, os.SEEK_SET)
		try:
			msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)
			return True
		except OSError:
			return False

	def _unlock(fd):
		os.lseek(fd, LOCK_BYTE, os.SEEK_SET)
		msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)
else:
	import fcntl

	def _try_lock(fd):
		try:
			fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
			return True
		except OSError:
			return False

	def _unlock(fd):
		fcntl.flock(fd, fcntl.LOCK_UN)


class _TreeLock:
	"""One tree's lock in this process: the threads of one test take turns at it (an RLock, so a thread that holds it
	can take it again), and the first to take it takes the file lock, which other processes wait on. The operating
	system lets the file lock go when the process ends, however it ends: a test stopped halfway leaves no lock behind."""

	def __init__(self, path):
		self.path = path
		self.rlock = threading.RLock()
		self.depth = 0
		self.fd = None

	def acquire(self):
		self.rlock.acquire()
		if self.depth == 0:
			try:
				self.fd = _file_lock(self.path)
			except BaseException:
				self.rlock.release()
				raise
		self.depth += 1

	def release(self):
		self.depth -= 1
		if self.depth == 0:
			fd, self.fd = self.fd, None
			try:
				_unlock(fd)
			finally:
				os.close(fd)
		self.rlock.release()


def _holder():
	"""The line the lock file holds while it is held: who, so a waiter can say what it waits for."""
	return "pid %d, %s, since %s\n" % (os.getpid(), " ".join(sys.argv[:2]) or "python",
		time.strftime("%d-%m-%Y %H:%M:%S"))


def _file_lock(path):
	fd = os.open(str(path), os.O_RDWR | os.O_CREAT, 0o666)
	start = time.monotonic()
	told = False
	try:
		while not _try_lock(fd):
			if not told and time.monotonic() - start >= WAIT_NOTICE_SECONDS:
				try:
					held = Path(path).read_text(errors="replace").strip()
				except OSError:
					held = "unknown"
				print("buildtree: waiting for %s, held by %s" % (path, held or "unknown"), file=sys.stderr, flush=True)
				told = True
			time.sleep(RETRY_SECONDS)
	except BaseException:
		os.close(fd)
		raise
	# The holder's line, for a waiter's message; the lock is the byte or flock, not this text.
	os.ftruncate(fd, 0)
	os.lseek(fd, 0, os.SEEK_SET)
	os.write(fd, _holder().encode())
	return fd


_locks = {}
_locks_lock = threading.Lock()


def _tree_lock(tree):
	key = os.path.normcase(os.path.realpath(str(tree)))
	with _locks_lock:
		lock = _locks.get(key)
		if lock is None:
			lock = _locks[key] = _TreeLock(os.path.join(key, LOCK_NAME))
		return lock


@contextlib.contextmanager
def lock(tree, enabled=True):
	"""Holds the build tree's lock while inside: no other test builds in that tree meanwhile, in this process or
	another. A test holds it from its build until it has read what it built (a disc, a library), and a control that
	rebuilds a disc with a wrong rule holds it until the right one is back. The same thread may take it again inside.
	enabled=False takes nothing: build_lock.py's control, which must show the clash the lock prevents."""
	if not enabled:
		yield
		return
	tree_lock = _tree_lock(tree)
	tree_lock.acquire()
	try:
		yield
	finally:
		tree_lock.release()


def build(cmd, tree, **kwargs):
	"""subprocess.run(cmd, capture_output=True, text=True) under the tree's lock: a cmake --build of that tree. For a
	test that reads what it built afterwards, lock() around both instead."""
	with lock(tree):
		return subprocess.run(cmd, capture_output=True, text=True, **kwargs)


# ============================================================================
#   THE TREE'S JANUS (#622)
# ============================================================================
# The environment variable, and its value, that give every check its own Janus again, built in its project's tree as
# before #622: the side of the comparison that shows a moved check's discs and output are the same both ways.
JANUS_ENV = "SATURN_JANUS_TREE"
JANUS_OFF = "off"

# The cache entries that change what Janus is: libjanus.cmake's options (LIBJANUS_), the configuration, the flags and
# the compiler. A check whose project is given one of them with a value other than the tree's can't link the tree's
# Janus, which was built with the tree's (log.py's LIBJANUS_LOG_LEVEL, a Debug build of a Release tree). The checks
# pass the tree's own values of CMAKE_BUILD_TYPE and SATURN_TOOLCHAIN, which change nothing.
JANUS_ENTRIES = re.compile(r"^(LIBJANUS_\w+|CMAKE_BUILD_TYPE|CMAKE_(C|CXX|ASM)_FLAGS\w*|SATURN_TOOLCHAIN|SATURN_JANUS_TREE)$")

# Of those, the ones that say another Janus of the same sources and compiler: the tree builds one for each set of them
# a check asks for, once, in the folder JANUS_SETS/<set>, a build of the sdk of its own whose janus/ is linked as the
# tree's is (#675). Another sdk, toolchain or sources' folder (LIBJANUS_DIR) isn't the tree's, and the check builds its
# own Janus as before.
JANUS_SET_ENTRIES = re.compile(r"^(LIBJANUS_(?!DIR$)\w+|CMAKE_BUILD_TYPE|CMAKE_(C|CXX|ASM)_FLAGS\w*)$")
JANUS_SETS = "janus-sets"
# The configure line a set's build was made with, written after it succeeded: the same line isn't run again, as the
# build runs CMake by itself when an input changes.
JANUS_SET_LINE = "janus-set.txt"
# How many digits of the options' SHA-256 name the folder: enough to tell a tree's few sets apart, short for Windows's
# paths. A clash would still be told by the configure line above.
JANUS_SET_DIGITS = 12


def _same_path(a, b):
	return os.path.normcase(os.path.realpath(a)) == os.path.normcase(os.path.realpath(b))


def _janus_set(options, entries):
	"""What the configure line asks of Janus that the tree's doesn't have: {} when nothing, so the tree's is its; the
	options and their values when the tree can build that Janus too (JANUS_SET_ENTRIES); None when it is another sdk's,
	toolchain's or sources': crash.py builds against an older sdk, and its Janus is that sdk's."""
	options = [str(option) for option in options]
	changed = {}
	for i, option in enumerate(options):
		if option == "--toolchain" and i + 1 < len(options):
			if not _same_path(options[i + 1], entries.get("CMAKE_TOOLCHAIN_FILE", "")):
				return None
			continue
		match = re.match(r"^-D([A-Za-z_]\w*)(:\w+)?=(.*)$", option)
		if not match:
			continue
		name, value = match.group(1), match.group(3)
		if name == "SATURN_SDK":
			if not _same_path(value, entries.get("CMAKE_HOME_DIRECTORY", "")):
				return None
		elif JANUS_ENTRIES.match(name):
			# The last of two gives the value, as CMake reads them.
			changed.pop(name, None)
			if value != entries.get(name, ""):
				changed[name] = value
	return changed if all(JANUS_SET_ENTRIES.match(name) for name in changed) else None


class JanusError(RuntimeError):
	"""The tree's Janus didn't build: what its build printed. A check fails on it, never links a stale Janus."""


def _read_cache(tree):
	entries = {}
	cache = Path(tree) / "CMakeCache.txt"
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if line and not line.startswith(("#", "//")) and "=" in line and ":" in line.split("=", 1)[0]:
			key, value = line.split("=", 1)
			entries[key.split(":", 1)[0]] = value
	return entries


def _run(cmd, what):
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode:
		raise JanusError("%s: %s: exit %d\n%s" % (what, " ".join(cmd), r.returncode, (r.stdout + r.stderr)[-4000:]))


def _janus_set_tree(tree, entries, changed, cmake):
	"""The tree's build of Janus with the options changed (#675), configured if it wasn't with this same line."""
	key = hashlib.sha256("\n".join("%s=%s" % item for item in sorted(changed.items())).encode()).hexdigest()
	folder = tree / JANUS_SETS / key[:JANUS_SET_DIGITS]
	line = [cmake, "-S", entries["CMAKE_HOME_DIRECTORY"], "-B", str(folder), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	# Everything of Janus's the tree has, with the check's values over it, and where the tree takes its tools from.
	values = {name: value for name, value in entries.items() if JANUS_SET_ENTRIES.match(name) and value}
	for name in ("CMAKE_MAKE_PROGRAM", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "SATURN_M68K_TOOLCHAIN", "LIBYAUL_IP_DIR"):
		if entries.get(name):
			values[name] = entries[name]
	values.update(changed)
	line += ["-D%s=%s" % item for item in sorted(values.items())]
	made = folder / JANUS_SET_LINE
	text = "\n".join(line) + "\n"
	if not made.is_file() or made.read_text(encoding="utf-8") != text:
		_run(line, "the tree's Janus with %s didn't configure (#675)" % ", ".join(sorted(changed)))
		made.write_text(text, encoding="utf-8", newline="\n")
	return folder


def janus_args(tree, options=()):
	"""The configure options that give a check's own project the reference tree's Janus (#622): -DSATURN_JANUS_TREE,
	after building the tree's janus_stage under its lock, so that a Janus source changed since is compiled again, or
	the build fails and so does the check (JanusError). When options (the check's own configure line, or its -D
	options) give Janus another configuration, flags or LIBJANUS_ value than the tree's, it is the tree's Janus with
	those (#675), built once per tree and set of them, in the tree's folder and under the same lock. [] where the check
	builds its own: SATURN_JANUS_TREE=off in the environment, a tree of a generator with several configurations, a tree
	that holds no Janus (an installed one's), or options with another sdk, toolchain or sources. The same Janus is built
	once a process: the threads of one test wait for the first build and then link it."""
	if os.environ.get(JANUS_ENV, "").lower() == JANUS_OFF:
		return []
	tree = Path(tree).resolve()
	entries = _read_cache(tree)
	if entries.get("CMAKE_CONFIGURATION_TYPES") or "SATURN_JANUS_STAGE" not in entries:
		return []
	changed = _janus_set(options, entries)
	if changed is None:
		return []
	if entries.get("SATURN_JANUS_TREE"):
		# A tree that links another one's Janus: that one's is the one to build and link.
		return janus_args(entries["SATURN_JANUS_TREE"], options)
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	key = (os.path.normcase(str(tree)), tuple(sorted(changed.items())))
	with lock(tree):
		if key not in _janus_built:
			built = _janus_set_tree(tree, entries, changed, cmake) if changed else tree
			_run([cmake, "--build", str(built), "--target", "janus_stage"], "the tree's Janus didn't build (#622)")
			_janus_built[key] = built
		built = _janus_built[key]
	return ["-DSATURN_JANUS_TREE=%s" % built.as_posix()]


# The Janus built in this process: (tree, its options) -> the build it is in.
_janus_built = {}
