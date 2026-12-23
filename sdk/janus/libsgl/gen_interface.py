#!/usr/bin/env python3
#	Name:         gen_interface.py
#	Description:  Writes libsgl's headers and its layout check from spec/sgl/interface.json (#18): the types
#	              with their members, the enumerations, the constants, the prototypes and the variables, each
#	              header under the name a program includes. The macros are written by hand beside them
#	              (<header>_macros.h), from the behavior interface.json gives each one in words.
#	Version:      0.4.0
#	Created:      28-11-2026
#	Modified:     22-12-2026 (0.4.0: slInitSystem's TV modes in sl_def.h, #937)
#	              13-12-2026 (0.3.0: each declaration's doc comment from docs.txt, #44); 08-12-2026 (0.2.0:
#	              sgl_names.txt, the names the build keeps out of every other library, #484)
#	Author:       Sebastian Toyos
#
#	The clean room (docs/cleanroom.md): this side reads only spec/, the hardware manuals and Janus. Nothing
#	here comes from Sega's headers: interface.json is what the compiler saw, written by the spec side.
#
#	    py sdk/janus/libsgl/gen_interface.py           writes include/*.h, interface_check.c and sgl_names.txt
#	    py sdk/janus/libsgl/gen_interface.py --check   fails if a written file differs from what it would write
#
#	docs.txt holds each name's documentation, in our words (#44): what it is, which of our libraries' calls it
#	goes to and its SGL exceptions, from libsgl's code. Each block, "@@ <name>" and its text, becomes the
#	/** */ comment right above the declaration (a member is "<type>.<member>", an enumerator its own name),
#	so clangd shows it on hover. interface.json says nothing in words but for the macros, so the text lives here.
#
#	interface_check.c asserts, at compile time, every structure's size and every member's offset, every
#	enumeration's size and values and every constant's value, size and signedness against interface.json:
#	the check that the C written here lays the types out as GCC laid out the spec side's.
#
#	sgl_names.txt lists every header a program includes by SGL's name and every function and variable SGL
#	names, for sdk/cmake/sgl_names_check.cmake: no library but libsgl may include those headers or define or
#	call those names (#484, docs/decisions.md). The build reads it, not interface.json, so it needs no Python.

import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
SPEC = os.path.join(ROOT, "spec", "sgl", "interface.json")
INCLUDE_DIR = os.path.join(HERE, "include")
CHECK_FILE = os.path.join(HERE, "interface_check.c")
DOCS_FILE = os.path.join(HERE, "docs.txt")
NAMES_FILE = os.path.join(HERE, "sgl_names.txt")

# libsgl's own header, which interface.json doesn't list (README.md, "The parts"), is SGL's face too.
OWN_HEADERS = ["libsgl.h"]

# slInitSystem's TV modes (#937), constants interface.json doesn't list, in the header a program calls it from.
# The names are the ones spec/sgl/system.md and scroll.md write. Each value is what spec/sgl/system.md's sweep of
# slInitSystem's first argument gives for that width and height, bit by bit: bit 0 240 lines, bit 1 256, bit 2
# 352 dots, bit 3 640 (704 with bit 2), bit 4 double interlace, twice the lines. system.md's calls by name give
# the same for TV_320x224, 320x240, 320x256, 640x480, 704x240 and 704x480 (their TVMD).
TV_HEADER = "sl_def.h"
TV_WIDTH_BITS = {320: 0x00, 352: 0x04, 640: 0x08, 704: 0x0C}
TV_HEIGHT_BITS = {224: 0x00, 240: 0x01, 256: 0x02, 448: 0x10, 480: 0x11, 512: 0x12}
TV_NAMES = ["320x224", "320x240", "320x256", "320x448", "352x224", "352x240", "640x224", "640x480",
	"704x224", "704x240", "704x480", "704x512"]
TV_MODES = [(f"TV_{n}", TV_WIDTH_BITS[int(n.split("x")[0])] | TV_HEIGHT_BITS[int(n.split("x")[1])])
	for n in TV_NAMES]

DATE = "28-11-2026"
WIDTH = 120	# the repository's line, with a tab as 8 columns
TAB = 8
AUTHOR = "Sebastian Toyos"

# The headers a program includes that interface.json doesn't list: none since #258, which lists sega_pcm.h
# (srl_sound.hpp includes it) with none of its names used.
EXTRA_HEADERS = []

# Which header includes which beyond the types: <sgl.h> is the one SaturnRingLib's srl_base.hpp includes and
# then names sl_def.h's types and functions, so sgl.h carries sl_def.h. sega_int.h's INT_ChgMsk is written in
# terms of sega_sys.h's SYS_CHGSCUIM (interface.json, macros).
EXTRA_INCLUDES = {
	"sgl.h": ["sl_def.h"],
	"sega_int.h": ["sega_sys.h"],
	"sega_cdc.h": [],
}

C_IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
C_KEYWORDS = {"void", "char", "short", "int", "long", "signed", "unsigned", "const", "volatile", "struct",
	"union", "enum", "bool", "_Bool"}
BASE_TYPES = {"int8_t", "uint8_t", "int16_t", "uint16_t", "int32_t", "uint32_t", "int64_t", "uint64_t",
	"size_t"}


def header_comment(name, description):
	return ("/**\n"
		f" *    Name:         {name}\n"
		f" *    Description:  {description}\n"
		" *    Version:      0.1.0\n"
		f" *    Created:      {DATE}\n"
		f" *    Modified:     {DATE}\n"
		f" *    Author:       {AUTHOR}\n"
		" *\n"
		" *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not\n"
		" *    this file.\n"
		" */\n")


def load_docs(path):
	"""docs.txt's blocks: "@@ <name>" on a line, then the text, until the next "@@" or the end. "#" lines before
	the first block are the file's own comments."""
	docs, key = {}, None
	if not os.path.exists(path):
		return docs
	with open(path, encoding="utf-8") as f:
		for raw in f.read().splitlines():
			if raw.startswith("@@ "):
				key = raw[3:].strip()
				if key in docs:
					raise SystemExit(f"gen_interface: docs.txt has two blocks for {key}")
				docs[key] = []
			elif key is not None:
				docs[key].append(raw.rstrip())
	for key, body in docs.items():
		while body and not body[-1].strip():
			body.pop()
		while body and not body[0].strip():
			body.pop(0)
	return docs


def doc_comment(body, pad):
	"""A doc block's /** */ lines at indentation pad: one line when it fits, else a paragraph a run of lines
	cut at WIDTH, the code between @code and @endcode as written."""
	text = [l.strip() for l in body if l.strip()]
	if not text:
		return []
	if len(text) == 1 and not text[0].startswith("@code"):
		one = f"{pad}/** {text[0]} */"
		if len(one.expandtabs(TAB)) <= WIDTH:
			return [one]
	out, para, code = [f"{pad}/**"], [], False

	def flush():
		line = f"{pad} *"
		for w in " ".join(para).split():
			if line != f"{pad} *" and len(f"{line} {w}".expandtabs(TAB)) > WIDTH:
				out.append(line)
				line = f"{pad} *"
			line += " " + w
		if para:
			out.append(line)
		para.clear()

	for l in body:
		t = l.strip()
		if code:
			if t.startswith("@endcode"):
				out.append(f"{pad} * @endcode")
			else:
				out.append(f"{pad} * {l.rstrip()}".rstrip())
			code = not t.startswith("@endcode")
		elif t.startswith("@code"):
			flush()
			out.append(f"{pad} * {t}")
			code = True
		elif not t:
			flush()
			out.append(f"{pad} *")
		else:
			if t.startswith("@") and para:
				flush()
			para.append(t)
	flush()
	out.append(f"{pad} */")
	return out


DOCS = {}


def doc(key, pad=""):
	return doc_comment(DOCS.get(key, []), pad)


def doc_after(key, pad, line):
	"""line with its member's doc after it, /**< */: Doxygen gives a doc block above "struct {" to the anonymous
	type, not to the member it declares, so a nested member's doc goes after its name."""
	words = " ".join(l.strip() for l in DOCS.get(key, []) if l.strip()).split()
	if not words:
		return [line]
	one = f"{line} /**< {' '.join(words)} */"
	if len(one.expandtabs(TAB)) <= WIDTH:
		return [one]
	out, cur = [f"{line} /**<"], f"{pad} *"
	for w in words:
		if cur != f"{pad} *" and len(f"{cur} {w}".expandtabs(TAB)) > WIDTH:
			out.append(cur)
			cur = f"{pad} *"
		cur += " " + w
	return out + [cur, f"{pad} */"]


def c_type(text):
	"""A type as interface.json writes it, in the spelling the headers use: C's bool for _Bool (the
	headers are read from C++ too, SaturnRingLib's, where _Bool is not a type)."""
	return re.sub(r"\b_Bool\b", "bool", text)


def declare(type_text, name):
	"""The declaration of name with the type interface.json gives, in C's declarator syntax."""
	t = c_type(type_text).strip()
	# A pointer to a function is written "R (*)(args)", one star per level (interface.json since #258: all 17
	# are pointers to a function). Its earlier spelling, "R (*)(args) *", is read the same.
	m = re.fullmatch(r"(.*?)\(\*\)\s*(\(.*\))\s*\*", t)
	if m:
		return f"{m.group(1).strip()} (*{name}){m.group(2)}"
	m = re.fullmatch(r"(.*?)\(\*\)\s*(\(.*\)|\[.*\])?", t)
	if m:
		return f"{m.group(1).strip()} (*{name}){m.group(2) or ''}"
	m = re.fullmatch(r"(.*?)\s*((?:\[\d*\])+)", t.replace(" [", "["))
	if m and "[" in t:
		return f"{m.group(1).strip()} {name}{m.group(2)}"
	if t.endswith("*"):
		return f"{t}{name}"
	return f"{t} {name}"


def names_in(type_text):
	"""The type names a type's spelling refers to (typedef names and struct tags)."""
	out = set()
	t = c_type(type_text)
	for m in re.finditer(r"\b(struct|union|enum)\s+([A-Za-z_]\w*)", t):
		out.add(f"{m.group(1)} {m.group(2)}")
	t = re.sub(r"\b(struct|union|enum)\s+[A-Za-z_]\w*", "", t)
	for m in C_IDENT.finditer(t):
		w = m.group(0)
		if w not in C_KEYWORDS and w not in BASE_TYPES:
			out.add(w)
	return out


def by_value(type_text):
	"""Whether the type holds the named type itself (an array, a member by value) rather than a pointer to
	it: a pointer to a struct tag needs no definition before it."""
	t = c_type(type_text)
	return "*" not in t


class Interface:
	def __init__(self, data):
		self.data = data
		self.types = data["types"]
		self.headers = sorted(set(data["headers"]) | set(EXTRA_HEADERS))
		self.owner = {}
		for name, t in self.types.items():
			self.owner[name] = t["header"]

	def type_deps(self, name):
		"""(strong, weak): the names a type's definition needs defined before it, and those it only needs
		declared (pointers to struct tags)."""
		t = self.types[name]
		strong, weak = set(), set()

		def walk(body):
			if isinstance(body, str):
				for n in names_in(body):
					if n.startswith("struct ") and not by_value(body):
						weak.add(n)
					else:
						strong.add(n)
				return
			if body.get("kind") in ("struct", "union"):
				for m in body["members"]:
					walk(m["type"])

		if t["kind"] == "typedef":
			body = t["is"]
			if isinstance(body, str) and re.fullmatch(r"(struct|union)\s+\w+", body):
				weak.add(body)
			else:
				walk(body)
		elif t["kind"] == "struct":
			walk(t)
		strong.discard(name)
		return strong, weak

	def header_deps(self, header):
		deps = set(EXTRA_INCLUDES.get(header, []))
		for name, t in self.types.items():
			if t["header"] != header:
				continue
			strong, weak = self.type_deps(name)
			for n in strong | weak:
				if n in self.owner and self.owner[n] != header:
					deps.add(self.owner[n])
		for section in ("functions", "variables"):
			for name, f in self.data[section].items():
				if f["header"] != header:
					continue
				texts = [f.get("returns", ""), f.get("type", "")] + f.get("params", [])
				for text in texts:
					for n in names_in(text):
						if n in self.owner and self.owner[n] != header:
							deps.add(self.owner[n])
		deps.discard(header)
		return sorted(deps)

	def ordered_types(self, header):
		"""The header's types, each after the ones it holds by value or names as a typedef."""
		names = sorted(n for n, t in self.types.items() if t["header"] == header)
		done, out, visiting = set(), [], set()

		def visit(n):
			if n in done or n not in self.types or self.types[n]["header"] != header:
				return
			if n in visiting:
				raise SystemExit(f"gen_interface: a cycle of types through {n}")
			visiting.add(n)
			strong, _ = self.type_deps(n)
			for d in sorted(strong):
				visit(d)
			visiting.discard(n)
			done.add(n)
			out.append(n)

		for n in names:
			visit(n)
		return out


def body_text(body, indent, path):
	"""A struct or union body, members at their declared types, nested anonymous ones written in place; path is
	the docs' key of the body ("<type>." and the members above it)."""
	pad = "\t" * indent
	lines = []
	for m in body["members"]:
		t = m["type"]
		if isinstance(t, dict):
			if t["kind"] in ("struct", "union"):
				lines.append(f"{pad}{t['kind']} {{")
				lines.extend(body_text(t, indent + 1, f"{path}{m['name']}."))
				lines += doc_after(path + m["name"], pad, f"{pad}}} {m['name']};")
				continue
			raise SystemExit(f"gen_interface: member {m['name']} of kind {t['kind']}")
		lines += doc(path + m["name"], pad)
		lines.append(f"{pad}{declare(t, m['name'])};")
	return lines


def enum_text(head, body, tail):
	lines = [f"{head} {{"]
	for value_name, value in body["values"]:
		lines += doc(value_name, "\t")
		lines.append(f"\t{value_name} = {value},")
	lines.append(f"}}{tail};")
	return lines


def type_text(name, t):
	head = doc(name)
	if t["kind"] == "typedef":
		body = t["is"]
		if isinstance(body, str):
			return head + [f"typedef {declare(body, name)};"]
		if body["kind"] in ("struct", "union"):
			return head + [f"typedef {body['kind']} {{"] + body_text(body, 1, f"{name}.") + [f"}} {name};"]
		if body["kind"] == "enum":
			return head + enum_text("typedef enum", body, f" {name}")
	if t["kind"] == "struct":
		return head + [f"{name} {{"] + body_text(t, 1, f"{name}.") + ["};"]
	if t["kind"] == "enum":
		return head + enum_text(name, t, "")
	raise SystemExit(f"gen_interface: type {name} of kind {t['kind']}")


def constant_text(name, c):
	value = c["value"]
	if c["type"] == "unsigned":
		literal = f"0x{value:X}U" if value >= 0x100 else f"{value}U"
	elif value < 0:
		literal = f"({value})"
	else:
		literal = f"0x{value:X}" if value >= 0x100 else f"{value}"
	if c["size"] != 4:
		raise SystemExit(f"gen_interface: constant {name} of {c['size']} bytes")
	return f"#define {name} {literal}"


def guard(header):
	return "_JANUS_SGL_" + re.sub(r"\W", "_", header).upper() + "_"


def write_header(iface, header):
	stem = header[:-2]
	macros_file = f"{stem}_macros.h"
	has_macros = os.path.exists(os.path.join(INCLUDE_DIR, macros_file))
	provides = iface.data["headers"].get(header, {}).get("provides", 0)
	if provides == 0:
		desc = "SGL's header of this name, which a SaturnRingLib program includes: none of its names is used yet"
	else:
		desc = f"SGL's header of this name, the {provides} names of it interface.json gives"
	out = [header_comment(header, desc)]
	out += doc_comment(["@file", f"@brief {desc}."], "") + [""]
	out += [f"#ifndef {guard(header)}", f"#define {guard(header)}", ""]
	out += ["#include <stdbool.h>", "#include <stddef.h>", "#include <stdint.h>"]
	for dep in iface.header_deps(header):
		out.append(f'#include "{dep}"')
	out += ["", "#ifdef __cplusplus", 'extern "C" {', "#endif", ""]

	consts = sorted((n, c) for n, c in iface.data["constants"].items() if c["header"] == header)
	if consts:
		out.append("/* The constants, with the value, size and signedness interface.json gives each. */")
		for n, c in consts:
			out += doc(n)
			out.append(constant_text(n, c))
		out.append("")

	if header == TV_HEADER:
		out.append("/* slInitSystem's TV modes, by the bits of its first argument (spec/sgl/system.md, the sweep). */")
		for n, value in TV_MODES:
			out += doc(n)
			out.append(f"#define {n} 0x{value:02X}")
		out.append("")

	types = iface.ordered_types(header)
	tags = [n for n in types if iface.types[n]["kind"] in ("struct",)]
	for n in tags:
		out.append(f"{n};")
	if tags:
		out.append("")
	for n in types:
		out += type_text(n, iface.types[n])
		out.append("")

	variables = sorted((n, v) for n, v in iface.data["variables"].items() if v["header"] == header)
	if variables:
		out.append("/* What the program defines and the library reads (the work area), and what the library")
		out.append(" * defines and the program reads: interface.json's defined_by. */")
		for n, v in variables:
			out += doc(n)
			out.append(f"extern {declare(v['type'], n)}; /* defined by the {v['defined_by']} */")
		out.append("")

	functions = sorted((n, f) for n, f in iface.data["functions"].items() if f["header"] == header)
	for n, f in functions:
		out += doc(n)
		params = ", ".join(c_type(p) for p in f["params"]) or "void"
		out.append(f"extern {c_type(f['returns'])} {n}({params});")
	if functions:
		out.append("")

	out += ["#ifdef __cplusplus", "}", "#endif", ""]
	if has_macros:
		out += [f'#include "{macros_file}"', ""]
	out.append(f"#endif /* {guard(header)} */")
	return "\n".join(out) + "\n"


def check_members(type_expr, body, base, path, out):
	for m in body["members"]:
		member_path = f"{path}{m['name']}"
		offset = m.get("offset")
		absolute = base + (offset or 0)
		out.append(f"_Static_assert(offsetof({type_expr}, {member_path}) == {absolute}, "
			f"\"{type_expr}.{member_path} at {absolute}\");")
		if isinstance(m["type"], dict) and m["type"]["kind"] in ("struct", "union"):
			check_members(type_expr, m["type"], absolute, member_path + ".", out)


def write_check(iface):
	out = [header_comment("interface_check.c",
		"The layouts and values of libsgl's headers against spec/sgl/interface.json, asserted at compile time"),
		"#include <stddef.h>", ""]
	for header in iface.headers:
		out.append(f'#include "include/{header}"')
	out.append("")
	for name, t in sorted(iface.types.items()):
		body = t["is"] if t["kind"] == "typedef" else t
		if isinstance(body, str):
			continue
		if body["kind"] in ("struct", "union"):
			out.append(f"_Static_assert(sizeof({name}) == {body['size']}, \"sizeof({name})\");")
			check_members(name, body, 0, "", out)
		elif body["kind"] == "enum":
			out.append(f"_Static_assert(sizeof({name}) == {body['size']}, \"sizeof({name})\");")
			for value_name, value in body["values"]:
				out.append(f"_Static_assert({value_name} == {value}, \"{value_name}\");")
	out.append("")
	for name, c in sorted(iface.data["constants"].items()):
		signed = "<" if c["type"] == "signed" else ">"
		out.append(f"_Static_assert({name} == {c['value']} && sizeof({name}) == {c['size']} && "
			f"(0 * {name} - 1) {signed} 0, \"{name}\");")
	out.append("")
	return "\n".join(out) + "\n"


def write_names(iface):
	"""One name a line, its kind first: 'header <file>' for a header a program includes by SGL's name (and its
	_macros.h), 'symbol <name>' for a function or a variable."""
	headers = set(iface.headers) | set(OWN_HEADERS)
	headers |= {h[:-len(".h")] + "_macros.h" for h in headers if h.endswith(".h")}
	symbols = set(iface.data["functions"]) | set(iface.data["variables"])
	out = ["# The SGL face's names (#484): written by gen_interface.py from spec/sgl/interface.json, never by hand.",
		"# sdk/cmake/sgl_names_check.cmake fails the build of any library but libsgl that includes one of these",
		"# headers or defines or calls one of these symbols."]
	out += [f"header {h}" for h in sorted(headers)]
	out += [f"symbol {n}" for n in sorted(symbols)]
	return "\n".join(out) + "\n"


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--check", action="store_true", help="fail if a file differs from what would be written")
	args = parser.parse_args()
	with open(SPEC, encoding="utf-8") as f:
		iface = Interface(json.load(f))
	DOCS.update(load_docs(DOCS_FILE))
	files = {os.path.join(INCLUDE_DIR, h): write_header(iface, h) for h in iface.headers}
	files[CHECK_FILE] = write_check(iface)
	files[NAMES_FILE] = write_names(iface)
	stale = []
	for path, text in files.items():
		old = None
		if os.path.exists(path):
			with open(path, encoding="utf-8", newline="") as f:
				old = f.read()
		if old == text:
			continue
		if args.check:
			stale.append(os.path.relpath(path, ROOT).replace(os.sep, "/"))
			continue
		os.makedirs(os.path.dirname(path), exist_ok=True)
		with open(path, "w", encoding="utf-8", newline="\n") as f:
			f.write(text)
	if stale:
		print("gen_interface: out of date: " + ", ".join(stale), file=sys.stderr)
		return 1
	return 0


if __name__ == "__main__":
	sys.exit(main())
