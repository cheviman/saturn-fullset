# Name:         pieces.py
# Description:  A test's independent pieces in threads (#612): its discs, scenarios and controls run at once, at most
#               JOBS_MAX of them, each piece's printed output held and printed whole in the input order, so a run with
#               threads prints what a run with one thread prints, byte for byte, but for the lines of elapsed time
#               (TIME_PREFIX). capture() is contextlib.redirect_stdout's job for one thread.
# Version:      0.1.1
# Created:      09-12-2026
# Modified:     01-01-2027 (0.1.1: JANUS_TEST_JOBS, for a machine that is the tests' alone)
# Author:       Sebastian Toyos

import concurrent.futures
import contextlib
import os
import sys
import threading
import time

# At most half of the machine's logical cores, and never more than 16 (the rule for this machine's Python tools,
# 08-12-2026): a piece is mostly an emulator or a compiler, a process of its own beside the thread that waits on it,
# and other jobs share the machine.
JOBS_MAX = 16

# A machine that does nothing but the tests says here how many pieces it runs at once (sdk.yml, GitHub's runners). Half
# the cores there is 1 on a Mac of 3: sgl_list's controls took 6159 s one by one, and the next run passed the 7200 s a
# check may take.
JOBS_VARIABLE = "JANUS_TEST_JOBS"

# Every line that prints elapsed time starts with this. They are the only lines in which a run with threads and a run
# with one thread differ (#612's Done when): a comparison drops them first (same_output()).
TIME_PREFIX = "time: "


def default_jobs():
	"""JOBS_VARIABLE's number, at most JOBS_MAX; without it half the logical cores, at least 1 and at most JOBS_MAX: 16
	on this machine's 32, 2 on a Mac with 4."""
	said = os.environ.get(JOBS_VARIABLE)
	if said:
		if not said.isdecimal() or int(said) < 1:
			raise SystemExit("%s: %r isn't a number of pieces, 1 or more" % (JOBS_VARIABLE, said))
		return min(JOBS_MAX, int(said))
	return max(1, min(JOBS_MAX, (os.cpu_count() or 2) // 2))


def add_jobs_arg(parser):
	"""The --jobs option every test that runs its pieces here takes."""
	parser.add_argument("--jobs", type=int, default=default_jobs(), metavar="N",
		help="run at most N of the test's pieces at once, in threads (default %d: half the logical cores, at most %d);"
		" 1 runs them one after another, as before #612" % (default_jobs(), JOBS_MAX))


# The record of the piece the current thread runs: what it writes on stdout and stderr, in order, until it is printed.
_local = threading.local()
_install_lock = threading.Lock()


class _Record:
	"""What one piece wrote, each write with its stream, so that printing it later interleaves stdout and stderr as
	the piece did."""

	def __init__(self):
		self.writes = []

	def write(self, stream, text):
		self.writes.append((stream, text))

	def replay(self):
		for stream, text in self.writes:
			(sys.stdout if stream == "stdout" else sys.stderr).write(text)
		sys.stdout.flush()
		sys.stderr.flush()


class _TextRecord:
	"""capture()'s record: both streams into one text, as redirect_stdout and redirect_stderr to one StringIO."""

	def __init__(self, text):
		self.text = text

	def write(self, stream, text):
		self.text.write(text)


class _Stream:
	"""sys.stdout and sys.stderr once a test runs pieces: a thread with a record writes into it, any other into the
	stream this one replaced. Replacing sys.stdout per piece, as contextlib.redirect_stdout does, would take every
	thread's output at once: sys.stdout is one for the whole process."""

	def __init__(self, name, real):
		self._name = name
		self._real = real

	def write(self, text):
		record = getattr(_local, "record", None)
		if record is None:
			return self._real.write(text)
		record.write(self._name, text)
		return len(text)

	def flush(self):
		if getattr(_local, "record", None) is None:
			self._real.flush()

	def __getattr__(self, name):
		return getattr(self._real, name)


def _install():
	with _install_lock:
		if not isinstance(sys.stdout, _Stream):
			sys.stdout = _Stream("stdout", sys.stdout)
		if not isinstance(sys.stderr, _Stream):
			sys.stderr = _Stream("stderr", sys.stderr)


@contextlib.contextmanager
def capture(text):
	"""What the current thread prints, on stdout and on stderr, goes into text (an io.StringIO) while inside, and no
	other thread's. contextlib.redirect_stdout(text) with redirect_stderr(text) did it for a test run in one thread."""
	_install()
	before = getattr(_local, "record", None)
	_local.record = _TextRecord(text)
	try:
		yield text
	finally:
		_local.record = before


class Stop(Exception):
	"""A piece that ends the whole test, as a return out of the loop ended it: run() raises it once the pieces before
	it and the piece itself have printed, and the test returns code. The pieces after it print nothing."""

	def __init__(self, code):
		super().__init__(code)
		self.code = code


def time_line(label, count, jobs, seconds):
	"""The elapsed-time line a stage prints."""
	return "%s%s: %d piece%s, %d thread%s, %.1f s" % (TIME_PREFIX, label, count, "" if count == 1 else "s",
		jobs, "" if jobs == 1 else "s", seconds)


def run(label, pieces, work, jobs):
	"""work(piece) for each piece, at most jobs of them at once in threads; returns their results in the input order.

	What a piece prints is held and printed whole once every piece before it has been printed, so the output is the
	one a loop over the pieces prints, whichever thread ends first. A piece that raises (sys.exit's SystemExit too)
	has its output printed after the pieces before it, and then its exception goes on, as in the loop; the pieces
	after it are not printed and those not started are not run. Each piece's own files are its own: two pieces never
	write the same file. Then one line of elapsed time for the stage (time_line)."""
	pieces = list(pieces)
	jobs = max(1, min(jobs, len(pieces) or 1))
	start = time.monotonic()
	if jobs == 1:
		results = [work(piece) for piece in pieces]
	else:
		_install()
		records = [_Record() for _ in pieces]

		def one(index):
			before = getattr(_local, "record", None)
			_local.record = records[index]
			try:
				return work(pieces[index])
			finally:
				_local.record = before

		pool = concurrent.futures.ThreadPoolExecutor(max_workers=jobs)
		futures = [pool.submit(one, index) for index in range(len(pieces))]
		results = []
		try:
			for index, future in enumerate(futures):
				error = future.exception()
				records[index].replay()
				if error is not None:
					raise error
				results.append(future.result())
		finally:
			pool.shutdown(wait=True, cancel_futures=True)
	print(time_line(label, len(pieces), jobs, time.monotonic() - start), flush=True)
	return results


def same_output(a, b):
	"""Two runs' outputs compared without their elapsed-time lines: (True, None) or (False, the first line that
	differs, as (line number, a's, b's))."""
	keep = lambda text: [l for l in text.splitlines() if not l.startswith(TIME_PREFIX)]
	la, lb = keep(a), keep(b)
	for n, (x, y) in enumerate(zip(la, lb), 1):
		if x != y:
			return False, (n, x, y)
	if len(la) != len(lb):
		n = min(len(la), len(lb)) + 1
		return False, (n, la[n - 1] if n <= len(la) else None, lb[n - 1] if n <= len(lb) else None)
	return True, None
