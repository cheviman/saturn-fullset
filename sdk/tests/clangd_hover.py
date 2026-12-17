#!/usr/bin/env python3
"""
Name:         clangd_hover.py
Description:  What an editor shows on hover over every public function of an installed Janus (#44): clangd's hover,
              as VS Code's clangd extension asks for it, over each function the package's headers declare, read for
              a description, its parameters and an example.
Version:      0.1.0
Created:      17-12-2026
Modified:     17-12-2026
Author:       Sebastian Toyos

The functions are clangd's own list, not a reading of the headers: a file in the project includes every header the
package's MANIFEST.json gives to Janus, and workspace/symbol, over the index of that open file, lists each function
with the header that declares it. A second file names each one, and the hover is asked over that name, as a user's
mouse over a call. A hover passes when it holds:

- a description: a line of the comment's own text, beyond what clangd writes from the declaration;
- its parameters: every parameter's name in the comment's text (a function with none passes);
- an example: "Example" or a code block of the comment.

The control is a header of the test's own beside them: one function with no comment, and one with a description but
no parameter named and no example. Both must be found short in exactly those, or the reading proves nothing.

    py sdk/tests/clangd_hover.py <clangd> <installed Janus> <project> [--report <file>]

The project is a configured janus new project (cmake --preset saturn: its compile database). Exit 0 when every
function passes and the control fails as it must; 1 otherwise, with the list in the report.
"""

import json
import os
import queue
import re
import subprocess
import sys
import threading
import time
from collections import Counter, defaultdict
from pathlib import Path
from urllib.parse import unquote, urlparse

TIMEOUT = 120
PROBE = "hover_probe.c"
REFS = "hover_refs.c"
CONTROL_H = "hover_control.h"
# Not Janus's API: clangd's own configuration headers (the template's .clangd force-includes them).
SKIP_HEADERS = {"sh2eb-elf/include/intellisense.h", "sh2eb-elf/include/janus-clangd.h"}
LSP_FUNCTION = 12	# SymbolKind.Function (LSP 3.17)
C_TYPE_WORDS = {"char", "short", "int", "long", "signed", "unsigned", "float", "double", "void", "_Bool", "const",
	"volatile", "restrict"}

CONTROL_TEXT = """\
#ifndef HOVER_CONTROL_H
#define HOVER_CONTROL_H
int hover_control_bare(int count);

/**
 * Adds one to a count, and names nothing of its argument nor shows a use.
 */
int hover_control_short(int count);
#endif
"""
# What the control's two functions must be short of, exactly.
CONTROL_EXPECTED = {
	"hover_control_bare": {"description", "parameters", "example"},
	"hover_control_short": {"parameters", "example"},
}


def path_of(uri):
	p = unquote(urlparse(uri).path)
	if re.match(r"^/[A-Za-z]:", p):
		p = p[1:]
	return os.path.normcase(os.path.normpath(p))


class Lsp:
	"""clangd over stdio: requests answered by id, notifications kept by method."""

	def __init__(self, cmd, cwd):
		self.proc = subprocess.Popen(cmd, cwd=cwd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
			stderr=subprocess.DEVNULL)
		self.next_id = 1
		self.msgs = queue.Queue()
		threading.Thread(target=self._read, daemon=True).start()

	def _read(self):
		out = self.proc.stdout
		while True:
			length = None
			while True:
				line = out.readline()
				if not line:
					return
				line = line.decode("ascii", errors="replace").strip()
				if not line:
					break
				if line.lower().startswith("content-length:"):
					length = int(line.split(":", 1)[1])
			body = out.read(length or 0)
			try:
				self.msgs.put(json.loads(body.decode("utf-8")))
			except ValueError:
				pass

	def send(self, msg):
		data = json.dumps(msg).encode("utf-8")
		self.proc.stdin.write(b"Content-Length: %d\r\n\r\n" % len(data) + data)
		self.proc.stdin.flush()

	def notify(self, method, params):
		self.send({"jsonrpc": "2.0", "method": method, "params": params})

	def request(self, method, params):
		rid = self.next_id
		self.next_id += 1
		self.send({"jsonrpc": "2.0", "id": rid, "method": method, "params": params})
		return self.wait(lambda m: m.get("id") == rid and "method" not in m)

	def wait(self, match, timeout=TIMEOUT):
		deadline = time.time() + timeout
		while time.time() < deadline:
			try:
				msg = self.msgs.get(timeout=1)
			except queue.Empty:
				continue
			if "method" in msg and "id" in msg:	# a request of clangd's: answered empty
				self.send({"jsonrpc": "2.0", "id": msg["id"], "result": None})
				continue
			if match(msg):
				return msg
		return None

	def diagnostics(self, uri, version):
		want = path_of(uri)
		return self.wait(lambda m: m.get("method") == "textDocument/publishDiagnostics"
			and path_of(m["params"]["uri"]) == want and m["params"].get("version", version) == version)

	def close(self):
		try:
			self.request("shutdown", None)
			self.notify("exit", None)
			self.proc.wait(timeout=10)
		except Exception:
			self.proc.kill()


# ---- reading a hover ----

def hover_text(result):
	if not result:
		return ""
	contents = result.get("contents")
	if isinstance(contents, dict):
		return contents.get("value", "")
	if isinstance(contents, list):
		return "\n".join(c if isinstance(c, str) else c.get("value", "") for c in contents)
	return contents or ""


def declaration_block(lines):
	"""The first and last line of the fenced block clangd writes the declaration in: the block right after a rule
	("---"). clangd puts it last by default and first with CommentFormat: Doxygen; the comment's own examples come
	after a paragraph, not a rule."""
	prev = ""
	for i, line in enumerate(lines):
		s = line.strip()
		if s.startswith("```") and prev == "---":
			for j in range(i + 1, len(lines)):
				if lines[j].strip().startswith("```"):
					return i, j
		if s:
			prev = s
	return None


def comment_part(text, name):
	"""The hover's lines that come from the comment: without clangd's title and "provided by" line, the return and
	parameter lines it writes from the declaration, the declaration's code block, the section titles and the rules
	between them."""
	lines = text.splitlines()
	block = declaration_block(lines)
	if block:
		lines = lines[:block[0]] + lines[block[1] + 1:]
	kept = []
	for line in lines:
		s = line.strip()
		if s.startswith("### ") or s == "---" or s.startswith("\u2192 ") or s.startswith("-> ") or s == "Parameters:":
			continue
		# clangd's parameter list from the declaration: "- `int count`" with nothing after it; and the type alone,
		# "`int`", under Doxygen's "Returns" when the comment says nothing of it.
		if re.fullmatch(r"- `[^`]*`", s) or re.fullmatch(r"`[^`]*`", s):
			continue
		if s.startswith("provided by ") or s.startswith("Size:") or s.startswith("Offset:") or s.startswith("Type:"):
			continue
		kept.append(line)
	return "\n".join(kept).strip()


def parameters(text):
	"""The parameter names clangd lists from the declaration ("- `int count`", or "- `int count` – ...")."""
	names = []
	in_params = False
	for line in text.splitlines():
		s = line.strip()
		if s in ("Parameters:", "### Parameters"):	# the default format's, and CommentFormat: Doxygen's
			in_params = True
			continue
		if in_params:
			m = re.match(r"- `([^`]*)`", s)
			if not m:
				if s:
					in_params = False
				continue
			# "(aka ...)" is clangd's spelling of the type, always last, and may hold parentheses of its own.
			decl = re.sub(r"\s*\(aka .*$", "", m.group(1)).split("=")[0].strip()
			if decl in ("void", "..."):
				continue
			pointer = re.search(r"\(\s*\*\s*(?:const\s+)?([A-Za-z_]\w*)\s*\)", decl)	# void (*fn)(void), long (*m)[3]
			if pointer:
				names.append(pointer.group(1))
				continue
			w = re.findall(r"[A-Za-z_]\w*", re.sub(r"\[.*?\]", "", decl))
			# An unnamed parameter ("int32_t", "unsigned long", "char *") has no name for a comment to give.
			if len(w) < 2 or decl.endswith("*") or w[-1] in C_TYPE_WORDS:
				continue
			names.append(w[-1])
	return names


def judge(text, name):
	"""What the hover over <name> is short of: a set of description, parameters, example."""
	short = set()
	# The hover is markdown: clangd escapes the comment's punctuation ("stack\_size"), which a reader doesn't see.
	text = re.sub(r"\\([\\`*_{}\[\]()#+.!|<>~-])", r"\1", text)
	comment = comment_part(text, name)
	prose = "\n".join(l for l in comment.splitlines() if re.search(r"[A-Za-z]{3}", l))
	if not prose:
		short.add("description")
	for p in parameters(text):
		named = re.escape(p)
		if not (re.search(r"[@\\]param(\[[A-Za-z, ]*\])?\s+(\w+\s*,\s*)*" + named + r"\b", comment)
				or re.search(r"^\s*- `[^`]*\b" + named + r"\b[^`]*`[ \t]*[-–:][ \t]*\S", text, re.M)):
			short.add("parameters")
			break
	if not (re.search(r"(^|\n)\s*(@par\s+|\*\*|#+\s*)?Examples?\b", comment) or "```" in comment
			or "@code" in comment):
		short.add("example")
	return short


def main(argv):
	if len(argv) < 3:
		print(__doc__.strip().split("\n\n")[-2], file=sys.stderr)
		return 2
	clangd, prefix, project = argv[0], Path(argv[1]).resolve(), Path(argv[2]).resolve()
	report = None
	if "--report" in argv:
		report = Path(argv[argv.index("--report") + 1])
	manifest = prefix / "MANIFEST.json"
	if not manifest.is_file():
		print(f"clangd_hover: {manifest} is missing: give the package's folder", file=sys.stderr)
		return 2
	if not (project / "build" / "saturn" / "compile_commands.json").is_file():
		print(f"clangd_hover: {project} has no build/saturn/compile_commands.json: cmake --preset saturn first",
			file=sys.stderr)
		return 2

	files = json.loads(manifest.read_text(encoding="utf-8"))["files"]
	headers = sorted(f["path"] for f in files if f.get("component") == "janus" and f["path"].endswith(".h")
		and f["path"].startswith("sh2eb-elf/include/") and f["path"] not in SKIP_HEADERS)
	include = "sh2eb-elf/include/"
	header_paths = {os.path.normcase(os.path.normpath(prefix / h)): h[len(include):] for h in headers}
	control_path = os.path.normcase(os.path.normpath(project / CONTROL_H))
	header_paths[control_path] = CONTROL_H

	probe = project / PROBE
	refs = project / REFS
	control = project / CONTROL_H
	includes = "#include <janus.h>\n" + "".join(f"#include <{h[len(include):]}>\n" for h in headers) + \
		f'#include "{CONTROL_H}"\n'
	written = [probe, refs, control]
	try:
		control.write_text(CONTROL_TEXT, encoding="utf-8")
		probe.write_text(includes, encoding="utf-8")
		t0 = time.time()
		lsp = Lsp([clangd, "--log=error", "--background-index=false", "--limit-results=0"], str(project))
		try:
			return run(lsp, project, probe, refs, includes, header_paths, report, t0)
		finally:
			lsp.close()
	finally:
		for f in written:
			if f.is_file():
				f.unlink()


def run(lsp, project, probe, refs, includes, header_paths, report, t0):
	init = lsp.request("initialize", {"processId": os.getpid(), "rootUri": project.as_uri(),
		"capabilities": {"textDocument": {"hover": {"contentFormat": ["markdown", "plaintext"]}},
			"workspace": {"symbol": {}}}})
	if init is None:
		print("FAIL: clangd did not answer initialize")
		return 1
	lsp.notify("initialized", {})
	lsp.notify("textDocument/didOpen", {"textDocument": {"uri": probe.as_uri(), "languageId": "c", "version": 1,
		"text": includes}})
	diag = lsp.diagnostics(probe.as_uri(), 1)
	if diag is None:
		print("FAIL: no diagnostics for the file that includes every header")
		return 1
	errors = [d for d in diag["params"]["diagnostics"] if d.get("severity") == 1]
	for d in errors[:10]:
		print(f"clangd_hover: error in the headers: {d.get('message')}")

	# Every function the open file's index holds, kept to the ones a Janus header declares: the empty query is
	# clangd's "all".
	found = {}
	last = -1
	deadline = time.time() + TIMEOUT
	while time.time() < deadline:
		# The open file's index is built after its diagnostics: ask again until two answers in a row list the same.
		listed = {}
		res = lsp.request("workspace/symbol", {"query": ""})
		for s in (res or {}).get("result") or []:
			if s.get("kind") != LSP_FUNCTION:
				continue
			where = path_of(s["location"]["uri"])
			if where in header_paths and s["name"] not in listed:
				listed[s["name"]] = header_paths[where]
		if listed and len(listed) == last:
			found = listed
			break
		last = len(listed)
		time.sleep(2)
	names = sorted(found)
	if not names:
		print("FAIL: clangd listed no function of the headers")
		return 1

	# The second file: each name on a line of its own, where the hover is asked.
	body = includes + "void hover_refs(void)\n{\n"
	first = body.count("\n")
	body += "".join(f"\t(void){n};\n" for n in names) + "}\n"
	refs.write_text(body, encoding="utf-8")
	lsp.notify("textDocument/didOpen", {"textDocument": {"uri": refs.as_uri(), "languageId": "c", "version": 1,
		"text": body}})
	lsp.diagnostics(refs.as_uri(), 1)

	results = {}
	for i, n in enumerate(names):
		res = lsp.request("textDocument/hover", {"textDocument": {"uri": refs.as_uri()},
			"position": {"line": first + i, "character": len("\t(void)")}})
		text = hover_text((res or {}).get("result"))
		results[n] = (text, judge(text, n) if text else {"hover"})
	took = time.time() - t0

	# The control first: the reading must find what the control's two functions lack, and only that.
	failures = []
	for n, expected in CONTROL_EXPECTED.items():
		got = results.get(n, (None, {"not listed"}))[1]
		if got != expected:
			failures.append(f"control: {n} judged short of {sorted(got)}, it lacks {sorted(expected)}")

	by_lib = defaultdict(Counter)
	short_list = []
	for n in names:
		if n in CONTROL_EXPECTED:
			continue
		lib = found[n].split("/")[0] if "/" in found[n] else found[n]
		short = results[n][1]
		by_lib[lib]["functions"] += 1
		if not short:
			by_lib[lib]["pass"] += 1
		for k in short:
			by_lib[lib][k] += 1
		if short:
			short_list.append((found[n], n, sorted(short)))

	total = sum(c["functions"] for c in by_lib.values())
	passed = sum(c["pass"] for c in by_lib.values())
	print(f"clangd_hover: {len(header_paths) - 1} headers, {len(errors)} errors, {total} functions, {passed} pass, "
		f"{total - passed} short; {took:.1f} s")
	cols = ("functions", "pass", "description", "parameters", "example", "hover")
	print("  " + "".join(f"{c:>12}" for c in ("library",) + cols))
	for lib in sorted(by_lib):
		print("  " + f"{lib:>12}" + "".join(f"{by_lib[lib][c]:>12}" for c in cols))
	for f in failures:
		print("FAIL: " + f)
	if not failures:
		print("clangd_hover: the control's two functions are found short of what they lack, and only that")

	if report:
		with open(report, "w", encoding="utf-8", newline="\n") as out:
			out.write(f"# clangd_hover: {total} functions, {passed} pass\n\n")
			for header, n, short in sorted(short_list):
				out.write(f"- {header}: `{n}` lacks {', '.join(short)}\n")
			out.write("\n## Hovers\n\n")
			for n in names:
				out.write(f"### {n} ({found[n]}): {sorted(results[n][1]) or 'pass'}\n\n{results[n][0]}\n\n")
	return 1 if failures or short_list or errors else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
