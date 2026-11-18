"""
Name:         clangd_test.py
Description:  clangd understands a project made by janus new: no errors in its code nor in Janus's headers,
              GCC's types, completion and hover, all through the project's .clangd alone.
Version:      0.1.0
Created:      18-11-2026
Modified:     18-11-2026
Author:       Sebastian Toyos

Why GCC is run on types.c too: the facts it asserts were measured from sh2eb-elf-gcc, and the compiler is
the reference, not clangd's agreement with them. broken.c is the control: a count of 0 errors means
something only if the same reading counts the errors of a broken file.
"""

import sys
import os
import re
import json
import subprocess
import shlex
import queue
import threading
import time
from pathlib import Path
from urllib.parse import unquote

TIMEOUT = 60

# The files the test writes into the project, deleted by the entry point however main() ends.
TEMP_FILES = []


def normalize_uri(uri):
	"""Normalize a file URI for comparison: percent-decode and lowercase on Windows."""
	decoded = unquote(uri)
	if sys.platform == "win32":
		return decoded.lower()
	return decoded


def main():
	if len(sys.argv) != 4:
		print("Usage: clangd_test.py <clangd> <janus prefix> <project>", file=sys.stderr)
		return 2

	clangd = sys.argv[1]
	prefix = Path(sys.argv[2])
	project = Path(sys.argv[3])

	if not project.is_dir():
		print(f"FAIL project: {project} is not a directory", file=sys.stderr)
		return 2

	compile_db_path = project / "build" / "saturn" / "compile_commands.json"
	if not compile_db_path.is_file():
		print(f"FAIL project: compile_commands.json not found", file=sys.stderr)
		return 2

	try:
		compile_db = json.loads(compile_db_path.read_text(encoding="utf-8"))
	except Exception as e:
		print(f"FAIL project: cannot read compile_commands.json: {e}", file=sys.stderr)
		return 2

	# Resolve main.c's path from the compile database.
	main_entry = None
	for entry in compile_db:
		f = entry.get("file", "")
		if f == "main.c" or f.endswith("/main.c") or f.endswith("\\main.c"):
			main_entry = entry
			break

	if main_entry is None:
		print("FAIL project: main.c not found in compile_commands.json", file=sys.stderr)
		return 2

	main_abs = (Path(main_entry["directory"]) / main_entry["file"]).resolve()
	if not main_abs.is_file():
		print(f"FAIL main.c: resolved path {main_abs} does not exist", file=sys.stderr)
		return 2

	results = []
	temp_files = TEMP_FILES

	# ---- Part 1: clangd --check ----

	def run_clangd_check(file_path):
		"""Run clangd --check on file_path with the project as cwd; return (count, why)."""
		cmd = [clangd, f"--check={file_path}", "--check-locations=false"]
		try:
			proc = subprocess.run(cmd, cwd=str(project), capture_output=True, timeout=TIMEOUT)
			output = proc.stdout.decode("utf-8", errors="replace") + proc.stderr.decode("utf-8", errors="replace")
			match = re.search(r"All checks completed, (\d+) errors", output)
			if not match:
				return (None, "no 'All checks completed' line")
			return (int(match.group(1)), None)
		except Exception as e:
			return (None, str(e))

	# 1. main.c (already in the project)
	count, why = run_clangd_check(str(main_abs))
	if count == 0:
		results.append(("ok", "main.c"))
	elif count is None:
		results.append(("FAIL", f"main.c: {why}"))
	else:
		results.append(("FAIL", f"main.c: {count} errors"))

	# 2. all_headers.c
	headers_dir = prefix / "sh2eb-elf" / "include"
	header_files = []
	if headers_dir.is_dir():
		for p in headers_dir.rglob("*.h"):
			rel = p.relative_to(headers_dir)
			rel_str = str(rel).replace(os.sep, "/")
			if rel_str in ("intellisense.h", "janus-clangd.h"):
				continue
			header_files.append(rel_str)
	header_files.sort()

	all_headers_content = "#include <janus.h>\n"
	for h in header_files:
		all_headers_content += f"#include <{h}>\n"

	all_headers_path = project / "all_headers.c"
	all_headers_path.write_text(all_headers_content, encoding="utf-8")
	temp_files.append(all_headers_path)

	count, why = run_clangd_check(str(all_headers_path))
	if count == 0:
		results.append(("ok", "all_headers.c"))
	elif count is None:
		results.append(("FAIL", f"all_headers.c: {why}"))
	else:
		results.append(("FAIL", f"all_headers.c: {count} errors"))

	# 3. types.c
	types_content = (
		"#include <stdint.h>\n"
		"#include <stddef.h>\n"
		"_Static_assert(sizeof(long double) == 8, \"long double is 64-bit\");\n"
		"_Static_assert(_Alignof(long long) == 4 && _Alignof(double) == 4, \"long long and double align to 4\");\n"
		"_Static_assert(sizeof(struct { char c; long long x; }) == 12, \"a struct with a long long\");\n"
		"_Static_assert(sizeof(void *) == 4 && sizeof(long) == 4 && sizeof(size_t) == 4, \"32-bit\");\n"
		"_Static_assert(_Generic((int32_t)0, long: 1, default: 0), \"int32_t is long\");\n"
		"_Static_assert(_Generic((uint32_t)0, unsigned long: 1, default: 0), \"uint32_t is unsigned long\");\n"
		"_Static_assert(_Generic((int_fast8_t)0, int: 1, default: 0), \"int_fast8_t is int\");\n"
		"_Static_assert(_Generic((int_fast16_t)0, int: 1, default: 0), \"int_fast16_t is int\");\n"
		"#if __BYTE_ORDER__ != __ORDER_BIG_ENDIAN__\n"
		"#error \"the SH-2 is big-endian\"\n"
		"#endif\n"
		"#if !defined(__SH2__) || !defined(__sh__) || defined(__i386__)\n"
		"#error \"the SH-2's macros, not i386's\"\n"
		"#endif\n"
	)
	types_path = project / "types.c"
	types_path.write_text(types_content, encoding="utf-8")
	temp_files.append(types_path)

	count, why = run_clangd_check(str(types_path))
	if count == 0:
		results.append(("ok", "types.c"))
	elif count is None:
		results.append(("FAIL", f"types.c: {why}"))
	else:
		results.append(("FAIL", f"types.c: {count} errors"))

	# 4. broken.c (the control)
	broken_content = "void f() {\n\tint x = ;\n\tundeclared_function(1);\n}\n"
	broken_path = project / "broken.c"
	broken_path.write_text(broken_content, encoding="utf-8")
	temp_files.append(broken_path)

	count, why = run_clangd_check(str(broken_path))
	if count is not None and count >= 1:
		results.append(("ok", "broken.c"))
	elif count is None:
		results.append(("FAIL", f"broken.c: {why}"))
	else:
		results.append(("FAIL", f"broken.c: expected >=1 errors, got {count}"))

	# ---- Part 2: GCC oracle for types.c ----
	# Must be done while types.c still exists.

	if "command" in main_entry:
		command = main_entry["command"]
		if sys.platform == "win32":
			args = shlex.split(command, posix=False)
			# CMake on Windows quotes only args with spaces; strip one pair of surrounding quotes.
			args = [a[1:-1] if len(a) >= 2 and a[0] == '"' and a[-1] == '"' else a for a in args]
		else:
			args = shlex.split(command)
	elif "arguments" in main_entry:
		args = list(main_entry["arguments"])
	else:
		args = []

	# Drop -o <val> and -c <val>.
	filtered = []
	i = 0
	while i < len(args):
		if args[i] in ("-o", "-c") and i + 1 < len(args):
			i += 2
			continue
		filtered.append(args[i])
		i += 1

	gcc_cmd = filtered + ["-fsyntax-only", str(types_path)]
	workdir = main_entry.get("directory", str(project))

	try:
		proc = subprocess.run(gcc_cmd, cwd=workdir, capture_output=True, timeout=TIMEOUT)
		if proc.returncode == 0:
			results.append(("ok", "GCC types.c"))
		else:
			stderr = proc.stderr.decode("utf-8", errors="replace")
			results.append(("FAIL", f"GCC types.c: {stderr.strip()}"))
	except Exception as e:
		results.append(("FAIL", f"GCC types.c: {e}"))

	# Cleanup temp files (types.c is gone here, before LSP).
	for f in temp_files:
		if f.is_file():
			try:
				f.unlink()
			except OSError:
				pass

	# ---- Part 3: LSP over stdio ----

	try:
		lsp_proc = subprocess.Popen(
			[clangd, "--log=error", "--background-index=false", "--limit-results=0"],
			stdin=subprocess.PIPE,
			stdout=subprocess.PIPE,
			stderr=subprocess.DEVNULL,
			cwd=str(project),
		)
	except Exception as e:
		results.append(("FAIL", f"LSP: cannot start clangd: {e}"))
		return finalize(results)

	msg_q = queue.Queue()


	def reader_thread():
		while True:
			# Read header lines until the empty line separating headers from body.
			headers = []
			while True:
				line = lsp_proc.stdout.readline()
				if not line:
					return
				line = line.decode("utf-8", errors="replace")
				if line in ("\r\n", "\n", ""):
					break
				headers.append(line)

			content_length = 0
			for h in headers:
				if h.lower().startswith("content-length:"):
					content_length = int(h.split(":", 1)[1].strip())
					break

			# Read exactly content_length bytes for the body.
			body = b""
			while len(body) < content_length:
				chunk = lsp_proc.stdout.read(content_length - len(body))
				if not chunk:
					return
				body += chunk

			try:
				msg_q.put(json.loads(body.decode("utf-8")))
			except Exception:
				pass

	t = threading.Thread(target=reader_thread, daemon=True)
	t.start()

	def send_lsp(msg):
		data = json.dumps(msg).encode("utf-8")
		frame = f"Content-Length: {len(data)}\r\n\r\n".encode("utf-8") + data
		lsp_proc.stdin.write(frame)
		lsp_proc.stdin.flush()

	def wait_response(expected_id, timeout=TIMEOUT):
		deadline = time.time() + timeout
		while time.time() < deadline:
			try:
				msg = msg_q.get(timeout=1)
			except queue.Empty:
				continue
			if "id" in msg and "method" not in msg:
				if msg["id"] == expected_id:
					return msg
			elif "method" in msg and "id" in msg:
				# Server request: answer with null result.
				send_lsp({"jsonrpc": "2.0", "id": msg["id"], "result": None})
		return None

	def wait_notification(method, timeout=TIMEOUT, uri_filter=None, version_filter=None):
		"""
		Wait for a notification with the given method.
		uri_filter: only accept notifications whose params.uri matches (normalized).
		version_filter: only accept notifications whose params.version equals this,
			or whose version is absent (clangd omits it to mean "latest").
		"""
		deadline = time.time() + timeout
		while time.time() < deadline:
			try:
				msg = msg_q.get(timeout=1)
			except queue.Empty:
				continue
			if "method" in msg and "id" not in msg:
				if msg["method"] == method:
					params = msg.get("params", {})
					if uri_filter is not None:
						notif_uri = params.get("uri", "")
						if normalize_uri(notif_uri) != normalize_uri(uri_filter):
							continue
					if version_filter is not None:
						notif_version = params.get("version")
						# Absent version means "latest"; accept it.
						if notif_version is not None and notif_version != version_filter:
							continue
					return msg
			elif "method" in msg and "id" in msg:
				# Server request: answer with null result.
				send_lsp({"jsonrpc": "2.0", "id": msg["id"], "result": None})
		return None

	# initialize
	send_lsp({
		"jsonrpc": "2.0",
		"id": 1,
		"method": "initialize",
		"params": {
			"processId": os.getpid(),
			"rootUri": project.resolve().as_uri(),
			"capabilities": {
				"textDocument": {
					"completion": {
						"completionItem": {"snippetSupport": False}
					},
					"hover": {
						"contentFormat": ["plaintext"]
					}
				}
			}
		}
	})

	resp = wait_response(1)
	if resp is None:
		results.append(("FAIL", "LSP initialize: no response"))
	else:
		send_lsp({"jsonrpc": "2.0", "method": "initialized", "params": {}})

		main_uri = main_abs.as_uri()
		main_text = main_abs.read_text(encoding="utf-8")

		# 1. didOpen + publishDiagnostics
		send_lsp({
			"jsonrpc": "2.0",
			"method": "textDocument/didOpen",
			"params": {
				"textDocument": {
					"uri": main_uri,
					"languageId": "c",
					"version": 1,
					"text": main_text
				}
			}
		})

		# Wait for diagnostics specifically for main.c, skipping others.
		diag_msg = wait_notification("textDocument/publishDiagnostics", timeout=TIMEOUT, uri_filter=main_uri)
		if diag_msg is None:
			results.append(("FAIL", "LSP main.c diagnostics: no publishDiagnostics"))
		else:
			params = diag_msg.get("params", {})
			errs_found = [d for d in params.get("diagnostics", []) if d.get("severity") == 1]
			if errs_found:
				for d in errs_found:
					results.append(("FAIL", f"LSP main.c diagnostics: {d.get('message', '')}"))
			else:
				results.append(("ok", "LSP main.c diagnostics"))

			# 2. didChange: insert two lines after dbgio_init();
			lines = main_text.split("\n")
			insert_idx = None
			for li, line in enumerate(lines):
				if "dbgio_init();" in line:
					insert_idx = li + 1
					break

			if insert_idx is None:
				results.append(("FAIL", "LSP didChange: dbgio_init() not found in main.c"))
			else:
				new_lines = lines[:insert_idx] + [
					"\tvolatile uint16_t *tvmd = (volatile uint16_t *)VDP2(TVMD);",
					"\tvdp2_"
				] + lines[insert_idx:]
				new_text = "\n".join(new_lines)

				send_lsp({
					"jsonrpc": "2.0",
					"method": "textDocument/didChange",
					"params": {
						"textDocument": {"uri": main_uri, "version": 2},
						"contentChanges": [{"text": new_text}]
					}
				})

				# Wait for diagnostics for version 2 so clangd has the edited AST.
				diag_v2 = wait_notification("textDocument/publishDiagnostics", timeout=TIMEOUT, uri_filter=main_uri, version_filter=2)
				if diag_v2 is None:
					results.append(("FAIL", "LSP didChange: no publishDiagnostics for version 2"))

				# 3. Completion at end of the vdp2_ line.
				vdp2_line = insert_idx + 1
				vdp2_char = len("\tvdp2_")

				send_lsp({
					"jsonrpc": "2.0",
					"id": 2,
					"method": "textDocument/completion",
					"params": {
						"textDocument": {"uri": main_uri},
						"position": {"line": vdp2_line, "character": vdp2_char}
					}
				})

				resp = wait_response(2)
				if resp is None:
					results.append(("FAIL", "LSP completion: no response"))
				else:
					result = resp.get("result")
					if result is None:
						results.append(("FAIL", "LSP completion: null result"))
					else:
						items = result if isinstance(result, list) else result.get("items", [])
						labels = set()
						for item in items:
							label = item.get("label", "")
							# Strip leading whitespace and the U+2022 bullet clangd adds when an include is needed.
							label = label.lstrip()
							if label.startswith("\u2022"):
								label = label[1:]
							label = label.strip()
							paren = label.find("(")
							if paren != -1:
								label = label[:paren].strip()
							labels.add(label)
						expected = {"vdp2_tvmd_display_set", "vdp2_scrn_back_color_set", "vdp2_sync"}
						missing = expected - labels
						if missing:
							results.append(("FAIL", f"LSP completion: missing {sorted(missing)}"))
						else:
							results.append(("ok", "LSP completion"))

				# 4. Hover on TVMD inside VDP2(TVMD) — on the first inserted line.
				tvmd_line_text = "\tvolatile uint16_t *tvmd = (volatile uint16_t *)VDP2(TVMD);"
				tvmd_col = tvmd_line_text.index("TVMD")

				send_lsp({
					"jsonrpc": "2.0",
					"id": 3,
					"method": "textDocument/hover",
					"params": {
						"textDocument": {"uri": main_uri},
						"position": {"line": insert_idx, "character": tvmd_col}
					}
				})

				resp = wait_response(3)
				if resp is None:
					results.append(("FAIL", "LSP hover: no response"))
				else:
					result = resp.get("result")
					if result is None:
						results.append(("FAIL", f"LSP hover: null result at line {insert_idx}, char {tvmd_col} on text: '{tvmd_line_text}'"))
					else:
						contents = result.get("contents", "")
						if isinstance(contents, str):
							hover_text = contents
						elif isinstance(contents, dict):
							hover_text = contents.get("value", "")
						elif isinstance(contents, list):
							hover_text = " ".join(
								c.get("value", "") if isinstance(c, dict) else str(c)
								for c in contents
							)
						else:
							hover_text = str(contents)
						if "TVMD" in hover_text and "0x0000UL" in hover_text:
							results.append(("ok", "LSP hover"))
						else:
							results.append(("FAIL", f"LSP hover: missing TVMD or 0x0000UL in: {hover_text[:120]}"))

	# 5. shutdown + exit
	send_lsp({"jsonrpc": "2.0", "id": 4, "method": "shutdown", "params": None})
	wait_response(4, timeout=10)
	send_lsp({"jsonrpc": "2.0", "method": "exit", "params": None})

	try:
		lsp_proc.wait(timeout=10)
	except subprocess.TimeoutExpired:
		lsp_proc.kill()
		lsp_proc.wait()

	return finalize(results)


def finalize(results):
	failures = 0
	for status, what in results:
		if status == "ok":
			print(f"ok   {what}")
		else:
			failures += 1
			print(f"FAIL {what}")
	if failures == 0:
		print("clangd_test: all checks pass")
		return 0
	print(f"{failures} failures")
	return 1


if __name__ == "__main__":
	try:
		code = main()
	finally:
		for f in TEMP_FILES:
			try:
				f.unlink()
			except OSError:
				pass
	sys.exit(code)
