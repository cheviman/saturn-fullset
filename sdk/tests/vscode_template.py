#!/usr/bin/env python3
"""
Name:         vscode_template.py
Description:  A project made by an installed Janus's janus new, driven through its VS Code files as VS Code drives it
              (#45): the build task builds, the run task's frame is the template's expected one, F5's debug server
              and gdb stop at main and at a breakpoint in main.c and kill ends the headless with 0, the MCP server
              of .mcp.json lists the headless's tools, and the extension's hover on VDP2 registers shows what their
              header says.
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

    py sdk/tests/vscode_template.py <installed Janus> <emulator.ini> [--keep <folder>]

Without VS Code: each step runs the commands the project's .vscode files and .mcp.json give, with their variables
resolved as VS Code resolves them (${workspaceFolder}, ${config:...}), and gdb gets the MI commands the C/C++
extension's adapter sends for a launch with miDebuggerServerAddress (-target-select remote, -break-insert -f,
-exec-continue). The hover is the extension's own code (share/janus/vscode/extension/docs.js) run with node, which
NODE in the environment names (default: the one on PATH); its reference is the header's own comment, and the control
is that one register's hover doesn't carry the other's.

The emulator.ini is janus check's (the template's CMakeLists.txt), given to every process as JANUS_EMULATOR_INI.
CMAKE in the environment picks the cmake to run and replaces the setting janus.cmake, as a user's setting would.
"""

import json
import os
import queue
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import buildlog

# The line the launch's second breakpoint goes to: the 1-based line of main.c that calls dbgio_init().
DBGIO_CALL = "dbgio_init();"
# Tools the saturn MCP server must list: #447's debugging core (emu/src/headless/mcp.cpp).
MCP_TOOLS = ("load", "run", "step", "add_breakpoint", "read_memory", "registers")
# The TERM gdb gets on Windows when the environment has none, until #711: one its startup survives (measured).
GDB_TERM_711 = "xterm"
# The registers the hover is asked about: one with its bits in the header, one without (docs/decisions.md, #45).
HOVER_NAMES = ("TVSTAT", "TVMD")
# libjanus's VDP2 register map in an install: the stage flattens scu/bus/b/vdp/vdp2 into janus/vdp2 (libjanus.cmake).
MAP_H = ("sh2eb-elf", "include", "janus", "vdp2", "map.h")
# The wait for the debug server when the launch names none (the launch's serverLaunchTimeout is the template's).
SERVER_LAUNCH_TIMEOUT = 60.0
# How long the two continues take, and how long a kill takes to end the headless.
STOP_TIMEOUT = 120.0
WAIT_TIMEOUT = 30.0


def run(cmd, cwd, env=None):
	"""A command that must not write anywhere: the output goes to the pipes, as a test's own output does."""
	return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, env=env)


def fail(why):
	print(f"FAIL: {why}")
	return 1


def ok(what):
	print(f"vscode_template: {what} ok")


def strip_jsonc(text):
	"""The text without its // comments, outside string literals only: a string may hold "//" and a backslash escape,
	so the scanner walks the text and copies the strings as they are."""
	out = []
	i = 0
	n = len(text)
	while i < n:
		c = text[i]
		if c == '"':
			j = i + 1
			while j < n:
				if text[j] == "\\":
					j += 2
					continue
				if text[j] == '"':
					j += 1
					break
				j += 1
			out.append(text[i:j])
			i = j
			continue
		if c == "/" and i + 1 < n and text[i + 1] == "/":
			while i < n and text[i] != "\n":
				i += 1
			continue
		out.append(c)
		i += 1
	return "".join(text[i] for i in range(len(text))) if False else "".join(out)


def load_jsonc(path):
	"""A .vscode file: comments are not JSON, so they go before json.loads."""
	with open(path, encoding="utf-8") as f:
		return json.loads(strip_jsonc(f.read()))


def load_json(path):
	"""A plain JSON file, .mcp.json."""
	with open(path, encoding="utf-8") as f:
		return json.loads(f.read())


def resolve(value, settings, project):
	"""A task's or a launch's string with its variables replaced: ${workspaceFolder} is the project folder and
	${config:NAME} the setting NAME. Lists and dicts are walked, so a whole configuration comes back resolved."""
	if isinstance(value, str):
		value = value.replace("${workspaceFolder}", str(project))
		return re.sub(r"\$\{config:([^}]*)\}", lambda m: str(settings.get(m.group(1), "")), value)
	if isinstance(value, list):
		return [resolve(v, settings, project) for v in value]
	if isinstance(value, dict):
		return {k: resolve(v, settings, project) for k, v in value.items()}
	return value


def _task_by_label(tasks):
	"""The tasks of a tasks.json by their label: the file holds a list, and a task without a label has none."""
	out = {}
	for task in tasks:
		if isinstance(task, dict) and "label" in task:
			out[task["label"]] = task
	return out


_RUNNING = set()


def _depends_on(task):
	"""The labels a task waits for: dependsOn is a label, a list of labels, or a list of objects with a label."""
	dep = task.get("dependsOn", [])
	if isinstance(dep, str):
		return [dep]
	out = []
	for d in dep:
		out.append(d["label"] if isinstance(d, dict) else d)
	return out


def run_task(label, tasks, settings, project, env):
	"""One task the way VS Code runs it: its dependsOn first, recursively and in order, then the task itself. A
	task's type is process, so command + args is the command line, options.cwd the folder it runs in."""
	if label in _RUNNING:
		return fail(f"the task {label} depends on itself")
	_RUNNING.add(label)
	try:
		for dep in _depends_on(tasks.get(label, {})):
			r = run_task(dep, tasks, settings, project, env)
			if r is not None:
				return r
		task = tasks.get(label)
		if task is None:
			return fail(f"tasks.json has no task labelled {label}")
		cmd = resolve([task["command"]] + list(task.get("args", [])), settings, project)
		cwd = task.get("options", {}).get("cwd")
		cwd = resolve(cwd, settings, project) if cwd else None
		r = run(cmd, Path(cwd) if cwd else project, env)
		if r.returncode:
			return fail(buildlog.command_failure(cmd, r))
		return None
	finally:
		_RUNNING.discard(label)


def read_lines(pipe, out, stop):
	"""A reader thread: the lines a pipe gives, in order, in a queue; the thread ends when the pipe ends or stop is
	set, so a join after a terminate does not wait for a process that never writes again."""
	try:
		for line in iter(pipe.readline, ""):
			out.put(line)
			if stop.is_set():
				break
	except (ValueError, OSError):
		pass
	finally:
		out.put(None)
		pipe.close()


def wait_line(out, pred, timeout, what):
	"""The first line of the queue the predicate takes, or None when the timeout goes by or the reader ended."""
	deadline = time.monotonic() + timeout
	while True:
		left = deadline - time.monotonic()
		if left <= 0:
			return None
		try:
			line = out.get(timeout=min(left, 0.5))
		except queue.Empty:
			continue
		if line is None:
			return None
		if pred(line):
			return line


def main():
	args = sys.argv[1:]
	keep = None
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	if len(args) != 2:
		print(f"usage: {sys.argv[0]} <installed Janus> <emulator.ini> [--keep <folder>]")
		return 2

	prefix = Path(args[0]).resolve()
	ini = Path(args[1]).resolve()
	janus = prefix / "bin" / ("janus.exe" if os.name == "nt" else "janus")
	for path in (janus, ini):
		if not path.is_file():
			print(f"not found: {path}")
			return 1
	# Every process the script starts gets the ini the way janus check's config does.
	env = dict(os.environ)
	env["JANUS_EMULATOR_INI"] = str(ini)

	base = keep if keep else Path(tempfile.mkdtemp(prefix="vscode-template-"))
	base.mkdir(parents=True, exist_ok=True)
	project = base / "newgame"
	if project.exists():
		print(f"{project} already exists")
		return 1
	try:
		cmd = [str(janus), "new", str(project)]
		r = run(cmd, base, env)
		if r.returncode:
			return fail(buildlog.command_failure(cmd, r))
		ok("janus new")

		settings = load_jsonc(project / ".vscode" / "settings.json")
		tasks = load_jsonc(project / ".vscode" / "tasks.json")
		launch = load_jsonc(project / ".vscode" / "launch.json")
		if "CMAKE" in os.environ:
			# A user's setting: the cmake the environment picks replaces the one the template names.
			settings["janus.cmake"] = os.environ["CMAKE"]
		ok("the .vscode files load")

		by_label = _task_by_label(tasks.get("tasks", []))
		r = run_task("Janus: build", by_label, settings, project, env)
		if r is not None:
			return r
		for path in (project / "build" / "saturn-debug" / "newgame.elf",
				project / "build" / "saturn" / "compile_commands.json"):
			if not path.is_file():
				return fail(f"the build task did not write {path}")
		ok("Janus: build")

		r = run_task("Janus: run in the emulator", by_label, settings, project, env)
		if r is not None:
			return r
		cmd = [str(janus), "framecheck", "check/expected.json", "build/run/frame.png"]
		r = run(cmd, project, env)
		if r.returncode:
			return fail(buildlog.command_failure(cmd, r))
		ok("Janus: run in the emulator, and framecheck accepts the frame")

		r = debug_session(launch, settings, project, env)
		if r is not None:
			return r

		r = mcp_session(project, env)
		if r is not None:
			return r

		r = hover_session(prefix, project, env)
		if r is not None:
			return r
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


def debug_session(launch, settings, project, env):
	"""Step 7: the launch configuration, the headless it debugs, and gdb over MI2."""
	cfg = None
	for c in launch.get("configurations", []):
		if c.get("name") == "Janus: debug in the emulator":
			cfg = c
	if cfg is None:
		return fail("launch.json has no configuration named Janus: debug in the emulator")
	cfg = resolve(cfg, settings, project)
	# A configuration may name a different gdb per platform.
	if os.name == "nt" and isinstance(cfg.get("windows"), dict):
		cfg = dict(cfg)
		cfg.update(cfg["windows"])
	server_path = cfg["debugServerPath"]
	# debugServerArgs is one string: shlex splits it, and on Windows the quotes around each argument are the
	# process's own, not shlex's.
	server_args = shlex.split(cfg["debugServerArgs"], posix=(os.name != "nt"))
	if os.name == "nt":
		server_args = [a.strip('"') for a in server_args]
	gdb_path = cfg["miDebuggerPath"]
	address = cfg["miDebuggerServerAddress"]
	# serverLaunchTimeout is in milliseconds, as the adapter reads it.
	timeout = cfg.get("serverLaunchTimeout")
	timeout = float(timeout) / 1000.0 if timeout else SERVER_LAUNCH_TIMEOUT
	server = subprocess.Popen([server_path] + server_args, cwd=project, env=env,
		stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
	gdb = None
	server_out = queue.Queue()
	gdb_out = queue.Queue()
	stop = threading.Event()
	# Both of the headless's streams go to the same queue: its status goes to whichever it writes, and a pipe left
	# unread fills and stops the headless where it is.
	threads = [threading.Thread(target=read_lines, args=(server.stderr, server_out, stop), daemon=True),
		threading.Thread(target=read_lines, args=(server.stdout, server_out, stop), daemon=True)]
	for t in threads:
		t.start()
	try:
		started = re.compile(cfg["serverStarted"])
		line = wait_line(server_out, lambda l: started.search(l) is not None, timeout, "serverStarted")
		if line is None:
			tail = [l for l in list(server_out.queue) if l.strip()][-10:]
			return fail(f"the debug server wrote no line matching {cfg['serverStarted']!r} within {timeout} s "
				f"(exit {server.poll()}, its last lines: {' | '.join(t.strip() for t in tail)})")
		gdb_env = env
		if os.name == "nt" and not env.get("TERM"):
			# //? #711: the toolchain's gdb on Windows dies at startup (0xC0000374) unless TERM names a terminal it
			# knows (xterm, vt100, #win32con); xterm is one of those. Remove when #711 is fixed.
			gdb_env = dict(env, TERM=GDB_TERM_711)
		gdb = subprocess.Popen([gdb_path, "--interpreter=mi2", "-nx", "-q"], cwd=project, env=gdb_env,
			stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
		# gdb's stderr goes to the same queue, so a failure shows what gdb said; no MI record starts as it does.
		for pipe in (gdb.stdout, gdb.stderr):
			threads.append(threading.Thread(target=read_lines, args=(pipe, gdb_out, stop), daemon=True))
			threads[-1].start()
		program = str(project / "build" / "saturn-debug" / "newgame.elf").replace("\\", "/")
		r = mi(gdb, gdb_out, f'-file-exec-and-symbols "{program}"', "^done", WAIT_TIMEOUT)
		if r is not None:
			return r
		r = mi(gdb, gdb_out, f"-target-select remote {address}", "^connected", WAIT_TIMEOUT)
		if r is not None:
			return r
		if cfg.get("stopAtEntry"):
			r = mi(gdb, gdb_out, "-break-insert -f main", "^done", WAIT_TIMEOUT)
			if r is not None:
				return r
		# The second breakpoint is where the program turns the debugger's output on: the line of main.c that has it.
		lines = (project / "main.c").read_text(encoding="utf-8").splitlines()
		n = next((i + 1 for i, l in enumerate(lines) if DBGIO_CALL in l), 0)
		if not n:
			return fail(f"main.c has no {DBGIO_CALL}")
		r = mi(gdb, gdb_out, f"-break-insert -f main.c:{n}", "^done", WAIT_TIMEOUT)
		if r is not None:
			return r
		r = mi(gdb, gdb_out, "-exec-continue", "^running", WAIT_TIMEOUT)
		if r is not None:
			return r
		stopped = wait_line(gdb_out, lambda l: l.startswith("*stopped"), STOP_TIMEOUT, "*stopped")
		if stopped is None:
			return fail("gdb did not stop within 120 s after the first continue")
		if 'reason="breakpoint-hit"' not in stopped or 'func="main"' not in stopped:
			return fail(f"the first stop is not main: {stopped}")
		ok("F5 stops at main")
		r = mi(gdb, gdb_out, "-exec-continue", "^running", WAIT_TIMEOUT)
		if r is not None:
			return r
		stopped = wait_line(gdb_out, lambda l: l.startswith("*stopped"), STOP_TIMEOUT, "*stopped")
		if stopped is None:
			return fail("gdb did not stop within 120 s after the second continue")
		if 'reason="breakpoint-hit"' not in stopped or f'line="{n}"' not in stopped:
			return fail(f"the second stop is not main.c:{n}: {stopped}")
		ok("breakpoint in main.c")
		r = mi(gdb, gdb_out, '-interpreter-exec console "kill"', "^done", WAIT_TIMEOUT)
		if r is not None:
			return r
		gdb.stdin.write("-gdb-exit\n")
		gdb.stdin.flush()
		gdb.stdin.close()
		gdb.wait(30)
		stop.set()
		for t in threads:
			t.join(5)
		try:
			code = server.wait(30)
		except subprocess.TimeoutExpired:
			return fail("the headless is still up 30 s after kill")
		if code != 0:
			return fail(f"the headless exited with {code} after kill")
		ok("kill ends the headless with 0")
		return None
	finally:
		stop.set()
		for p in (gdb, server):
			if p is not None and p.poll() is None:
				p.terminate()
				try:
					p.wait(10)
				except subprocess.TimeoutExpired:
					p.kill()


def mi(gdb, out, cmd, want, timeout):
	"""One MI command: the line gdb writes, then the result record that starts with want. A ^error is the failure."""
	gdb.stdin.write(cmd + "\n")
	gdb.stdin.flush()
	seen = []
	line = wait_line(out, lambda l: seen.append(l.strip()) or l.startswith("^done") or l.startswith("^error")
		or l.startswith(want), timeout, want)
	if line is None:
		return fail(f"gdb did not answer {cmd} with {want} within {timeout} s (exit {gdb.poll()}, "
			f"its last lines: {' | '.join(seen[-10:])})")
	if line.startswith("^error"):
		return fail(f"gdb said of {cmd}: {line}")
	return None


def mcp_session(project, env):
	"""Step 8: the saturn MCP server of .mcp.json, over newline-delimited JSON-RPC on its stdin and stdout."""
	mcp = load_json(project / ".mcp.json")
	server = mcp.get("mcpServers", {}).get("saturn")
	if server is None:
		return fail(".mcp.json has no server saturn")
	cmd = resolve([server["command"]] + list(server.get("args", [])), {}, project)
	p = subprocess.Popen(cmd, cwd=project, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
		stderr=subprocess.DEVNULL, text=True)
	out = queue.Queue()
	stop = threading.Event()
	t = threading.Thread(target=read_lines, args=(p.stdout, out, stop), daemon=True)
	t.start()
	try:
		msg, err = rpc(p, out, 1, "initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
			"clientInfo": {"name": "vscode_template", "version": "0.1.0"}}, WAIT_TIMEOUT)
		if err is not None:
			return err
		# The notification has no id: the server answers nothing with it.
		p.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n")
		p.stdin.flush()
		msg, err = rpc(p, out, 2, "tools/list", {}, WAIT_TIMEOUT)
		if err is not None:
			return err
		names = [tool.get("name") for tool in msg.get("result", {}).get("tools", [])]
		missing = [n for n in MCP_TOOLS if n not in names]
		if missing:
			return fail(f"the saturn server lists {names}, without {', '.join(missing)}")
		ok("the saturn MCP server lists its tools")
		return None
	finally:
		stop.set()
		try:
			p.stdin.close()
		except (OSError, ValueError):
			pass
		t.join(5)
		try:
			p.wait(30)
		except subprocess.TimeoutExpired:
			p.kill()


def rpc(p, out, id, method, params, timeout):
	"""A JSON-RPC request: (the response, None), or (None, the failure's exit code). The response is the one that
	carries the id, so the notifications and the server's own requests on the way are skipped."""
	p.stdin.write(json.dumps({"jsonrpc": "2.0", "id": id, "method": method, "params": params}) + "\n")
	p.stdin.flush()
	deadline = time.monotonic() + timeout
	while True:
		left = deadline - time.monotonic()
		if left <= 0:
			return None, fail(f"the server did not answer {method} within {timeout} s")
		try:
			line = out.get(timeout=min(left, 0.5))
		except queue.Empty:
			continue
		if line is None:
			return None, fail(f"the server closed its stdout while waiting for {method}")
		try:
			msg = json.loads(line)
		except json.JSONDecodeError:
			continue
		if msg.get("id") != id:
			# A server request has an id and a method: it waits for an answer, so it gets an empty one.
			if "method" in msg and "id" in msg:
				p.stdin.write(json.dumps({"jsonrpc": "2.0", "id": msg["id"], "result": None}) + "\n")
				p.stdin.flush()
			continue
		if "error" in msg:
			return None, fail(f"the server said of {method}: {msg['error']}")
		return msg, None


def brief_above(text, name):
	"""The @brief of the /// block right above #define name in a header, or None."""
	lines = text.splitlines()
	for i, line in enumerate(lines):
		if re.match(rf"\s*#\s*define\s+{name}\b", line):
			j = i - 1
			while j >= 0 and lines[j].lstrip().startswith("///"):
				m = re.match(r"\s*///\s*@brief\s+(.*)", lines[j])
				if m:
					return m.group(1).strip()
				j -= 1
			return None
	return None


def hover_session(prefix, project, env):
	"""Step 9: what the extension's hover shows on the registers, from its own code (docs.js) run by node, against
	the @brief their header gives them."""
	header = prefix.joinpath(*MAP_H)
	if not header.is_file():
		return fail(f"not found: {header}")
	text = header.read_text(encoding="utf-8")
	brief = {}
	for name in HOVER_NAMES:
		b = brief_above(text, name)
		if not b:
			return fail(f"{header} has no @brief above #define {name}")
		brief[name] = b
	check = prefix / "share" / "janus" / "vscode" / "extension" / "hover_check.js"
	if not check.is_file():
		return fail(f"not found: {check}")
	node = os.environ.get("NODE") or shutil.which("node")
	if not node:
		return fail("no node: the extension's hover is checked with node (NODE in the environment, or on PATH)")
	cmd = [node, str(check), str(prefix), *HOVER_NAMES]
	r = run(cmd, project, env)
	if r.returncode:
		return fail(buildlog.command_failure(cmd, r))
	shown = json.loads(r.stdout)
	for name in HOVER_NAMES:
		if not shown.get(name) or brief[name] not in shown[name]:
			return fail(f"the hover on {name} does not say {brief[name]!r}: {shown.get(name)!r}")
	# The control: a hover that said every register's text would pass the checks above.
	a, b = HOVER_NAMES
	if brief[b] in shown[a] or brief[a] in shown[b]:
		return fail(f"the hover on one register carries the other's text: {shown!r}")
	ok("the extension's hover on " + " and ".join(HOVER_NAMES))
	return None


if __name__ == "__main__":
	sys.exit(main())
