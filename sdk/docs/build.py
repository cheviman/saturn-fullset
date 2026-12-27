#!/usr/bin/env python3
"""
Name:         build.py
Description:  The SDK's documentation site (#662) and the check that every public symbol is documented (#44), in
              one command on Windows, Linux and macOS: the public headers as a program includes them, the pages
              (getting started first, the guides cut out of sdk/README.md per library, each library's reference and
              libsgl's SGL exceptions), and Doxygen over them with sdk/docs/Doxyfile.
Version:      0.4.0
Created:      13-12-2026
Modified:     27-12-2026 (0.4.0: a page for each sample, which the check asks for, #1075), 26-12-2026 (0.3.0: a library's hand-written guide first in its page, llms.txt, the index of the whole site,
              and the manual's contents checked against the pages, #440, #23), 18-12-2026 (0.2.1: a page's pictures, from sdk/docs/img, reach the site, #740), 18-12-2026 (0.2.0: a
              public function with no example under ### Example fails the check, with its control cases, #44),
              13-12-2026
Author:       Sebastian Toyos

    python3 sdk/docs/build.py [--doxygen PATH] [--out DIR] [--check] [--control] [--quiet]

    python3 sdk/docs/build.py                  the site in build/docs/html (open index.html)
    python3 sdk/docs/build.py --check          the same, and exit 1 on any warning: an undocumented public symbol,
                                               a public header with no @file block, a broken link, a public
                                               function with no example under ### Example (#44, #662), a sample
                                               with no page (#1075)
    python3 sdk/docs/build.py --control        #44's control: a header with an undocumented function must fail the
                                               check, its documented twin must pass, a header with no @file must fail,
                                               and so must a function with no example, one under @par Example and one
                                               whose ### Example is joined to the text above it

The public headers are the ones the SDK installs: each library's INSTALL_HEADER_FILES (sdk/janus/<lib>/build-files.mk,
the libraries in sdk/janus/Makefile's PROJECTS), copied to <out>/include as the install lays them out, so the reference
names each header as a program includes it (janus/vdp1.h, game2d/game2d.h). Warnings name the header in sdk/janus.

Doxygen is found as --doxygen, then $JANUS_DOXYGEN, then doxygen on PATH. The site is made and checked with 1.18.0
(sdk/docs/README.md); another version may warn differently, and its version is printed first.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import textwrap
import time
import xml.etree.ElementTree as ElementTree
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / "sdk" / "docs"
# The pages' pictures: Doxygen finds one by its name in IMAGE_PATH and copies it next to the page.
IMAGES = DOCS / "img"
# The libraries whose headers are documented: this checkout's, or another's with --headers-from.
JANUS = ROOT / "sdk" / "janus"

# What a page of guides.json may be made of, before its slices of sdk/README.md: a guide written for the site
# (sdk/docs/guides, #23), or another file of the repository, as a library's README or the agent skill's references.
PAGE_FILES = ("guide", "readme")
# The samples (#1075): each folder with a CMakeLists.txt here is one, and its README.md is its page of the site. The page
# says these things under these titles, in any order and with others between them.
SAMPLES = ROOT / "sdk" / "samples"
SAMPLE_PAGE = "README.md"
SAMPLE_SECTIONS = ("On the screen", "Building and running", "What to read", "On the console")
SAMPLES_LIBRARY = "samples"
# Between a page's guide and what sdk/README.md says of the same library: its checks and its measurements.
CHECKS_TITLE = "How it is checked, and what was measured"

# Where a link to a repository file that isn't a page of the site goes: its file on GitHub, at main.
REPOSITORY = os.environ.get("GITHUB_REPOSITORY", "cheviman/saturn-fullset")
BLOB = f"https://github.com/{REPOSITORY}/blob/main/"
TREE = f"https://github.com/{REPOSITORY}/tree/main/"

# Doxygen's version the site and the check are made with (the workflows install it); another one only warns here.
DOXYGEN_VERSION = "1.18.0"
# The oldest that reads the Doxyfile: MARKDOWN_ID_STYLE came in 1.10.
DOXYGEN_OLDEST = (1, 10)

# Installed headers that are not API: what they hold and why they aren't documented.
NOT_API = {
	"intellisense.h": "empties the attribute macros for an editor's parser (__INTELLISENSE__): no declarations",
}

# One line on each library, for the reference's index; a library missing here stops the build (a new library has
# to say what it is).
LIBRARIES = {
	"libjanus": "the base: the CPUs, the SCU, both VDPs, the SCSP, the CD block, the SMPC, memory, files, the C "
		"library's glue and gamemath (libyaul renamed)",
	"libtga": "TGA images",
	"libbcl": "compression (the Basic Compression Library) and compressed files on the disc",
	"libmic3d": "3D: models, lights and the VDP1's draw list",
	"libfiber": "fibers: cooperative threads on one SH-2",
	"libmenu": "text menus",
	"liblayer2d": "the 2D layer: VDP1 sprites and VDP2 planes over Janus, under libgame2d and libsgl",
	"libcodec": "sound codecs (QOA) and streams from the disc",
	"libgame2d": "the high-level 2D game library: sprites, tile maps, text, sound, input, scenes",
	"libmeter": "the performance meter",
	"libtask": "a frame's task list",
	"libnet": "POSIX sockets, the link cable and rollback",
	"libsgl": "the transition: SGL's names over our libraries, with SGL's exceptions on top",
}


class Problems:
	"""Every warning of a build, Doxygen's and ours, in the order they were found."""

	def __init__(self):
		self.items = []

	def add(self, kind, where, text):
		self.items.append((kind, where, text))

	def count(self, kind=None):
		return sum(1 for k, _, _ in self.items if kind is None or k == kind)


# -- The public headers ------------------------------------------------------------------------------------------------

def make_lists(path):
	"""INSTALL_HEADER_FILES of one build-files.mk, as (source folder, file, destination folder) in their order. Both
	branches of a conditional count: a header that installs in one configuration is public."""
	entries = []
	text = path.read_text(encoding="utf-8").replace("\r", "")
	# Joined continuation lines, then each assignment to the list.
	text = re.sub(r"\\\n", " ", text)
	for line in text.split("\n"):
		m = re.match(r"\s*INSTALL_HEADER_FILES\s*[:+]?=\s*(.*)$", line)
		if not m:
			continue
		for word in m.group(1).split():
			fields = word.split(":")
			if len(fields) != 3:
				raise SystemExit(f"build.py: {path}: an INSTALL_HEADER_FILES entry that isn't src:file:dest: {word}")
			entries.append(tuple(fields))
	return entries


def projects():
	"""sdk/janus/Makefile's PROJECTS, in order, as the CMake build reads them (libjanus.cmake)."""
	text = (JANUS / "Makefile").read_text(encoding="utf-8").replace("\r", "")
	m = re.search(r"PROJECTS:=[ \t]*\\\n((?:[ \t]+[A-Za-z0-9_]+[ \t]*\\\n)*[ \t]+[A-Za-z0-9_]+)\n", text)
	if not m:
		raise SystemExit("build.py: no PROJECTS list in sdk/janus/Makefile")
	return re.findall(r"[A-Za-z0-9_]+", m.group(1))


def public_headers():
	"""[(library, source path, installed path)] of every header the SDK installs, but NOT_API's."""
	headers = []
	for project in projects():
		if project not in LIBRARIES:
			raise SystemExit(f"build.py: {project} is in sdk/janus/Makefile's PROJECTS but not in LIBRARIES: "
				"say in one line what it is")
		for src_dir, name, dest_dir in make_lists(JANUS / project / "build-files.mk"):
			source = (JANUS / project / src_dir / name).resolve()
			# env.mk installs to include/<dest><file>; dest is "./" or "./janus/" or "janus/".
			installed = re.sub(r"^(\./)+", "", Path(dest_dir, name).as_posix())
			if not source.is_file():
				raise SystemExit(f"build.py: {project} installs {source}, which doesn't exist")
			if Path(name).name in NOT_API:
				continue
			headers.append((project, source, installed))
	return headers


# -- The pages -----------------------------------------------------------------------------------------------------------

def github_slug(text):
	"""A heading's anchor as GitHub makes it: lower case, punctuation dropped but '-' and '_', spaces to '-'."""
	text = re.sub(r"`([^`]*)`", r"\1", text).strip().lower()
	text = re.sub(r"[^\w\- ]", "", text)
	return text.replace(" ", "-")


# HTML tags Doxygen's Markdown takes as tags; any other <word> in a guide's prose is text (<folder>, <sample>).
HTML_TAGS = {"a", "b", "br", "code", "em", "i", "img", "kbd", "p", "pre", "small", "strong", "sub", "sup", "table", "td",
	"th", "tr", "tt", "u", "details", "summary", "div", "span", "hr", "ul", "ol", "li"}


def fences(lines):
	"""(line, inside a code fence) for each line; the fence's own lines count as inside."""
	fence = None
	for line in lines:
		stripped = line.lstrip()
		m = re.match(r"(```+|~~~+)", stripped)
		if m:
			if fence is None:
				fence = m.group(1)[:3]
			elif stripped.startswith(fence):
				fence = None
				yield line, True
				continue
			yield line, True
			continue
		yield line, fence is not None


def prose(lines):
	"""A repository page's Markdown as Doxygen has to read it to show what GitHub shows: in the prose (not in code
	fences or `code`), '@word' and '\\word' are text, not Doxygen commands, and <word> is text unless it is an HTML
	tag."""
	def plain(part):
		part = re.sub(r"(?<![\\\w])([@\\])(?=[A-Za-z])", r"\\\1", part)
		return re.sub(r"<(/?)([A-Za-z][\w./-]*)([^<>]*)>",
			lambda m: m.group(0) if m.group(2).lower() in HTML_TAGS or m.group(3).startswith(":") else
				f"&lt;{m.group(1)}{m.group(2)}{m.group(3)}&gt;",
			part)
	result = []
	for line, code in fences(lines):
		if code:
			result.append(line)
			continue
		parts = re.split(r"(`+[^`]*`+)", line)
		result.append("".join(part if part.startswith("`") else plain(part) for part in parts))
	return result


def levels(text):
	"""Headings no deeper than one below the one before them (the title is level 1), as Doxygen's sections need: a
	README slice that starts at a ### under a page's title becomes ##."""
	result = []
	last = 1
	for line, code in fences(text.split("\n")):
		m = None if code else re.match(r"^(\s{0,3})(#{1,6})(\s.*)$", line)
		if m:
			level = min(len(m.group(2)), last + 1)
			last = level
			line = f"{m.group(1)}{'#' * level}{m.group(3)}"
		result.append(line)
	return "\n".join(result)


def label_of(text):
	"""A Doxygen label (letters, digits, '_') from a slug."""
	return re.sub(r"[^A-Za-z0-9_]", "_", text)


class Site:
	"""The pages being made: where each repository file and heading went, so links can follow them."""

	def __init__(self, out, problems):
		self.out = out
		self.pages = out / "pages"
		self.problems = problems
		# Repository path (posix) -> page label, for whole files that are pages.
		self.file_pages = {}
		# (repository path, GitHub slug) -> label of the heading in its page.
		self.anchors = {}
		# (repository path, GitHub slug) -> label of the page that has it.
		self.heading_pages = {}

	def write(self, label, text):
		self.pages.mkdir(parents=True, exist_ok=True)
		(self.pages / f"{label}.md").write_text(levels(text), encoding="utf-8", newline="\n")

	def heading_labels(self, source, page, lines):
		"""Gives every Markdown heading of lines (outside code) a label of its own page, and records where
		<source>#<slug> went. The page's own title is the caller's."""
		result = []
		fence = None
		for line in lines:
			stripped = line.lstrip()
			m_fence = re.match(r"(```+|~~~+)", stripped)
			if m_fence:
				if fence is None:
					fence = m_fence.group(1)[:3]
				elif stripped.startswith(fence):
					fence = None
				result.append(line)
				continue
			m = re.match(r"^(\s{0,3})(#{1,6})\s+(.*?)\s*#*\s*$", line) if fence is None else None
			if m and not re.search(r"\{#[^}]*\}\s*$", m.group(3)):
				# The slug of the heading as GitHub shows it: before prose() escaped it for Doxygen.
				slug = github_slug(m.group(3).replace("&lt;", "<").replace("&gt;", ">").replace("\\@", "@")
					.replace("\\\\", "\\"))
				label = label_of(f"{page}_{slug}")
				self.anchors[(source, slug)] = label
				self.heading_pages[(source, slug)] = page
				line = f"{m.group(1)}{m.group(2)} {m.group(3)} {{#{label}}}"
			result.append(line)
		return result

	def links(self, source, text, page):
		"""Every relative link of a page from repository file <source> pointed at its page in the site, or at the file
		on GitHub; a link to a file that doesn't exist is a problem."""
		base = (ROOT / source).parent
		out = []
		fence = None
		for number, line in enumerate(text.split("\n"), 1):
			stripped = line.lstrip()
			m_fence = re.match(r"(```+|~~~+)", stripped)
			if m_fence:
				if fence is None:
					fence = m_fence.group(1)[:3]
				elif stripped.startswith(fence):
					fence = None
				out.append(line)
				continue
			if fence is None:
				line = re.sub(r"(!?)\[((?:[^\[\]]|\[[^\]]*\])*)\]\(([^)\s]+)\)",
					lambda m: self.link(source, base, number, m, page), line)
			out.append(line)
		return "\n".join(out)

	def link(self, source, base, number, m, page):
		bang, words, target = m.group(1), m.group(2), m.group(3)
		if re.match(r"^[a-z]+:", target) or target.startswith("@ref") or target.startswith("mailto:"):
			return m.group(0)
		path, _, anchor = target.partition("#")
		if not path:
			key = (source, anchor)
			if key in self.anchors:
				return f"{bang}[{words}](@ref {self.anchors[key]})"
			self.problems.add("link", f"pages/{page}.md:{number} (from {source})", f"no heading #{anchor} in {source}")
			return words
		resolved = (base / path).resolve()
		try:
			rel = resolved.relative_to(ROOT).as_posix()
		except ValueError:
			self.problems.add("link", f"pages/{page}.md:{number} (from {source})", f"a link out of the repository: {target}")
			return words
		if not resolved.exists():
			self.problems.add("link", f"pages/{page}.md:{number} (from {source})", f"a link to a file that doesn't exist: {target}")
			return words
		if bang:
			# A picture shows on GitHub from its path and on the site from its name in IMAGES (Doxygen's IMAGE_PATH):
			# one kept anywhere else would show on one of them only.
			if resolved.parent != IMAGES.resolve():
				self.problems.add("link", f"pages/{page}.md:{number} (from {source})",
					f"a picture outside {IMAGES.relative_to(ROOT).as_posix()}: {target}")
				return words
			return f"![{words}]({resolved.name})"
		if anchor and (rel, anchor) in self.anchors:
			return f"{bang}[{words}](@ref {self.anchors[(rel, anchor)]})"
		if rel in self.file_pages:
			if anchor:
				self.problems.add("link", f"pages/{page}.md:{number} (from {source})", f"no heading #{anchor} in {rel}")
			return f"{bang}[{words}](@ref {self.file_pages[rel]})"
		url = (TREE if resolved.is_dir() else BLOB) + rel + (f"#{anchor}" if anchor else "")
		return f"{bang}[{words}]({url})"


def page_text(lines):
	"""The lines of a slice dedented by what they share (the README's list items are indented 3), with no blank lines at
	either end."""
	text = textwrap.dedent("\n".join(lines))
	return text.strip("\n")


def sample_folders(samples=None):
	"""The samples' folders, by name."""
	return sorted(p.parent for p in (samples or SAMPLES).glob("*/CMakeLists.txt"))


def load_guides(samples=None):
	"""guides.json with a page more for each sample that has one: its title is the page's, and its line in llms.txt is the
	page's first sentence."""
	guides = json.loads((DOCS / "guides.json").read_text(encoding="utf-8"))
	for folder in sample_folders(samples):
		page = folder / SAMPLE_PAGE
		if not page.is_file():
			continue
		title, _, text = page.read_text(encoding="utf-8").replace("\r", "").strip().partition("\n")
		first = re.split(r"(?<=[.!?])\s", " ".join(text.strip().split("\n\n")[0].split()), maxsplit=1)[0]
		guides["pages"].append({"label": f"sample_{label_of(folder.name)}", "title": f"{folder.name}: {title.lstrip('# ')}",
			"library": SAMPLES_LIBRARY, "guide": page.relative_to(ROOT).as_posix(), "about": first.rstrip(".")})
	return guides


def sample_check(problems, samples=None):
	"""#1075's rule: every sample has its page, which has the sections of all of them; the repository's files it names in
	a command are there; and the calls it sends the reader to are in the sample's source, so a page that the source left
	behind fails."""
	for folder in sample_folders(samples):
		where = f"sdk/samples/{folder.name}/{SAMPLE_PAGE}:1"
		if not (folder / SAMPLE_PAGE).is_file():
			problems.add("sample", where, f"the sample {folder.name} has no page")
			continue
		text = (folder / SAMPLE_PAGE).read_text(encoding="utf-8").replace("\r", "")
		if not text.startswith("# "):
			problems.add("sample", where, "the page doesn't start with its title")
		sections = dict(re.findall(r"^## (.+?)\s*\n(.*?)(?=^## |\Z)", text, re.S | re.M))
		for name in SAMPLE_SECTIONS:
			if not sections.get(name, "").strip():
				problems.add("sample", where, f"nothing under '## {name}'")
		for command in re.findall(r"^[ \t]*```[^\n]*\n(.*?)^[ \t]*```", text, re.S | re.M):
			for path in re.findall(r"(?<![\w/.])sdk/[\w./-]+", command):
				if not (ROOT / path).exists():
					problems.add("sample", where, f"a command names {path}, which isn't there")
		# Without its comments: a call that is only told of isn't one to read.
		source = "\n".join(re.sub(r"/\*.*?\*/|//[^\n]*", "", f.read_text(encoding="utf-8"), flags=re.S)
			for f in sorted(folder.iterdir()) if f.suffix in (".c", ".cpp", ".h"))
		for name in re.findall(r"`(\w+)\(\)`", sections.get("What to read", "")):
			if not re.search(rf"\b{name}\b", source):
				problems.add("sample", where, f"{name}() is not in the sample's source")


def readme_slices(site, guides):
	"""sdk/README.md cut at guides.json's cuts, each slice to its page: [(page label, [lines])] in the README's order.
	Every line goes to some page: a slice runs from its cut to the next."""
	readme = ROOT / "sdk" / "README.md"
	lines = readme.read_text(encoding="utf-8").replace("\r", "").split("\n")
	pages = {p["label"] for p in guides["pages"]}
	starts = []
	for cut in guides["cuts"]:
		if cut["page"] not in pages:
			raise SystemExit(f"build.py: guides.json: a cut to page {cut['page']}, which isn't in its pages")
		found = [i for i, line in enumerate(lines) if line.strip().startswith(cut["at"])]
		if len(found) != 1:
			raise SystemExit(f"build.py: guides.json: the cut '{cut['at']}' is on {len(found)} lines of sdk/README.md, "
				"not one: the README changed, move the cut")
		starts.append((found[0], cut["page"]))
	starts.sort()
	if not starts or starts[0][0] != 0:
		raise SystemExit("build.py: guides.json: the first cut isn't sdk/README.md's first line")
	slices = []
	for n, (start, page) in enumerate(starts):
		end = starts[n + 1][0] if n + 1 < len(starts) else len(lines)
		slices.append((page, lines[start:end]))
	return slices


def page_lines(source):
	"""A page's file without its title, which guides.json gives, and without the header comment a file of the agent
	skill starts with (its name, version and dates)."""
	text = (ROOT / source).read_text(encoding="utf-8").replace("\r", "")
	text = re.sub(r"\A\s*<!--.*?-->\s*", "", text, flags=re.S)
	lines = text.split("\n")
	return lines[1:] if lines[0].startswith("# ") else lines


def guide_pages(site, guides):
	"""The guides: each page its guide and its library's own README first (those it has), then its slices of
	sdk/README.md in order. Returns [(library, label, title, about)]."""
	slices = readme_slices(site, guides)
	readme = "sdk/README.md"
	# The headings first, all of them, so a link from any page to any heading finds it.
	body = {p["label"]: [] for p in guides["pages"]}
	for page, lines in slices:
		body[page].append(site.heading_labels(readme, page, prose(page_text(lines).split("\n"))))
	files = {}
	for p in guides["pages"]:
		files[p["label"]] = []
		for own in (p[key] for key in PAGE_FILES if key in p):
			files[p["label"]].append((own, site.heading_labels(own, p["label"], prose(page_lines(own)))))
			site.file_pages[own] = p["label"]
	site.file_pages[readme] = "guides"
	# Then the links, each part from its own file (a library's README links from its folder, the slices from sdk/).
	result = []
	for p in guides["pages"]:
		label = p["label"]
		parts = [f"# {p['title']} {{#{label}}}", ""]
		for own, lines in files[label]:
			parts += [site.links(own, "\n".join(lines), label), ""]
		if "guide" in p and body[label]:
			parts += [f"## {CHECKS_TITLE} {{#{label}_checks}}", ""]
		for lines in body[label]:
			parts += [site.links(readme, "\n".join(lines), label), ""]
		site.write(label, "\n".join(parts))
		result.append((p["library"], label, p["title"], p["about"]))
	index = ["# Guides {#guides}", "",
		"How each part of the SDK is used, and the measurements and checks that back it. [The manual's "
		"contents](@ref guide_manual) says which one to read for what you want to do; each library's functions are in "
		"[the reference](@ref reference).", ""]
	for library in ["general", *LIBRARIES, SAMPLES_LIBRARY]:
		mine = [(label, title) for lib, label, title, _ in result if lib == library]
		if not mine:
			continue
		index.append({"general": "- **The SDK as a whole**", SAMPLES_LIBRARY: "- **The samples**"}.get(library, f"- **{library}**"))
		for label, title in mine:
			index.append(f"  - @subpage {label}")
	site.write("guides", "\n".join(index) + "\n")
	return result


def reference_pages(site, headers):
	"""One page a library: what it is and its headers, each linked to its reference. The index page lists them."""
	index = ["# Reference {#reference}", "",
		"Every public header of the SDK, by library, as a program includes it. Each function, structure, constant and "
		"register has its page from the header's own comments (#44): what it does, its parameters, what it returns, the "
		"chip it touches, its cost and an example.", ""]
	for library, what in LIBRARIES.items():
		mine = [installed for lib, _, installed in headers if lib == library]
		if not mine:
			continue
		label = f"ref_{library}"
		lines = [f"# {library} {{#{label}}}", "", f"{what[0].upper()}{what[1:]}.", ""]
		if library == "libsgl":
			lines += ["Its guide, the SGL face over our libraries and every SGL exception: @ref sgl_exceptions.", ""]
		lines += ["| header | |", "| --- | --- |"]
		for installed in mine:
			lines.append(f"| @ref {installed} \"{installed}\" | `#include <{installed}>` |")
		site.write(label, "\n".join(lines) + "\n")
		index.append(f"- @subpage {label} \u2014 {what}")
	site.write("reference", "\n".join(index) + "\n")


def sgl_exceptions_page(site):
	"""Every `SGL exception` comment in libsgl's code, where it is and its first sentence: the list #662 asks for, made
	from the code so it can't fall behind it."""
	rows = []
	# This checkout's libsgl, like the other pages (--headers-from changes only the headers).
	libsgl = ROOT / "sdk" / "janus" / "libsgl"
	for path in sorted(libsgl.rglob("*")):
		if path.suffix not in (".c", ".h", ".sx", ".s") or not path.is_file():
			continue
		lines = path.read_text(encoding="utf-8", errors="replace").replace("\r", "").split("\n")
		for number, line in enumerate(lines, 1):
			m = re.match(r"^\s*(?:/\*+|\*|//)\s*(SGL exception\b.*)$", line)
			if not m:
				continue
			# The sentence goes on in the comment's next lines, up to its first full stop.
			words = [m.group(1)]
			k = number
			while not re.search(r"\.(\s|$)", " ".join(words)) and k < len(lines) and len(words) < 6:
				nxt = re.match(r"^\s*(?:\*|//)\s?(.*)$", lines[k])
				if not nxt or nxt.group(1).startswith("/") or not nxt.group(1).strip():
					break
				words.append(nxt.group(1).strip())
				k += 1
			sentence = " ".join(words)
			sentence = re.split(r"(?<=\.)\s", sentence, maxsplit=1)[0].rstrip("*/ ").strip()
			rel = path.relative_to(ROOT).as_posix()
			sentence = sentence.replace("|", "\\|")
			rows.append(f"| [{path.name}:{number}]({BLOB}{rel}#L{number}) | {sentence} |")
	lines = ["# libsgl's SGL exceptions {#sgl_exceptions}", "",
		"libsgl is the transition (CLAUDE.md, \"OUR LIBRARIES REPLACE SEGA'S\"): a program written for SGL builds "
		"unchanged against it and runs on our libraries. Where SGL's result differs from ours by an error of SGL's, ours "
		"stays right and libsgl keeps SGL's behaviour on top, marked `SGL exception` in its code. This is every one of "
		f"them, {len(rows)}, read from the code when the site is built; how each was found and what it answers for is "
		"[libsgl's guide](@ref lib_libsgl).", "",
		"| where | the exception |", "| --- | --- |"] + rows
	site.write("sgl_exceptions", "\n".join(lines) + "\n")
	return len(rows)


def main_page(site):
	"""Getting started (sdk/GETTING_STARTED.md) as the site's first page, with the way on at its end."""
	source = "sdk/GETTING_STARTED.md"
	text = (ROOT / source).read_text(encoding="utf-8").replace("\r", "")
	lines = text.split("\n")
	if not lines[0].startswith("# "):
		raise SystemExit(f"build.py: {source} doesn't start with its title")
	lines[0] = lines[0] + " {#mainpage}"
	site.file_pages[source] = "index"
	lines = [lines[0]] + site.heading_labels(source, "start", prose(lines[1:]))
	lines += ["", "## The rest of the site", "",
		"- [The manual's contents](@ref guide_manual) \u2014 which page to read for what you want to do.",
		"- @subpage guides \u2014 how each part of the SDK is used, per library.",
		"- @subpage reference \u2014 every public header, function, structure and constant.",
		"- @subpage sgl_exceptions \u2014 what libsgl, the transition from SGL, keeps of SGL's errors.", ""]
	return "\n".join(lines)


def manual_check(site, guides, headers, problems):
	"""#23's rule: the manual's contents name every page of the guides and every library, so a new one can't be left out of
	it in silence. A page with a file of its own is named by a link to it; one made of sdk/README.md alone, by a link to
	one of its headings there or, when it has none, by its title."""
	source, readme = "sdk/docs/MANUAL.md", "sdk/README.md"
	text = (ROOT / source).read_text(encoding="utf-8").replace("\r", "")
	targets, pages = set(), set()
	for m in re.finditer(r"\]\(([^)#\s]*)(?:#([^)\s]*))?\)", text):
		target = ((ROOT / source).parent / m.group(1)).resolve()
		targets.add(target)
		if target == (ROOT / readme).resolve() and m.group(2):
			pages.add(site.heading_pages.get((readme, m.group(2))))
	for p in guides["pages"]:
		mine = [p[key] for key in PAGE_FILES if key in p]
		if source in mine:
			continue
		if not (any((ROOT / own).resolve() in targets for own in mine) if mine else p["label"] in pages or p["title"] in text):
			problems.add("manual", f"{source}:1", f"the page {p['label']} ({', '.join(mine) or readme}) is not in the manual's contents")
	for library in sorted({lib for lib, _, _ in headers}):
		if not re.search(rf"\b{library}\b", text):
			problems.add("manual", f"{source}:1", f"{library} is not in the manual's contents")


def llms_index(out, guides, headers, problems):
	"""llms.txt at the site's root: one line a page, its title, its address in the site and what it holds, as
	https://llmstxt.org writes them, for a program that reads the site (docs.xbox.com has one, docs/research.md, #440).
	Doxygen names a page's file, so it is read from its index.xml; a page with no file is a problem."""
	files = {}
	include = (out / "include").resolve()
	for compound in ElementTree.parse(out / "xml" / "index.xml").iter("compound"):
		kind, name, page = compound.get("kind"), compound.findtext("name"), compound.get("refid")
		if kind == "file":
			# Two headers may have one name (vdp1/map.h and vdp2/map.h): a file is known by its place.
			where = ElementTree.parse(out / "xml" / f"{page}.xml").find("compounddef/location").get("file")
			where = Path(where) if Path(where).is_absolute() else include / where
			name = os.path.relpath(where.resolve(), include).replace("\\", "/")
		if kind in ("page", "file"):
			files[(kind, name)] = page + ".html"
	# What a comment's line starts with, in the two styles of the headers.
	lead = r"(?:///|//!|\*(?!/))?[ \t]*"
	briefs = {}
	for library, source, installed in headers:
		text = source.read_text(encoding="utf-8", errors="replace")
		m = re.search(rf"[@\\]brief\s+(.*?)(?=\n\s*{lead}(?:\n|[@\\]\w)|\n\s*[^\s/*]|\*/)", text[text.find("@file"):],
			re.S) if "@file" in text else None
		words = re.sub(rf"\s*\n\s*{lead}", " ", m.group(1)).strip() if m else ""
		briefs[installed] = re.split(r"(?<=\.)\s", words, maxsplit=1)[0]
	count = 0

	def line(kind, name, title, about):
		nonlocal count
		address = "index.html" if (kind, name) == ("page", "index") else files.get((kind, name))
		if address is None or not (out / "html" / address).is_file():
			problems.add("llms.txt", f"{name}:1", "no page of the site for it")
			return []
		count += 1
		return [f"- [{title}]({address})" + (f": {about}" if about else "")]

	lines = ["# Janus", "",
		"> The Sega Saturn SDK of saturn-fullset: C and C++ libraries for the console's two SH-2s, its video, sound and CD "
		"chips, the build that makes a disc, and an emulator that checks it.", "",
		"Every page of the documentation. The addresses are relative to this file: they work from the disk as on the "
		"site.", "", "## Start", ""]
	lines += line("page", "index", "Getting started", "from nothing to a disc of your own in the emulator and on a console")
	samples = [p for p in guides["pages"] if p["library"] == SAMPLES_LIBRARY]
	lines += ["", "## Guides", ""]
	for p in guides["pages"]:
		if p not in samples:
			lines += line("page", p["label"], p["title"], p["about"])
	lines += line("page", "sgl_exceptions", "libsgl's SGL exceptions", "what libsgl, the transition from SGL, keeps of SGL's errors")
	lines += ["", "## Samples: whole programs, in sdk/samples", ""]
	for p in samples:
		lines += line("page", p["label"], p["title"], p["about"])
	for library, what in LIBRARIES.items():
		lines += ["", f"## Reference: {library}, {what}", ""]
		for lib, _, installed in headers:
			if lib == library:
				lines += line("file", installed, installed, briefs[installed])
	(out / "html" / "llms.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
	return count


# -- Doxygen -------------------------------------------------------------------------------------------------------------

def find_doxygen(given):
	for candidate in (given, os.environ.get("JANUS_DOXYGEN"), shutil.which("doxygen")):
		if candidate and Path(candidate).is_file():
			return candidate
	raise SystemExit("build.py: Doxygen not found: give --doxygen PATH or JANUS_DOXYGEN, or put doxygen on PATH. The "
		f"site is made with {DOXYGEN_VERSION}: https://github.com/doxygen/doxygen/releases (sdk/docs/README.md)")


def doxygen_version(doxygen):
	out = subprocess.run([doxygen, "--version"], capture_output=True, text=True, check=True).stdout.strip()
	m = re.match(r"(\d+)\.(\d+)\.(\d+)", out)
	if not m:
		raise SystemExit(f"build.py: can't read Doxygen's version from '{out}'")
	version = tuple(int(x) for x in m.groups())
	if version[:2] < DOXYGEN_OLDEST:
		raise SystemExit(f"build.py: Doxygen {out} is older than {DOXYGEN_OLDEST[0]}.{DOXYGEN_OLDEST[1]}, which the "
			"Doxyfile needs (MARKDOWN_ID_STYLE)")
	return out.split()[0]


def run_doxygen(doxygen, out, inputs, mainpage, problems, copies):
	"""Doxygen with sdk/docs/Doxyfile and this build's own settings on top; its warnings into problems, each naming the
	file in the repository (a copied header by its source)."""
	html = out / "html"
	if html.exists():
		shutil.rmtree(html)
	if (out / "xml").exists():
		shutil.rmtree(out / "xml")
	log = out / "doxygen-warnings.log"
	if log.exists():
		log.unlink()
	awesome = DOCS / "doxygen-awesome-css"
	if not (awesome / "doxygen-awesome.css").is_file():
		raise SystemExit("build.py: sdk/docs/doxygen-awesome-css is empty: git submodule update --init "
			"sdk/docs/doxygen-awesome-css")
	settings = {
		"OUTPUT_DIRECTORY": out.as_posix(),
		"INPUT": " ".join(f'"{p.as_posix()}"' for p in inputs),
		"STRIP_FROM_PATH": f'"{(out / "include").as_posix()}" "{(out / "pages").as_posix()}"',
		"STRIP_FROM_INC_PATH": f'"{(out / "include").as_posix()}"',
		"INCLUDE_PATH": f'"{(out / "include").as_posix()}"',
		"USE_MDFILE_AS_MAINPAGE": f'"{mainpage.as_posix()}"',
		"WARN_LOGFILE": f'"{log.as_posix()}"',
		"HTML_EXTRA_STYLESHEET": " ".join(f'"{(awesome / n).as_posix()}"' for n in
			("doxygen-awesome.css", "doxygen-awesome-sidebar-only.css")),
		"LAYOUT_FILE": f'"{(DOCS / "DoxygenLayout.xml").as_posix()}"',
		"IMAGE_PATH": f'"{IMAGES.as_posix()}"',
	}
	# The XML is what examples() reads: every function's documentation as Doxygen parsed it (#44).
	settings.update({"GENERATE_XML": "YES", "XML_OUTPUT": "xml", "XML_PROGRAMLISTING": "NO"})
	config = f'@INCLUDE = "{(DOCS / "Doxyfile").as_posix()}"\n' + "".join(f"{k} = {v}\n" for k, v in settings.items())
	(out / "Doxyfile.build").write_text(config, encoding="utf-8")
	done = subprocess.run([doxygen, (out / "Doxyfile.build").as_posix()], cwd=ROOT, capture_output=True, text=True)
	if done.returncode != 0:
		sys.stdout.write(done.stdout + done.stderr)
		raise SystemExit(f"build.py: Doxygen failed ({done.returncode})")
	text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""
	# A warning is one line "file:line: warning: text" and the lines after it that don't start another.
	current = None
	for line in text.replace("\r", "").split("\n"):
		m = re.match(r"^(.*?):(\d+): (warning|error): (.*)$", line)
		if m:
			current = [m.group(1), m.group(2), m.group(4)]
			path = m.group(1).replace("\\", "/")
			if re.match(r"^<\w+>$", path):
				# A member Doxygen gives no file for: the copy that declares it, by its name at a line's start or
				# after its return type.
				path, current[1] = where_declared(path[1:-1], copies, m.group(2))
			for copy, source in copies.items():
				if path.lower() == copy.lower():
					path = source
					break
			else:
				try:
					path = Path(path).resolve().relative_to(ROOT).as_posix()
				except ValueError:
					pass
			# An unnamed bit-field (`unsigned int :14;`, padding) comes out named by its type: no C name can be a type
			# keyword, so the warning is always padding, which has nothing to document.
			if re.match(r"Member (?:int|char|short|long|unsigned|signed) \(variable\) of (?:struct|union) ", m.group(4)):
				current = None
				continue
			kind = "undocumented" if "is not documented" in m.group(4) or "is missing" in m.group(4) else \
				"parameters" if "parameters of member" in m.group(4) or "parameter" in m.group(4) else \
				"link" if "unable to resolve reference" in m.group(4) or "link request" in m.group(4) else "doxygen"
			problems.add(kind, f"{path}:{current[1]}", m.group(4))
		elif line.strip() and problems.items and current:
			kind, where, said = problems.items[-1]
			problems.items[-1] = (kind, where, said + " " + line.strip())


def where_declared(name, copies, line_no):
	"""(copy, line) of the first line of a public header that declares or defines name, or (<name>, line_no)."""
	pattern = re.compile(rf"^(?:[\w\s\*]*[\s\*])?{re.escape(name)}\s*\(|^#\s*define\s+{re.escape(name)}\b|"
		rf"^\}}.*\b{re.escape(name)}\s*;")
	for copy in copies:
		for number, line in enumerate(Path(copy).read_text(encoding="utf-8", errors="replace").split("\n"), 1):
			if pattern.search(line):
				return copy, str(number)
	return f"<{name}>", line_no


def copy_headers(out, headers):
	"""The public headers into <out>/include as the install lays them out. Returns {copy (posix): source in the
	repository (posix)}."""
	include = out / "include"
	if include.exists():
		shutil.rmtree(include)
	copies = {}
	for _, source, installed in headers:
		target = include / installed
		target.parent.mkdir(parents=True, exist_ok=True)
		shutil.copyfile(source, target)
		copies[target.resolve().as_posix()] = source.relative_to(JANUS.parents[1]).as_posix()
	return copies


def has_file_block(text):
	"""Whether a header has a Doxygen comment (/** */, /*! */, /// or //!) with @file or \\file starting one of its
	lines, as Doxygen takes it: the word inside a sentence, or in a plain /* */ comment, documents nothing."""
	for block in re.finditer(r"/\*[*!](.*?)\*/", text, re.S):
		if re.search(r"(?:^|\n)[ \t]*\*?[ \t]*[@\\]file\b", block.group(1)):
			return True
	return re.search(r"^[ \t]*//[/!][ \t]*[@\\]file\b", text, re.M) is not None


def file_blocks(copies, problems, as_if=False):
	"""#44's own rule: a public header with no @file block. Doxygen says nothing of an undocumented file's functions,
	macros and types unless they are in a group (measured with 1.18.0), so without this rule a header with no comments
	at all would pass. as_if: the copy gets an empty @file block, so Doxygen also lists what the header's members
	lack (the header still counts here)."""
	for copy, source in copies.items():
		path = Path(copy)
		text = path.read_text(encoding="utf-8", errors="replace")
		if not has_file_block(text):
			problems.add("no @file", f"{source}:1", "a public header with no @file block: Doxygen documents none of "
				"its members that aren't in a group, and warns of none")
			if as_if:
				# At the end, so every line keeps its number (a block anywhere in the file documents it).
				path.write_text(text.rstrip("\n") + "\n/** @file */\n", encoding="utf-8", newline="")


def examples(out, copies, problems):
	"""#44's example rule: every documented function of a public header shows a use, as a section titled Example
	that holds a code block. It is written `### Example` and then `@code{.c} ... @endcode`: clangd's hover
	(CommentFormat: Doxygen, the template's .clangd) shows that heading as a title, where `@par Example` comes out
	as "**@par** `Example`" (#867, clangd 23.1). Read from Doxygen's XML, so a function counts as Doxygen documents
	it (an undocumented one is already a warning of its own). Returns how many functions it read."""
	by_copy = {os.path.normcase(os.path.normpath(copy)): source for copy, source in copies.items()}
	# clangd joins a heading to the paragraph above it unless a blank comment line comes between: under a @return the
	# title shows in Returns and the code in Details (clangd 23.1). Doxygen makes the section either way, so this is
	# read from the text.
	for copy, source in copies.items():
		lines = Path(copy).read_text(encoding="utf-8", errors="replace").split("\n")
		for number, line in enumerate(lines[1:], 2):
			if re.match(r"^\s*(?:///|//!|\*)?\s*### Example\s*$", line) and not (
					re.match(r"^\s*(?:///|//!|\*)?\s*$", lines[number - 2]) or re.search(r"/\*[*!]\s*$", lines[number - 2])):
				problems.add("no example", f"{source}:{number}", "### Example right under a line of text: clangd's hover "
					"joins the title to that paragraph; a blank comment line goes before it")
	include = out / "include"
	seen = set()
	for compound in sorted((out / "xml").glob("*.xml")):
		if compound.name in ("index.xml", "Doxyfile.xml"):
			continue
		# A struct's or a union's "functions" are macro uses in its body that Doxygen doesn't expand (peripheral.h's
		# REPR, TAILQ_ENTRY): a C struct has no functions.
		members = [m for c in ElementTree.parse(compound).iter("compounddef") if c.get("kind") not in ("struct", "union")
			for m in c.iter("memberdef")]
		for member in members:
			if member.get("kind") != "function" or member.get("id") in seen:
				continue
			location = member.find("location")
			if location is None:
				continue
			where = Path(location.get("file", ""))
			if not where.is_absolute():
				where = include / where
			source = by_copy.get(os.path.normcase(os.path.normpath(where)))
			if source is None:
				continue
			seen.add(member.get("id"))
			detail = member.find("detaileddescription")
			if not "".join(member.find("briefdescription").itertext()).strip() and \
					(detail is None or not "".join(detail.itertext()).strip()):
				continue	# undocumented: Doxygen's own warning names it

			sections = [] if detail is None else [s for s in detail.iter() if s.tag.startswith("sect")
				and (s.findtext("title") or "").strip() == "Example"]
			if any(s.find(".//programlisting") is not None for s in sections):
				continue
			name = member.findtext("name")
			par = detail is not None and any(s.get("kind") == "par" and (s.findtext("title") or "").strip() == "Example"
				for s in detail.iter("simplesect"))
			problems.add("no example", f"{source}:{location.get('line', '1')}",
				f"{name}: " + ("its example is under @par Example, which clangd's hover shows as '@par': write "
				"### Example" if par else "no example: ### Example, then the use in @code{.c} ... @endcode"))
	return len(seen)


# -- The command ---------------------------------------------------------------------------------------------------------

def build(doxygen, out, headers, as_if=False):
	"""Copies, pages and Doxygen into out. Returns the Problems and how many SGL exceptions the site lists."""
	problems = Problems()
	out.mkdir(parents=True, exist_ok=True)
	copies = copy_headers(out, headers)
	file_blocks(copies, problems, as_if)
	site = Site(out, problems)
	if site.pages.exists():
		shutil.rmtree(site.pages)
	site.pages.mkdir(parents=True)
	guides = load_guides()
	main = main_page(site)
	guide_pages(site, guides)
	manual_check(site, guides, headers, problems)
	sample_check(problems)
	reference_pages(site, headers)
	n_sgl = sgl_exceptions_page(site)
	site.write("index", site.links("sdk/GETTING_STARTED.md", main, "index"))
	run_doxygen(doxygen, out, [out / "include", site.pages], site.pages / "index.md", problems, copies)
	n_functions = examples(out, copies, problems)
	n_index = llms_index(out, guides, headers, problems)
	return problems, n_sgl, n_functions, n_index


def report(problems, limit):
	"""The problems, grouped by kind, the first <limit> of each; the totals line."""
	kinds = {}
	for kind, where, text in problems.items:
		kinds.setdefault(kind, []).append((where, text))
	for kind, items in kinds.items():
		print(f"{kind}: {len(items)}")
		for where, text in items[:limit]:
			print(f"    {where}: {text}")
		if len(items) > limit:
			print(f"    ... {len(items) - limit} more (all of them in the log)")


def control(args, doxygen):
	"""#44's, #662's and #23's control: the same Doxyfile and rules over seven headers made here, each alone. The undocumented
	function, the broken reference, the header with no @file, the function with no example, the one whose example
	is under @par and the one whose example heading is joined to its @return must fail; the documented twin must
	pass, or the check fails everything."""
	base = (args.out.parent / "docs-control").resolve()
	# Each run from nothing: no page or log of an earlier one.
	shutil.rmtree(base, ignore_errors=True)
	example = " *\n * ### Example\n * @code{.c}\n * docs_control_documented(1);\n * @endcode\n"
	cases = {
		"undocumented": ("/**\n * @file control.h\n * @brief The control's header.\n */\n\n"
			"/**\n * @brief A documented function.\n * @param x A number.\n" + example + " */\nvoid docs_control_documented(int x);\n\n"
			"void docs_control_undocumented(int x);\n", 1, "docs_control_undocumented"),
		"documented": ("/**\n * @file control.h\n * @brief The control's header.\n */\n\n"
			"/**\n * @brief A documented function.\n * @param x A number.\n" + example + " */\nvoid docs_control_documented(int x);\n\n"
			"/**\n * @brief The other one, documented too.\n * @param x A number.\n" + example + " */\n"
			"void docs_control_undocumented(int x);\n", 0, None),
		"broken reference": ("/**\n * @file control.h\n * @brief The control's header.\n */\n\n"
			"/**\n * @brief A documented function that sends the reader to a name nobody declares: @ref docs_control_missing.\n"
			" * @param x A number.\n" + example + " */\nvoid docs_control_documented(int x);\n", 1, "docs_control_missing"),
		"no @file": ("/**\n * @brief A documented function in a header with no file block.\n * @param x A number.\n" + example
			+ " */\n"
			"void docs_control_documented(int x);\n\nvoid docs_control_undocumented(int x);\n", 1, "no @file"),
		"no example": ("/**\n * @file control.h\n * @brief The control's header.\n */\n\n"
			"/**\n * @brief A documented function.\n * @param x A number.\n" + example + " */\nvoid docs_control_documented(int x);\n\n"
			"/**\n * @brief Documented, with its parameter, and no use shown.\n * @param x A number.\n */\n"
			"void docs_control_unshown(int x);\n", 1, "docs_control_unshown"),
		"example under @par": ("/**\n * @file control.h\n * @brief The control's header.\n */\n\n"
			"/**\n * @brief A documented function.\n * @param x A number.\n" + example + " */\nvoid docs_control_documented(int x);\n\n"
			"/**\n * @brief Documented, its use under a @par.\n * @param x A number.\n * @par Example\n * @code{.c}\n"
			" * docs_control_par(1);\n * @endcode\n */\nvoid docs_control_par(int x);\n", 1, "docs_control_par"),
		"example joined to @return": ("/**\n * @file control.h\n * @brief The control's header.\n */\n\n"
			"/**\n * @brief A documented function.\n * @param x A number.\n" + example + " */\nvoid docs_control_documented(int x);\n\n"
			"/**\n * @brief Documented, its example right under its @return.\n * @param x A number.\n * @return x.\n"
			" * ### Example\n * @code{.c}\n * int y = docs_control_joined(1);\n * @endcode\n */\nint docs_control_joined(int x);\n",
			1, "joins the title"),
	}
	ok = True
	# The manual's rule (#23), with no Doxygen: the contents as they are pass, and a page and a library nobody put in
	# them fail.
	guides = load_guides()
	headers = public_headers()
	for name, extra, more, expected in (("the manual as it is", [], [], 0),
			("a page the manual doesn't name", [{"label": "docs_control", "title": "The control's page", "library": "general",
				"guide": "sdk/docs/README.md.control"}], [], 1),
			("a library the manual doesn't name", [], [("libcontrol", None, None)], 1)):
		problems = Problems()
		site = Site(base / "manual", problems)
		site.pages.mkdir(parents=True, exist_ok=True)
		guide_pages(site, guides)
		problems.items.clear()
		manual_check(site, {**guides, "pages": guides["pages"] + extra}, headers + more, problems)
		behaves = problems.count() == expected
		ok = ok and behaves
		print(f"{'ok' if behaves else 'FAIL':4} control '{name}': {problems.count()} warnings (it must give {expected})")
	# The samples' rule (#1075): a sample with its page passes, and each thing a page may lack fails, alone.
	page = ("# A control\n\nIt shows nothing.\n\n## On the screen\n\nNothing.\n\n## Building and running\n\n```\n"
		"py sdk/docs/build.py\n```\n\n## What to read\n\n`docs_control()`.\n\n## On the console\n\nNot seen yet.\n")
	for name, text, needle in (("a sample with its page", page, None), ("a sample with no page", None, "has no page"),
			("a page with no screen", page.replace("Nothing.\n", "\n"), "On the screen"),
			("a page whose command names no file", page.replace("docs/build.py", "docs/built.py"), "sdk/docs/built.py"),
			("a page with a call the sample doesn't make", page.replace("docs_control()", "docs_told()"), "docs_told")):
		folder = base / "samples" / label_of(name) / "control"
		folder.mkdir(parents=True)
		(folder / "CMakeLists.txt").write_text("", encoding="utf-8")
		(folder / "main.c").write_text("// docs_told()\nint main(void) { return docs_control(); }\n", encoding="utf-8")
		if text is not None:
			(folder / SAMPLE_PAGE).write_text(text, encoding="utf-8")
		problems = Problems()
		sample_check(problems, folder.parent)
		expected = 0 if needle is None else 1
		behaves = problems.count() == expected and (needle is None or needle in problems.items[0][2])
		ok = ok and behaves
		print(f"{'ok' if behaves else 'FAIL':4} control '{name}': {problems.count()} warnings (it must give {expected})")
	for name, (text, expected, needle) in cases.items():
		folder = base / re.sub(r"[^a-z]+", "_", name)
		src = folder / "src"
		src.mkdir(parents=True, exist_ok=True)
		header = src / "control.h"
		header.write_text(text, encoding="utf-8", newline="\n")
		mainpage = folder / "index.md"
		mainpage.write_text("# The control {#mainpage}\n\nThe check's control (#44).\n", encoding="utf-8")
		problems = Problems()
		copies = {}
		include = folder / "include"
		if include.exists():
			shutil.rmtree(include)
		(include / "janus").mkdir(parents=True)
		copy = include / "janus" / "control.h"
		shutil.copyfile(header, copy)
		copies[copy.resolve().as_posix()] = f"(control {name})/control.h"
		file_blocks(copies, problems)
		(folder / "pages").mkdir(exist_ok=True)
		run_doxygen(doxygen, folder, [include, mainpage], mainpage, problems, copies)
		examples(folder, copies, problems)
		code = 1 if problems.count() else 0
		said = " ".join(f"{k} {w}: {t}" for k, w, t in problems.items)
		behaves = code == expected and (needle is None or needle in said)
		ok = ok and behaves
		print(f"{'ok' if behaves else 'FAIL':4} control '{name}': {problems.count()} warnings, the check "
			f"{'fails' if code else 'passes'} (it must {'fail' if expected else 'pass'}"
			f"{f', naming {needle}' if needle else ''})")
		for kind, where, text in problems.items:
			print(f"    {kind} {where}: {text}")
	print(f"control: {'PASS' if ok else 'FAIL'}")
	return 0 if ok else 1


def main():
	global JANUS
	parser = argparse.ArgumentParser(description="The SDK's documentation site, and #44's check.")
	parser.add_argument("--doxygen", help="Doxygen's program (default $JANUS_DOXYGEN, then doxygen on PATH)")
	parser.add_argument("--out", type=Path, default=ROOT / "build" / "docs", help="where it goes (default build/docs)")
	parser.add_argument("--check", action="store_true", help="exit 1 on any warning (#44, #662)")
	parser.add_argument("--control", action="store_true", help="#44's control instead of the site")
	parser.add_argument("--as-if-files", action="store_true", help="give each header with no @file block one in its copy, "
		"so the warnings show what its members lack too (each such header is still a problem)")
	parser.add_argument("--headers-from", type=Path, help="a checkout whose sdk/janus headers are documented instead of "
		"this one's (the pages, Doxyfile and guides stay this one's): to check another branch's comments")
	parser.add_argument("--list", type=int, default=20, help="how many of each kind of warning to print (default 20)")
	args = parser.parse_args()
	args.out = args.out.resolve()

	start = time.monotonic()
	doxygen = find_doxygen(args.doxygen)
	version = doxygen_version(doxygen)
	print(f"Doxygen {version} ({doxygen})" + ("" if version == DOXYGEN_VERSION else
		f"; the site is made with {DOXYGEN_VERSION}, another version may warn differently"), flush=True)
	if args.control:
		return control(args, doxygen)

	if args.headers_from:
		JANUS = (args.headers_from / "sdk" / "janus").resolve()
		print(f"headers from {JANUS.as_posix()}", flush=True)
	headers = public_headers()
	print(f"{len(headers)} public headers in {len(set(h[0] for h in headers))} libraries", flush=True)
	problems, n_sgl, n_functions, n_index = build(doxygen, args.out, headers, args.as_if_files)
	# Doxygen's order of warnings differs between runs and platforms: by file, line and text, so two runs compare.
	problems.items.sort(key=lambda item: (re.sub(r":\d+.*$", "", item[1]),
		int(m.group(1)) if (m := re.search(r":(\d+)", item[1])) else 0, item[0], item[2]))
	(args.out / "warnings.txt").write_text("".join(f"{k}\t{w}\t{t}\n" for k, w, t in problems.items),
		encoding="utf-8", newline="\n")
	report(problems, args.list)
	seconds = time.monotonic() - start
	print(f"site: {(args.out / 'html' / 'index.html').as_posix()}; {n_sgl} SGL exceptions listed; "
		f"{n_functions} documented functions, {problems.count('no example')} with no example; "
		f"{n_index} pages in llms.txt; "
		f"{problems.count()} warnings (all in {(args.out / 'warnings.txt').as_posix()}); {seconds:.0f} s")
	if args.check:
		print(f"check: {'PASS' if not problems.count() else 'FAIL'}")
		return 1 if problems.count() else 0
	return 0


if __name__ == "__main__":
	sys.exit(main())
