# Name:         buildlog.py
# Description:  The message a test prints when a configure or a build of its own project fails (#204): the command
#               and its exit code, the steps ninja says failed with the compiler's output under them, and the end of
#               the output. A build that fails at step 140 of 634 goes on with the steps already running, so the
#               last 4000 characters the tests printed before held those steps and not the failing one.
#               The failed steps go last, and the very last line names them: a runner that keeps only the
#               end of a test's output (#204's cjson.py stop of 27-11, cut to its last 15 lines) still
#               shows them.
# Version:      0.2.0
# Created:      26-11-2026
# Modified:     27-11-2026
# Author:       Sebastian Toyos

import re

# A step's progress line: ninja's default NINJA_STATUS, "[%f/%t] ". It ends the output of the failed step before it.
NINJA_PROGRESS = re.compile(r"^\[\d+/\d+\] ")

# How much of the end of each output the message keeps, as the tests printed before #204: the end says why ninja
# stopped, or holds a whole configure error.
TAIL_CHARS = 4000


def failed_steps(output):
	"""The steps a ninja build failed, in order: each its FAILED: line (newer ninja writes "FAILED: [code=1] target"),
	the command, and the compiler's output up to the next progress line, FAILED: line or ninja's own last lines. A
	configure's output, or another generator's, has none."""
	steps = []
	step = None
	for line in (output or "").splitlines():
		if line.startswith("FAILED: "):
			step = [line]
			steps.append(step)
		elif step is not None and (NINJA_PROGRESS.match(line) or line.startswith("ninja: ")):
			step = None
		elif step is not None:
			step.append(line)
	for step in steps:
		while step and not step[-1].strip():
			step.pop()
	return ["\n".join(step) for step in steps]


def failed_target(step):
	"""The target a failed step names: its FAILED: line without the prefix or newer ninja's "[code=N] "."""
	line = step.split("\n", 1)[0][len("FAILED: "):].strip()
	return re.sub(r"^\[code=-?\d+\] ", "", line)


def command_failure(cmd, r):
	"""The FAIL message for a configure or a build run with capture_output and text: the command and its exit code,
	the end of stdout and stderr, and then the failed steps when ninja printed any, with a last line naming them.
	The steps go after the tail, not before it, because a runner that keeps only the end of a test's output cut
	them off on 27-11 (cjson.py, the stop #204 looks for); the last line survives any cut that keeps one line."""
	stdout = r.stdout or ""
	stderr = r.stderr or ""
	parts = [f"FAIL: {' '.join(str(c) for c in cmd)} (exit {r.returncode})"]
	steps = failed_steps(stdout) + failed_steps(stderr)
	if steps:
		parts.append("The end of the output:")
	parts.append(stdout[-TAIL_CHARS:])
	parts.append(stderr[-TAIL_CHARS:])
	if steps:
		parts.append("The steps that failed:")
		parts.extend(steps)
		parts.append(f"FAILED (exit {r.returncode}): " + ", ".join(failed_target(step) for step in steps))
	return "\n".join(parts)
