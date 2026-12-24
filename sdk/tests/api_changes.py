#!/usr/bin/env python3
"""
Name:         api_changes.py
Description:  What a release's programs would no longer find in the public headers of this tree, and whether
              CHANGELOG.md says so (#40): a program written on a release builds with the next one, or its changelog
              names what to change.
Version:      0.2.0
Created:      21-12-2026
Modified:     24-12-2026 (the changelog's renames, which janus migrate writes, #43)
Author:       Sebastian Toyos

    python3 sdk/tests/api_changes.py [--since TAG] [--gcc PATH] [--out DIR] [--added]
    python3 sdk/tests/api_changes.py --control

The reference is the last release's tag (--since, or CHANGELOG.md's newest version whose tag isn't this commit), read
with git archive, so no list of the API is kept in the repository. A shallow clone has to fetch it first:
git fetch --depth 1 origin tag v0.1.0

Both sides are read by the SDK's compiler from the headers as the install lays them out (sdk/docs/build.py's
public_headers and copy_headers, each side with its own): the functions and their prototypes (-aux-info), the macros
and how many arguments they take (-dD), and the types, their fields and the enumerators (the debug information). A
name that starts with _ is the implementation's. A break is one of these gone or changed: a function's prototype, a
macro's number of arguments, a type, a field or its type. What is not seen here: a macro's or an enumerator's new
value, and a function that does something else with the same prototype. Those are the changelog's to say, and the
tests' to find.

Each break must be named in CHANGELOG.md above the reference's own heading, under a "### Changed" or "### Removed"
(another entry may name the function in passing), in a code span: `name`, or `struct.field`. Before 1.0 that is
enough. From 1.0 on, a break also needs a new major version (the project's VERSION in sdk/CMakeLists.txt), and it
fails without one.

An entry there that says "Renamed: `old` to `new`" is written into a program by janus migrate (#43), so it has to be
only that: old was in the release and isn't here, new is here, and they take the same arguments and give the same.

--control: a pair of small headers, one change of each kind between them, must give those breaks and no other; a
changelog that names all but one must fail on that one; and of five renames only the true one passes.
"""

import argparse
import importlib.util
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

CFLAGS = ("-std=gnu11", "-m2", "-mb", "-D_DEFAULT_SOURCE", "-w")

# libsgl's headers are a program's own set (SGL's names, some of them libjanus's too): never in one file with the rest.
APART = "libsgl"


def run(argv, **kwargs):
	done = subprocess.run([str(a) for a in argv], capture_output=True, **kwargs)
	if done.returncode != 0:
		raise SystemExit(f"api_changes.py: {argv[0]} failed:\n" + done.stderr.decode("utf-8", "replace")[-3000:])
	return done.stdout


def find_tool(given, name):
	places = [given] if given else []
	if os.environ.get("SATURN_TOOLCHAIN"):
		places.append(Path(os.environ["SATURN_TOOLCHAIN"]) / "bin" / name)
	places += [Path.home() / ".local" / "x-tools" / "sh2eb-elf" / "bin" / name, name]
	for place in places:
		found = shutil.which(str(place))
		if found:
			return found
	raise SystemExit(f"api_changes.py: no {name}: --gcc PATH, or SATURN_TOOLCHAIN (sdk/toolchain/README.md)")


# -- Reading an interface ------------------------------------------------------------------------------------------------

def functions(aux, public):
	"""{name: prototype} from -aux-info's lines: /* file:line:NC */ extern int f (int);"""
	found = {}
	for line in aux.splitlines():
		m = re.match(r"/\* (.*):\d+:\w+ \*/ (.*?);", line)
		if not m or not public(m.group(1)):
			continue
		prototype = re.sub(r"^(?:extern|static|inline|\s)+", "", re.sub(r"/\*.*?\*/", "", m.group(2))).strip()
		name = re.search(r"(\w+) \(", prototype)
		if name:
			found[name.group(1)] = prototype
	return found


def macros(text, public):
	"""{name: "(n arguments)" or ""} of the macros still defined at the end, from -E -dD."""
	found = {}
	here = False
	for line in text.splitlines():
		marker = re.match(r'# \d+ "(.*?)"', line)
		if marker:
			here = public(marker.group(1))
			continue
		m = re.match(r"#(define|undef) (\w+)(\(([^)]*)\))?", line)
		if not m:
			continue
		if m.group(1) == "undef":
			found.pop(m.group(2), None)
		elif here:
			count = len([a for a in m.group(4).split(",") if a.strip()]) if m.group(3) else 0
			variadic = " or more" if m.group(3) and "..." in m.group(4) else ""
			found[m.group(2)] = f"({count}{variadic} arguments)" if m.group(3) else ""
	return found


class Die:
	"""One entry of the debug information, as readelf -wi prints it."""

	def __init__(self, depth, tag):
		self.depth = depth
		self.tag = tag
		self.at = {}
		self.children = []


def debug_entries(text):
	"""{offset: Die} and the compile unit's children."""
	dies = {}
	stack = []
	top = []
	die = None
	for line in text.splitlines():
		m = re.match(r"\s*<(\w+)><(\w+)>: Abbrev Number: \d+ \(DW_TAG_(\w+)\)", line)
		if m:
			die = Die(int(m.group(1), 16), m.group(3))
			dies[int(m.group(2), 16)] = die
			while stack and stack[-1].depth >= die.depth:
				stack.pop()
			if stack:
				stack[-1].children.append(die)
			if die.depth == 1:
				top.append(die)
			stack.append(die)
			continue
		m = re.match(r"\s*<\w+>\s+DW_AT_(\w+)\s*:\s*(.*)$", line)
		if m and die:
			# The form first, then a string's offset: (strp) (offset: 0x115): numbers_t. A reference carries its name.
			value = re.sub(r"^\(offset: \w+\): ", "", re.sub(r"^\(\w+\)\s*", "", m.group(2).strip()))
			die.at[m.group(1)] = value if m.group(1) == "name" else re.split(r"[\s,]", value)[0]
	return dies, top


def types(text, files, public):
	"""{name: "type"}, {type.field: its type} and {enumerator: ""} of the public types of the debug information."""
	dies, top = debug_entries(text)
	target = lambda die: dies.get(int(die.at["type"].strip("<>"), 16)) if "type" in die.at else None

	def name_of(die, depth=0):
		if die is None:
			return "void"
		if depth > 12:
			return "..."
		of = lambda: name_of(target(die), depth + 1)
		if die.tag == "pointer_type":
			return of() + " *"
		if die.tag in ("const_type", "volatile_type"):
			return die.tag[:-5] + " " + of()
		if die.tag == "array_type":
			return of() + "".join(f"[{c.at.get('upper_bound', '')}]" for c in die.children)
		if die.tag == "subroutine_type":
			return f"{of()} ({', '.join(name_of(target(c), depth + 1) for c in die.children)})"
		if "name" in die.at:
			return die.at["name"]
		return f"unnamed {die.tag[:-5]}"

	fields = {}
	named = {}
	enumerators = {}
	renamed = set()		# the struct tags a typedef names too: their fields are the typedef's, once

	def members(owner, die):
		for c in die.children:
			if c.tag != "member":
				continue
			inner = target(c)
			if "name" not in c.at:
				if inner is not None:
					members(owner, inner)	# an anonymous struct or union: its fields are the owner's
				continue
			bits = f" : {c.at['bit_size']}" if "bit_size" in c.at else ""
			fields[f"{owner}.{c.at['name']}"] = name_of(inner) + bits
			while inner is not None and inner.tag == "array_type":
				inner = target(inner)
			if inner is not None and inner.tag in ("structure_type", "union_type") and "name" not in inner.at:
				members(f"{owner}.{c.at['name']}", inner)

	for die in top:
		if not public(files.get(die.at.get("decl_file"), "")):
			continue
		if die.tag == "enumeration_type":
			for c in die.children:
				enumerators[c.at["name"]] = ""
		name = die.at.get("name")
		if name is None:
			continue
		if die.tag == "typedef":
			inner = target(die)
			if inner is not None and inner.tag in ("structure_type", "union_type"):
				named[name] = inner.tag[:-5]
				members(name, inner)
				renamed.add(inner.at.get("name"))
			else:
				named[name] = name_of(inner)
		elif die.tag in ("structure_type", "union_type", "enumeration_type"):
			named[f"{die.tag.split('_')[0].replace('structure', 'struct').replace('enumeration', 'enum')} {name}"] = ""
			if die.tag != "enumeration_type":
				members(name, die)
	fields = {n: v for n, v in fields.items() if n.split(".")[0] not in renamed or n.split(".")[0] in named}
	return named, fields, enumerators


def file_table(text):
	"""{number: path} of the line program's files, from readelf --debug-dump=rawline: the assembler writes version 3's
	table (entry, folder, time, size, name) or 5's (entry, folder, name)."""
	folders = {}
	files = {}
	part = None
	for line in text.splitlines():
		if "Directory Table" in line:
			part = folders
		elif "File Name Table" in line:
			part = files
		elif "Line Number Statements" in line:
			break
		elif part is folders:
			m = re.match(r"\s*(\d+)\s+(?:\(.*?\): )?(.*)$", line)
			if m:
				folders[m.group(1)] = m.group(2).strip()
		elif part is files:
			m = re.match(r"\s*(\d+)\s+(\d+)\s+(?:\d+\s+\d+\s+)?(?:\(.*?\): )?(.*)$", line)
			if m:
				files[m.group(1)] = f"{folders.get(m.group(2), '')}/{m.group(3).strip()}"
	return files


def read_interface(include, headers, work, gcc, readelf):
	"""{kind: {name: what it is}} of the headers, installed under include, in one file for libsgl and one for the
	rest."""
	root = include.resolve().as_posix().lower() + "/"
	public = lambda path: path.replace("\\\\", "/").replace("\\", "/").lower().startswith(root)
	interface = {"function": {}, "macro": {}, "type": {}, "field": {}, "enumerator": {}}
	for apart in (False, True):
		group = [installed for library, _, installed in headers if (library == APART) == apart]
		if not group:
			continue
		folders = sorted({(include / Path(i).parts[0]) for i in group if len(Path(i).parts) > 1})
		flags = [*CFLAGS, *(f"-I{f.resolve().as_posix()}" for f in (include, include / "janus", *folders))]
		name = "sgl" if apart else "janus"
		unit = work / f"{name}.c"
		first = [] if apart or not (include / "janus.h").is_file() else ["janus.h"]
		unit.write_text("".join(f"#include <{i}>\n" for i in first + group), encoding="utf-8")
		aux, obj = work / f"{name}.aux", work / f"{name}.o"
		run([gcc, *flags, "-g", "-gdwarf-5", "-fno-lto", "-fno-eliminate-unused-debug-types", "-c", unit, "-o", obj,
			"-aux-info", aux])
		interface["function"].update(functions(aux.read_text(encoding="utf-8", errors="replace"), public))
		interface["macro"].update(macros(run([gcc, *flags, "-E", "-dD", unit]).decode("utf-8", "replace"), public))
		files = file_table(run([readelf, "--debug-dump=rawline", "-W", obj]).decode("utf-8", "replace"))
		named, fields, enumerators = types(run([readelf, "--debug-dump=info", "-W", obj]).decode("utf-8", "replace"),
			files, public)
		interface["type"].update(named)
		interface["field"].update(fields)
		interface["enumerator"].update(enumerators)
	hidden = re.compile(r"(?:^|[ .])_")
	return {kind: {n: v for n, v in names.items() if not hidden.search(n)} for kind, names in interface.items()}


# -- Comparing -----------------------------------------------------------------------------------------------------------

def compare(old, new):
	"""([(kind, name, text)] of the breaks, [(kind, name)] of what is new). A name that changed kind but is still
	there (a function made a macro) is found as what it is now, and isn't gone."""
	everywhere = {n for kind in ("function", "macro", "enumerator") for n in new[kind]}
	breaks = []
	for kind, names in old.items():
		for name, what in names.items():
			if name in new[kind]:
				if new[kind][name] != what:
					breaks.append((kind, name, f"{what or name} is now {new[kind][name] or name}"))
			elif kind in ("function", "macro", "enumerator") and name in everywhere:
				continue
			elif kind == "field" and name.rsplit(".", 1)[0] not in new["type"] and \
					f"struct {name.split('.')[0]}" not in new["type"] and f"union {name.split('.')[0]}" not in new["type"]:
				continue	# its type is gone, which is the break
			else:
				breaks.append((kind, name, "gone"))
	return breaks, [(kind, n) for kind, names in new.items() for n in names if n not in old[kind]]


def unnamed_breaks(breaks, changelog):
	"""The breaks the changelog doesn't name in a code span (`name`, `name()`, `type.field`)."""
	spans = " ".join(re.findall(r"`([^`]+)`", changelog))
	return [b for b in breaks
		if not re.search(rf"(?<![\w.]){re.escape(b[1].split(' ')[-1])}(?!\w)", spans)]


def wrong_renames(old, new, changelog):
	"""[(old name, new name, what is wrong)] of the changelog's "Renamed: `old` to `new`" (project.c reads them so)."""
	def find(side, name):
		for kind in ("function", "macro", "enumerator", "type"):
			for n in (name, f"struct {name}", f"union {name}", f"enum {name}"):
				if n in side[kind]:
					return kind, re.sub(rf"\b{re.escape(name)}\b", "", str(side[kind][n]))
		return None
	wrong = []
	for before, after in re.findall(r"Renamed:\s*`(\w+)`\s*to\s*`(\w+)`", changelog):
		was, now = find(old, before), find(new, after)
		if was is None:
			wrong.append((before, after, "the release has no such name"))
		elif find(new, before) is not None:
			wrong.append((before, after, "the old name is still there"))
		elif now is None:
			wrong.append((before, after, "there is no such new name"))
		elif was != now:
			wrong.append((before, after, "they aren't the same but for the name"))
	return wrong


def newer_part(changelog, version):
	"""CHANGELOG.md's Changed and Removed sections above the heading of that version."""
	m = re.search(rf"^## {re.escape(version)}\b", changelog, re.M)
	if not m:
		raise SystemExit(f"api_changes.py: CHANGELOG.md has no '## {version}' heading")
	sections = re.split(r"^(?=##+ )", changelog[:m.start()], flags=re.M)
	return "".join(s for s in sections if re.match(r"### (?:Changed|Removed)\b", s))


def last_release(changelog):
	"""The tag of CHANGELOG.md's newest version, but this commit's own: on a release's tag, the one before."""
	head = run(["git", "rev-parse", "HEAD"], cwd=ROOT).strip()
	for version in re.findall(r"^## (\d+\.\d+\.\d+)\b", changelog, re.M):
		done = subprocess.run(["git", "rev-parse", "--verify", "--quiet", f"v{version}^{{commit}}"], cwd=ROOT,
			capture_output=True)
		if done.returncode != 0:
			print(f"no tag v{version} here: not released yet, or not fetched (git fetch --depth 1 origin tag v{version})")
		elif done.stdout.strip() != head:
			return f"v{version}"
	raise SystemExit("api_changes.py: no tag of a release of CHANGELOG.md in this clone")


def load_docs(root):
	"""That tree's own sdk/docs/build.py: which headers it installs, and where."""
	spec = importlib.util.spec_from_file_location(f"docs_{abs(hash(str(root)))}", root / "sdk" / "docs" / "build.py")
	module = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(module)
	return module


def tree_interface(root, work, gcc, readelf):
	if work.exists():
		shutil.rmtree(work)
	work.mkdir(parents=True)
	docs = load_docs(root)
	headers = docs.public_headers()
	docs.copy_headers(work, headers)
	return read_interface(work / "include", headers, work, gcc, readelf)


def project_version(root):
	text = (root / "sdk" / "CMakeLists.txt").read_text(encoding="utf-8")
	return re.search(r"project\(janus VERSION (\d+(?:\.\d+)*)", text).group(1)


# -- The control ---------------------------------------------------------------------------------------------------------

CONTROL_OLD = """
#define KEPT(a, b) ((a) + (b))
#define ARITY(a) (a)
#define GONE_MACRO 1
#define BECOMES_FUNCTION(a) (a)
typedef enum { ONE, GONE_ENUMERATOR } numbers_t;
typedef struct box { int kept; short retyped; int gone; union { int in_union; int gone_in_union; }; } box_t;
typedef struct { int x; } gone_type_t;
extern int kept(int a, const box_t *box);
extern int retyped(int a);
extern void gone_function(void);
static inline int inlined(int a) { return a; }
extern void _internal(void);
"""
CONTROL_NEW = """
#define KEPT(x, y) ((y) + (x))
#define ARITY(a, b) (a)
#define NEW_MACRO 1
typedef enum { ZERO, ONE } numbers_t;
typedef struct box { int added; int kept; int retyped; union { int in_union; }; } box_t;
extern int kept(int number, const box_t *a_box);
extern int retyped(int a, int b);
static inline int inlined(int a) { return a + 1; }
extern int BECOMES_FUNCTION(int a);
extern void new_function(void);
"""
CONTROL_BREAKS = {("macro", "ARITY"), ("macro", "GONE_MACRO"), ("enumerator", "GONE_ENUMERATOR"),
	("field", "box_t.retyped"), ("field", "box_t.gone"), ("field", "box_t.gone_in_union"),
	("type", "gone_type_t"),
	("function", "retyped"), ("function", "gone_function")}


def control(out, gcc, readelf):
	sides = []
	for side, text in (("old", CONTROL_OLD), ("new", CONTROL_NEW)):
		work = out / "control" / side
		if work.exists():
			shutil.rmtree(work)
		(work / "include").mkdir(parents=True)
		(work / "include" / "control.h").write_text(text, encoding="utf-8")
		sides.append(read_interface(work / "include", [("control", None, "control.h")], work, gcc, readelf))
	breaks, _ = compare(*sides)
	got = {(kind, name) for kind, name, _ in breaks}
	for kind, name in sorted(got | CONTROL_BREAKS):
		state = "ok  " if (kind, name) in got & CONTROL_BREAKS else "FAIL"
		print(f"{state} {kind} {name}{'' if (kind, name) in got else ': not found'}"
			f"{'' if (kind, name) in CONTROL_BREAKS else ': not a break'}")
	named = " ".join(f"`{name}`" for kind, name, _ in breaks if name != "gone_function")
	left = [name for _, name, _ in unnamed_breaks(breaks, named)]
	print(f"{'ok  ' if left == ['gone_function'] else 'FAIL'} a changelog without gone_function: {left} not named")
	text = ("## Unreleased\n\n### Added\n\n`in_passing`\n\n### Changed\n\n`changed`\n\n### Removed\n\n`removed`\n\n"
		"## 0.1.0\n\n`old`\n")
	left_sections = [n for _, n, _ in unnamed_breaks([("function", n, "") for n in
		("in_passing", "changed", "removed", "old")], newer_part(text, "0.1.0"))]
	sections_ok = left_sections == ["in_passing", "old"]
	print(f"{'ok  ' if sections_ok else 'FAIL'} only Changed and Removed since the release count: {left_sections} not named")
	renames = " ".join(f"Renamed: `{a}`\n  to `{b}`." for a, b in (("gone_function", "new_function"),
		("gone_function", "nowhere"), ("retyped", "new_function"), ("GONE_MACRO", "new_function"), ("never", "new_function")))
	wrong = [(a, b) for a, b, _ in wrong_renames(*sides, renames)]
	renames_ok = wrong == [("gone_function", "nowhere"), ("retyped", "new_function"), ("GONE_MACRO", "new_function"),
		("never", "new_function")]
	print(f"{'ok  ' if renames_ok else 'FAIL'} of the five renames, wrong: {wrong}")
	return 0 if got == CONTROL_BREAKS and left == ["gone_function"] and sections_ok and renames_ok else 1


def main():
	parser = argparse.ArgumentParser(description="The public headers against the last release's, and CHANGELOG.md (#40)")
	parser.add_argument("--since", help="the release's tag; default, the last one of CHANGELOG.md")
	parser.add_argument("--gcc")
	parser.add_argument("--out", type=Path, default=ROOT / "build" / "api")
	parser.add_argument("--added", action="store_true", help="list what is new too")
	parser.add_argument("--control", action="store_true")
	args = parser.parse_args()
	gcc = find_tool(args.gcc, "sh2eb-elf-gcc")
	readelf = find_tool(Path(gcc).parent / "sh2eb-elf-readelf", "sh2eb-elf-readelf")
	if args.control:
		return control(args.out, gcc, readelf)

	start = time.monotonic()
	changelog = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
	tag = args.since or last_release(changelog)
	reference = args.out / tag
	if reference.exists():
		shutil.rmtree(reference)
	reference.mkdir(parents=True)
	with tarfile.open(fileobj=io.BytesIO(run(["git", "archive", tag, "sdk/janus", "sdk/docs"], cwd=ROOT))) as archive:
		archive.extractall(reference, filter="data")
	old = tree_interface(reference, args.out / "old", gcc, readelf)
	new = tree_interface(ROOT, args.out / "new", gcc, readelf)
	breaks, added = compare(old, new)
	count = lambda i: ", ".join(f"{len(names)} {kind}s" for kind, names in i.items())
	print(f"{tag}: {count(old)}\nthis tree: {count(new)}")
	if args.added:
		for kind, name in added:
			print(f"new   {kind} {name}")
	version, was = project_version(ROOT), tag[1:]
	missing = unnamed_breaks(breaks, newer_part(changelog, was))
	for b in breaks:
		print(f"{'FAIL ' if b in missing else 'break'} {b[0]} {b[1]}: {b[2]}"
			f"{', and CHANGELOG.md does not name it' if b in missing else ''}")
	wrong = wrong_renames(old, new, newer_part(changelog, was))
	for before, after, why in wrong:
		print(f"FAIL  CHANGELOG.md's rename of {before} to {after}: {why}")
	major = int(was.split(".")[0])
	needs_major = bool(breaks) and major >= 1 and int(version.split(".")[0]) <= major
	if needs_major:
		print(f"FAIL  {len(breaks)} breaks since {tag} and the version is {version}: a break needs a new major version")
	print(f"api_changes: {len(breaks)} breaks since {tag}, {len(missing)} not in CHANGELOG.md, {len(added)} new names, "
		f"{time.monotonic() - start:.0f} s")
	return 1 if missing or wrong or needs_major else 0


if __name__ == "__main__":
	sys.exit(main())
