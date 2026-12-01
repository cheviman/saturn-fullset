"""
    Name:         memory_limit.py
    Description:  Runs a command that may take no more than so many megabytes of memory: for a test that gives a
                  program a file made to have it take the machine's (#371, tools/tests/satasset_qoa.py).
    Version:      0.1.0
    Created:      30-11-2026
    Modified:     30-11-2026
    Author:       Sebastian Toyos

    Usage: memory_limit.py <megabytes> <command> [argument...]
    Exit: the command's own, or 3 when this system can't hold the limit, and then the command is not run.

    The limit is this process's own before the command starts, and what it starts is born with it, so there is no
    moment without it: on Windows a job object whose processes may commit that much each, and that ends them all when
    this process ends (so a caller that stops this one at its time limit leaves nothing running); elsewhere the
    address space limit (RLIMIT_AS), and the command takes this process's place. A command past the limit is told
    there is no memory: malloc gives NULL.
"""

import os
import subprocess
import sys

NO_LIMIT = 3
BYTES_A_MB = 1 << 20

# JOBOBJECT_EXTENDED_LIMIT_INFORMATION's class, and the limits asked for (Windows's winnt.h).
JOB_OBJECT_EXTENDED_LIMIT_INFORMATION = 9
JOB_OBJECT_LIMIT_PROCESS_MEMORY = 0x0100
JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE = 0x2000


def _windows_limit(size):
	"""Puts this process in a job with the limit. The job's handle stays open until this process ends."""
	import ctypes
	from ctypes import wintypes

	class Basic(ctypes.Structure):
		_fields_ = [("PerProcessUserTimeLimit", ctypes.c_int64), ("PerJobUserTimeLimit", ctypes.c_int64),
			("LimitFlags", wintypes.DWORD), ("MinimumWorkingSetSize", ctypes.c_size_t),
			("MaximumWorkingSetSize", ctypes.c_size_t), ("ActiveProcessLimit", wintypes.DWORD),
			("Affinity", ctypes.c_size_t), ("PriorityClass", wintypes.DWORD), ("SchedulingClass", wintypes.DWORD)]

	class Extended(ctypes.Structure):
		_fields_ = [("Basic", Basic), ("IoInfo", ctypes.c_uint64 * 6), ("ProcessMemoryLimit", ctypes.c_size_t),
			("JobMemoryLimit", ctypes.c_size_t), ("PeakProcessMemoryUsed", ctypes.c_size_t),
			("PeakJobMemoryUsed", ctypes.c_size_t)]

	kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
	kernel32.CreateJobObjectW.restype = wintypes.HANDLE
	kernel32.CreateJobObjectW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR]
	kernel32.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
	kernel32.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
	kernel32.GetCurrentProcess.restype = wintypes.HANDLE

	info = Extended()
	info.Basic.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
	info.ProcessMemoryLimit = size
	job = kernel32.CreateJobObjectW(None, None)
	if not job or not kernel32.SetInformationJobObject(job, JOB_OBJECT_EXTENDED_LIMIT_INFORMATION,
			ctypes.byref(info), ctypes.sizeof(info)) \
			or not kernel32.AssignProcessToJobObject(job, kernel32.GetCurrentProcess()):
		raise OSError(ctypes.get_last_error(), "no job object with a memory limit")


def main():
	if len(sys.argv) < 3 or not sys.argv[1].isdigit():
		print("usage: memory_limit.py <megabytes> <command> [argument...]", file=sys.stderr)
		return 2
	size = int(sys.argv[1]) * BYTES_A_MB
	command = sys.argv[2:]
	try:
		if os.name == "nt":
			_windows_limit(size)
		else:
			import resource
			resource.setrlimit(resource.RLIMIT_AS, (size, size))
	except (OSError, ValueError, AttributeError) as e:
		# macOS has RLIMIT_AS in its headers and may refuse to set it.
		print(f"memory_limit: this system can't hold the limit: {e}", file=sys.stderr)
		return NO_LIMIT
	if os.name == "nt":
		return subprocess.run(command).returncode
	os.execvp(command[0], command)


if __name__ == "__main__":
	sys.exit(main())
