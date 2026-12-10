# Name:         buildtree.py
# Description:  What the tests that build in a build tree they are given share (#612): one build at a time in that
#               tree, by a lock file inside it, held until what the build made has been read. build() takes it around
#               a cmake --build; lock() is for a test that reads what it built, or puts a disc back after a control.
#               janus_args() gives a test's own project the tree's Janus, built once per tree (#622).
# Version:      0.2.0
# Created:      09-12-2026
# Modified:     09-12-2026 (0.2.0: janus_args, #622)
# Author:       Sebastian Toyos

import contextlib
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
# the compiler. A check whose project is given one of them with a value other than the tree's builds its own Janus,
# as the tree's was built with the tree's (log.py's LIBJANUS_LOG_LEVEL, a Debug build of a Release tree). The checks
# pass the tree's own values of CMAKE_BUILD_TYPE and SATURN_TOOLCHAIN, which change nothing.
JANUS_ENTRIES = re.compile(r"^(LIBJANUS_\w+|CMAKE_BUILD_TYPE|CMAKE_(C|CXX|ASM)_FLAGS\w*|SATURN_TOOLCHAIN|SATURN_JANUS_TREE)$")


def _same_path(a, b):
	return os.path.normcase(os.path.realpath(a)) == os.path.normcase(os.path.realpath(b))


def _changes_janus(options, entries):
	"""Whether the configure line gives Janus another sdk, toolchain file or JANUS_ENTRIES value than the tree's:
	crash.py builds against an older sdk, and its Janus is that sdk's."""
	options = [str(option) for option in options]
	for i, option in enumerate(options):
		if option == "--toolchain" and i + 1 < len(options):
			if not _same_path(options[i + 1], entries.get("CMAKE_TOOLCHAIN_FILE", "")):
				return True
			continue
		match = re.match(r"^-D([A-Za-z_]\w*)(:\w+)?=(.*)$", option)
		if not match:
			continue
		name, value = match.group(1), match.group(3)
		if name == "SATURN_SDK":
			if not _same_path(value, entries.get("CMAKE_HOME_DIRECTORY", "")):
				return True
		elif JANUS_ENTRIES.match(name) and value != entries.get(name, ""):
			return True
	return False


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


def janus_args(tree, options=()):
	"""The configure options that give a check's own project the reference tree's Janus (#622): -DSATURN_JANUS_TREE,
	after building the tree's janus_stage under its lock, so that a Janus source changed since is compiled again, or
	the build fails and so does the check (JanusError). [] where the check builds its own: SATURN_JANUS_TREE=off in
	the environment, a tree of a generator with several configurations, a tree that holds no Janus (an installed
	one's), or options (the check's own configure line, or its -D options) that give Janus another value than the
	tree's (JANUS_ENTRIES). The same tree is built once a process: the threads of one test wait for the first build
	and then link it."""
	if os.environ.get(JANUS_ENV, "").lower() == JANUS_OFF:
		return []
	tree = Path(tree).resolve()
	entries = _read_cache(tree)
	if entries.get("CMAKE_CONFIGURATION_TYPES") or "SATURN_JANUS_STAGE" not in entries:
		return []
	if _changes_janus(options, entries):
		return []
	if entries.get("SATURN_JANUS_TREE"):
		# A tree that links another one's Janus: that one's is the one to build and link.
		return janus_args(entries["SATURN_JANUS_TREE"], options)
	key = os.path.normcase(str(tree))
	with lock(tree):
		if key not in _janus_built:
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			cmd = [cmake, "--build", str(tree), "--target", "janus_stage"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				raise JanusError("the tree's Janus didn't build (#622): %s: exit %d\n%s" % (" ".join(cmd), r.returncode,
					(r.stdout + r.stderr)[-4000:]))
			_janus_built.add(key)
	return ["-DSATURN_JANUS_TREE=%s" % tree.as_posix()]


_janus_built = set()
