#!/usr/bin/env python3
"""
Name:         doc_examples.py
Description:  Every C example of the documentation compiled with the SDK's compiler (#41): each @code block of the
              public headers and each ```c block of the pages, as a reader would paste it, so an example that names
              something a library no longer has, or reads a variable it never set, fails here and not in a program.
              Nothing is linked and nothing runs.
Version:      0.3.2
Created:      21-12-2026
Modified:     27-12-2026 (0.3.2: the disc maker's header, #1099);
              27-12-2026 (0.3.1: the samples' pages too, #1075);
              26-12-2026 (0.3.0: every page of the site, and the SGL examples of one, #440);
              24-12-2026 (0.2.1: a header that asks for another library, #700);
              24-12-2026 (0.2.0: an example's own #include lines go to the top of the file, as in a program, and
              "// LIBRARIES <names>" in it gives it those libraries);
              21-12-2026
Author:       Sebastian Toyos

    python3 sdk/tests/doc_examples.py [--gcc PATH] [--jobs N] [--out DIR] [--only REGEX] [--page FILE] [--list FILE]
    python3 sdk/tests/doc_examples.py --control

An example is one file: the headers a program includes for it (the library's, then the example's own), and its text,
as it is but for its own #include lines, which go above it, either at file scope or as a function's body: whichever of the two compiles, since an example may show
declarations or statements. It has to declare what it uses: a name it takes from nowhere is an error, as it is for
who pastes it. So is a variable read before anything sets it, which takes the optimizer's passes to see: the example
is compiled to assembly, which is thrown away. //? GCC sees it for a value and for a const pointer; an unset object
given to a function that takes a plain pointer passes, since the function may be the one that sets it. #line gives each error
the place in the header or the page.

The public headers are the ones the documentation shows, copied as the install lays them out (sdk/docs/build.py's
public_headers and copy_headers), so the check needs the toolchain and no build of the SDK. The compiler is --gcc,
then $SATURN_TOOLCHAIN/bin, then ~/.local/x-tools/sh2eb-elf/bin, then PATH.

--control: each of a list of examples written here must get its own verdict: a call to a function that doesn't
exist, a call with an argument too many, an undeclared variable, a wrong struct field, a value nobody set and an
object nobody set fail, and so does another library's header whose library the example doesn't name; a body, a
file-scope declaration, a function, an #include above statements and that library's header with its name pass.
"""

import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "sdk" / "docs"))
import build as docs  # noqa: E402  (sdk/docs/build.py: the public headers, as the install lays them out)



def pages():
	"""The pages whose ```c blocks are read: the repository's own, the skill's that has examples, and every file the site's
	guides are made from (sdk/docs/guides.json, #440, and the samples' pages, #1075), so one is checked from the moment it
	is a page."""
	found = ["README.md", "sdk/README.md", "sdk/GETTING_STARTED.md", "sdk/ASSETS.md",
		"sdk/template/.claude/skills/janus/reference/models.md"]
	for page in docs.load_guides()["pages"]:
		found += [page[key] for key in docs.PAGE_FILES if key in page and page[key] not in found]
	return found


# Stand-ins for the headers satasset writes for the examples' assets (car.h, stage1.h...): the names it gives them.
ASSETS = ROOT / "sdk" / "tests" / "doc_examples"
# disc_maker.h, a computer's program's: it takes the standard's headers alone, so this compiler reads its example too.
MAKER = ROOT / "tools" / "maker"

DEFINES_FUNCTION = re.compile(r"^(?!(?:if|for|while|switch|else|do)\b)\w[^\n;=(]*\([^\n;]*\)[ \t]*\n?\{", re.M)

# What a library brings with it (LIBRARIES game2d takes liblayer2d too).
BRINGS = {"game2d": ("layer2d",)}
# And what a header asks its program to name beside its own library.
HEADER_ASKS = {"mic3d/texture_set.h": ("layer2d",), "mic3d/subdivide_auto.h": ("layer2d",)}

# What a program of the SDK is compiled with (sdk/cmake/saturn.cmake's C list, without its warnings: an example's
# unused variable is not a fault, and what makes a stale example fail is an error on GCC 14), and the two warnings of
# a variable nobody set, as errors: without -O2 GCC doesn't look for them, and -w would silence them.
CFLAGS = ("-S", "-o", os.devnull, "-O2", "-std=gnu11", "-m2", "-mb", "-D_DEFAULT_SOURCE", "-fno-diagnostics-color",
	"-fmax-errors=5", "-Werror=uninitialized", "-Werror=maybe-uninitialized")


class Example:
	"""One example: where it is (file, line of its first line), its text and the header that holds it, if one does."""

	def __init__(self, source, line, text, library=None, installed=None):
		self.source = source
		self.line = line
		self.text = text
		self.library = library
		self.installed = installed

	def __str__(self):
		return f"{self.source}:{self.line}"


def header_examples(source, text, library, installed):
	"""The @code{.c} blocks of a header (a bare @code holds what isn't C: a memory map, a listing), each line without its comment's prefix, so line numbers are kept."""
	found = []
	for m in re.finditer(r"@code\{\.c\}[^\n]*\n(.*?)@endcode", text, re.S):
		lines = m.group(1).split("\n")[:-1]
		body = "\n".join(re.sub(r"^\s*(?:///|//!|\*(?!/))? ?", "", line, count=1) for line in lines)
		found.append(Example(source, text[:m.start(1)].count("\n") + 1, body, library, installed))
	return found


def page_examples(source, text):
	"""The ```c blocks of a page."""
	return [Example(source, text[:m.start(1)].count("\n") + 1, m.group(1))
		for m in re.finditer(r"^[ \t]*```c[ \t]*\n(.*?)^[ \t]*```[ \t]*$", text, re.S | re.M)]


INCLUDE = re.compile(r"^[ \t]*#[ \t]*include\b.*$", re.M)

# A header's example that uses a library besides the header's own says so, as its program does to saturn_add_program.
LIBRARIES = re.compile(r"//[ \t]*LIBRARIES[ \t]+(\w+(?:[ \t]+\w+)*)")


def own_includes(example):
	"""The example's #include lines, each with its place, and its text with them blank. In a function's body they would
	declare a header's structures in that body, other types than the ones of a prototype read before it."""
	lines = "".join(f'#line {example.line + example.text.count(chr(10), 0, m.start())} "{example.source}"\n{m.group(0)}\n'
		for m in INCLUDE.finditer(example.text))
	return lines, INCLUDE.sub("", example.text)


# A page's example of a program on libsgl: it takes SGL's headers, whose names janus.h's would meet.
SGL_HEADER = re.compile(r"^[ \t]*#[ \t]*include[ \t]*<(?:sgl|sl_def)\.h>", re.M)


def includes(example):
	"""What the program that holds the example includes: libsgl's programs take SGL's headers, the others janus.h."""
	own = f"#include <{example.installed}>\n" if example.installed else ""
	return own if example.library == "libsgl" or SGL_HEADER.search(example.text) else "#include <janus.h>\n" + own


def folders(example, include):
	"""The include folders of the program that holds the example, as saturn_add_program gives them: janus's, and the
	folder of each library it takes with LIBRARIES (its own and the ones it names for a header, any for a page)."""
	if example.installed:
		library = Path(example.installed).parts[0]
		names = [library, *BRINGS.get(library, ()), *HEADER_ASKS.get(example.installed, ())]
		for m in LIBRARIES.finditer(example.text):
			names += m.group(1).split()
		own = [include / name for name in names if (include / name).is_dir()]
	else:
		own = sorted(p for p in include.iterdir() if p.is_dir() and p.name not in ("janus", "sys")
			and (p.name == "sgl") == bool(SGL_HEADER.search(example.text)))
	return [include / "janus", *own, ASSETS, MAKER]


def compile_example(example, gcc, include, work):
	"""None when the example compiles, at file scope or as a body; else the errors of the scope it is written for, which
	is tried first."""
	where = f'#line {example.line} "{example.source}"\n'
	own, text = own_includes(example)
	top = includes(example) + own
	units = (top + "void example(void);\nvoid example(void)\n{\n" + where + text + "\n;}\n", top + where + text + "\n")
	# A function defined at the text's left edge says file scope; anything else is read as statements.
	if DEFINES_FUNCTION.search(example.text):
		units = units[::-1]
	errors = []
	for unit in units:
		with tempfile.NamedTemporaryFile("w", suffix=".c", dir=work, delete=False, encoding="utf-8", newline="\n") as f:
			f.write(unit)
		done = subprocess.run([gcc, *CFLAGS, *(f"-I{folder}" for folder in (include, *folders(example, include))), f.name],
			capture_output=True, text=True, encoding="utf-8", errors="replace")
		os.unlink(f.name)
		if done.returncode == 0:
			return None
		errors.append([line for line in done.stderr.splitlines() if "error:" in line] or done.stderr.splitlines()[-3:])
	return errors[0]


def find_gcc(given):
	name = "sh2eb-elf-gcc"
	places = [given] if given else []
	if os.environ.get("SATURN_TOOLCHAIN"):
		places.append(Path(os.environ["SATURN_TOOLCHAIN"]) / "bin" / name)
	places += [Path.home() / ".local" / "x-tools" / "sh2eb-elf" / "bin" / name, name]
	for place in places:
		found = shutil.which(str(place))
		if found:
			return found
	raise SystemExit("doc_examples.py: no sh2eb-elf-gcc: --gcc PATH, or SATURN_TOOLCHAIN (sdk/toolchain/README.md)")


def check(examples, gcc, include, work, jobs):
	"""The errors of each example, in the examples' order."""
	with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
		return list(pool.map(lambda e: compile_example(e, gcc, include, work), examples))


# What it is, whether it has to compile, its text and the library whose header holds it (none: a page's).
CONTROLS = (
	("a function that doesn't exist", False, "vdp2_sync_that_never_was();"),
	("an argument too many", False, "vdp2_sync(1, 2, 3);"),
	("an undeclared variable", False, "vdp1_cmdt_end_set(&nobody_declares_me);"),
	("a field the struct doesn't have", False, "vdp1_cmdt_t cmdt = {0};\ncmdt.cmd_nothing = 1;"),
	("a value nobody set", False, "int count;\nvdp1_sync_interval_set(count);"),
	("an object nobody set", False, "fix16_mat43_t m, inverse;\nfix16_mat43_invert(&m, &inverse);"),
	("a body", True, "vdp1_cmdt_t cmdt = {0};\nvdp1_cmdt_end_set(&cmdt);"),
	("a declaration at file scope", True, "static vdp1_cmdt_t cmdts[4];"),
	("a function", True, "static void\nframe(void)\n{\n\tvdp2_sync();\n}"),
	("another library's header, not named", False, "#include <fs_load.h>\nfs_load_status_name(FS_LOAD_OK);", "game2d"),
	("another library's header, named", True, "#include <fs_load.h> // LIBRARIES bcl\nfs_load_status_name(FS_LOAD_OK);",
		"game2d"),
	("an #include above statements", True, "#include <loading.h>\nstatic loading_piece_t pieces[1];\n"
		"loadingSpritesBlink(&pieces[0], 30);", "game2d"),
)


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[3].strip())
	parser.add_argument("--gcc")
	parser.add_argument("--jobs", type=int, default=min(16, os.cpu_count() or 1))
	parser.add_argument("--out", type=Path, default=ROOT / "build" / "doc-examples")
	parser.add_argument("--only", help="only the examples whose file:line matches")
	parser.add_argument("--page", type=Path, help="only the examples of this file, a page of the site or not yet one")
	parser.add_argument("--list", type=Path, help="write the failures here, a line an error")
	parser.add_argument("--control", action="store_true")
	args = parser.parse_args()

	start = time.monotonic()
	gcc = find_gcc(args.gcc)
	headers = docs.public_headers()
	args.out.mkdir(parents=True, exist_ok=True)
	docs.copy_headers(args.out, headers)
	include = args.out / "include"

	if args.control:
		examples = [Example(f"control/{name}", 1, text, *((library[0], f"{library[0]}/{library[0]}.h") if library else ()))
			for name, _, text, *library in CONTROLS]
		wrong = 0
		for (name, passes, *_), errors in zip(CONTROLS, check(examples, gcc, include, args.out, args.jobs)):
			ok = (errors is None) == passes
			wrong += not ok
			print(f"{'ok  ' if ok else 'FAIL'} {name}: {'compiles' if errors is None else errors[0]}")
		return 1 if wrong else 0

	examples = page_examples(args.page.as_posix(), args.page.read_text(encoding="utf-8")) if args.page else []
	for library, source, installed in () if args.page else headers:
		examples += header_examples(source.relative_to(ROOT).as_posix(), source.read_text(encoding="utf-8"), library,
			installed)
	for page in () if args.page else pages():
		examples += page_examples(page, (ROOT / page).read_text(encoding="utf-8"))
	if args.only:
		examples = [e for e in examples if re.search(args.only, str(e))]
	if not examples:
		raise SystemExit("doc_examples.py: no example to compile")
	failed = [(e, errors) for e, errors in zip(examples, check(examples, gcc, include, args.out, args.jobs)) if errors]
	report = [f"{e}: {line}" for e, errors in failed for line in errors]
	if args.list:
		args.list.write_text("\n".join(report) + "\n", encoding="utf-8")
	for line in report[:60]:
		print(line)
	if len(report) > 60:
		print(f"... and {len(report) - 60} more errors (--list FILE writes them all)")
	print(f"doc_examples: {len(examples)} examples, {len(examples) - len(failed)} compile, {len(failed)} don't, "
		f"{time.monotonic() - start:.0f} s")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
