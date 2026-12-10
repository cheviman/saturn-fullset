# Name:         buildtree.py
# Description:  What the tests that build in a build tree they are given share (#612): one build at a time in that
#               tree, by a lock file inside it, held until what the build made has been read. build() takes it around
#               a cmake --build; lock() is for a test that reads what it built, or puts a disc back after a control.
# Version:      0.1.0
# Created:      09-12-2026
# Modified:     09-12-2026
# Author:       Sebastian Toyos

import contextlib
import os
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

