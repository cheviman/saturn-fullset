#!/usr/bin/env python3
"""
Name:         skill_check.py
Description:  The template's agent skill (#52), sdk/template/.claude/skills/janus: its files are well formed (SKILL.md's
              front matter as Claude Code reads it, every relative link to a file of the skill, every file with its
              header, no template token left in a file janus new copies as it is), and a project janus new made holds
              the template's .claude folder byte for byte; and the game's STRUCTURE.md (#921): the template's
              STRUCTURE.md.in has every section, and the project's is that text with its tokens rendered.
              And what the skill says of models (#1051) is what the tools take: every option of satasset mesh, word and
              function of the build, key of the costs' file, name of the program and decision of a model (#1049) it names.
              --control checks the check.
Version:      0.5.0
Created:      17-12-2026
Modified:     29-12-2026 (0.5.0: the options of satasset bones, which the page names too, #1173); 27-12-2026 (0.4.0: the decisions, #1049); 27-12-2026 (0.3.0: reference/models.md's names, #1051); 21-12-2026 (0.2.0: STRUCTURE.md, #921); 17-12-2026
Author:       Sebastian Toyos

    py sdk/tests/skill_check.py                       the template's skill, as the repository holds it
    py sdk/tests/skill_check.py --project <folder>    and a project janus new made: its .claude is the template's
    py sdk/tests/skill_check.py --control             each broken case must fail

new_project.py and janus_check.py call project_errors() on the project they make from an installed Janus, and the
package's clean check (tools/package/clean_check.py) on the one it builds with no BIOS: the reference is this
repository's sdk/template/.claude, not the installed template's, so an install or a package that left the skill out
fails too, instead of comparing nothing with nothing.

Why each rule: Claude Code reads a project skill from .claude/skills/<name>/SKILL.md, whose YAML front matter must be
the file's first line and give its name and its description, which is what decides when the skill is loaded
(its description at most 1024 characters, the limit Claude Code's skill loader states). janus new renders @JANUS_...@
tokens only in .in files and copies the rest as they are (tools/janus/janus.c, collect_cb), so a token in a skill
file would reach the project unrendered.
"""

import re
import shutil
import sys
import tempfile
from pathlib import Path

TEMPLATE = Path(__file__).resolve().parents[1] / "template"
CLAUDE = ".claude"
SKILL_NAME = "janus"
SKILL_DIR = Path(CLAUDE) / "skills" / SKILL_NAME
DESCRIPTION_MAX = 1024
# A file header's fields (STYLE): name, description, version, the dates and the author.
HEADER_FIELDS = ("Name:", "Description:", "Version:", "Created:", "Modified:", "Author:")
# How far into a file its header must have started: after SKILL.md's front matter, or at the top.
HEADER_WITHIN_LINES = 12
LINK = re.compile(r"\]\(([^)#\s]+)(?:#[^)]*)?\)")
TOKEN = re.compile(r"@JANUS_[A-Z0-9_]+@")
# The game's structure (#921): janus new renders STRUCTURE.md.in into the project's STRUCTURE.md, and the skill's
# SKILL.md and reference/game-structure.md name these sections as what a game fills in before its loading code.
STRUCTURE = "STRUCTURE.md"
STRUCTURE_SECTIONS = ("## The scenes", "## The disc", "## Memory with no cartridge", "## The cartridge",
	"## The rules", "## Where it stands", "## The order")

# What reference/models.md names, and where each is from (#1051).
ROOT = TEMPLATE.parents[1]
MODELS = Path("reference") / "models.md"
MODELS_OPTION, MODELS_BUILD, MODELS_KEY, MODELS_PROGRAM = "tools/asset/model.c", "sdk/cmake/*.cmake", "tools/asset/mesh_cost.c", \
	"sdk/janus/libmic3d/**/*.h"
MODELS_DECISION = "tools/asset/mesh_decide.c"
# The page's options are satasset mesh's or bones' (#1173): read with the first
MODELS_BONES = "tools/asset/bones_mesh.c"
MODELS_FEWEST = 5


def front_matter(text):
	"""SKILL.md's front matter as a dict of its top-level keys, or None when the file doesn't start with one."""
	lines = text.split("\n")
	if not lines or lines[0].rstrip("\r") != "---":
		return None
	fields = {}
	for line in lines[1:]:
		line = line.rstrip("\r")
		if line == "---":
			return fields
		m = re.match(r"^([a-z_-]+):\s*(.*)$", line)
		if m:
			fields[m.group(1)] = m.group(2).strip()
	return None


def skill_errors(skill):
	"""What is wrong with the skill folder `skill`; empty when nothing is."""
	errors = []
	main = skill / "SKILL.md"
	if not main.is_file():
		return [f"no {main}"]
	fm = front_matter(main.read_text(encoding="utf-8"))
	if fm is None:
		errors.append("SKILL.md doesn't start with a front matter block (--- ... ---)")
	else:
		if fm.get("name") != SKILL_NAME:
			errors.append(f"SKILL.md's name is {fm.get('name')!r}, not {SKILL_NAME!r}, its folder's")
		desc = fm.get("description", "")
		if not desc:
			errors.append("SKILL.md has no description")
		elif len(desc) > DESCRIPTION_MAX:
			errors.append(f"SKILL.md's description is {len(desc)} characters, over {DESCRIPTION_MAX}")
	files = sorted(p for p in skill.rglob("*") if p.is_file())
	for path in files:
		rel = path.relative_to(skill).as_posix()
		if path.suffix == ".in":
			errors.append(f"{rel}: a .in file would be rendered and renamed by janus new; the skill's files are copied")
		text = path.read_text(encoding="utf-8")
		for tok in sorted(set(TOKEN.findall(text))):
			errors.append(f"{rel}: {tok} would reach the project as it is (janus new renders only .in files)")
		body = text
		if path.name == "SKILL.md" and body.startswith("---"):
			end = body.find("\n---", 3)
			body = body[end + 4:] if end >= 0 else body
		head = "\n".join(body.lstrip().split("\n")[:HEADER_WITHIN_LINES])
		missing = [f for f in HEADER_FIELDS if f not in head]
		if missing:
			errors.append(f"{rel}: its header lacks {', '.join(missing)}")
		for target in LINK.findall(text):
			if re.match(r"^[a-z]+:", target):
				continue
			dest = (path.parent / target).resolve()
			try:
				dest.relative_to(skill.resolve())
			except ValueError:
				errors.append(f"{rel}: the link {target} leaves the skill's folder")
				continue
			if not dest.is_file():
				errors.append(f"{rel}: the link {target} names no file of the skill")
	return errors


def models_sources():
	"""The text of each of the places reference/models.md's names are from."""
	sources = {where: "\n".join(p.read_text(encoding="utf-8") for p in sorted(ROOT.glob(where)))
		for where in (MODELS_OPTION, MODELS_BUILD, MODELS_KEY, MODELS_PROGRAM, MODELS_DECISION)}
	sources[MODELS_OPTION] += "\n" + (ROOT / MODELS_BONES).read_text(encoding="utf-8")
	return sources


def models_errors(skill, sources):
	"""The names of reference/models.md that are no longer in the tools; and in none of its kinds may there be too few."""
	text = (skill / MODELS).read_text(encoding="utf-8")
	fences = re.findall(r"^ *```(\w*)\n(.*?)^ *```$", text, re.M | re.S)
	marked = [m for m in re.findall(r"`([^`\n]+)`", re.sub(r"^ *```.*?^ *```$", "", text, flags=re.M | re.S))]
	build = "\n".join(body for kind, body in fences if kind == "cmake") + "\n" + "\n".join(marked)
	program = "\n".join(body for kind, body in fences if kind == "c") + "\n" + "\n".join(marked)
	# The costs' keys are the first column of the table that starts with them, and the names marked in it
	keys = re.search(r"^\| key \| what \|\n(.*?)\n\n", text, re.M | re.S)
	keys = re.findall(r"`([a-z][a-z0-9_]*)`", keys[1]) if keys else []
	# The decisions: the first word of each in their table, and of the lines of the file the page has
	table = re.search(r"^\| decision \| what it does \|\n(.*?)\n\n", text, re.M | re.S)
	decisions = re.findall(r"`([a-z-]+) ", "\n".join(row.split(" | ")[0] for row in table[1].splitlines())) if table else []
	decisions += [line.split()[0] for kind, body in fences if body.startswith("janus-model-decisions") for line in body.splitlines()[1:]
		if not line.startswith("#")]
	kinds = {
		"option of satasset mesh": (set(re.findall(r"--[a-z][a-z-]+", text)), MODELS_OPTION, '"{}"'),
		"word of saturn_add_asset": ({w for w in re.findall(r"(?<![\w.])[A-Z][A-Z_]{3,}(?![\w(])", build)
			if not re.match(r"MODEL_|SATASSET_|VDP1|VRAM", w)}, MODELS_BUILD, r"re:(?<![A-Z_]){}(?![A-Z_])"),
		"decision of a model": (set(decisions), MODELS_DECISION, '{ "{}", decide_'),
		"function of the build": (set(re.findall(r"\b(saturn_\w+)\(", text)), MODELS_BUILD, "function({} "),
		"key of the costs": (set(keys) - {"usual", "list"}, MODELS_KEY, '\\"{}\\"'),
		"name of libmic3d": (set(re.findall(r"\b(?:render|mesh|light|camera|tlist|gst|mic3d)_\w+", program)), MODELS_PROGRAM,
			r"re:\b{}\b"),
		"name of the converted model": ({n[6:] for n in re.findall(r"\b(?:MODEL|model)_\w+", program)}, MODELS_OPTION,
			r"re:(%s_|disc_\w+\(\"|\"){}\b"),
	}
	errors = []
	for kind, (names, where, form) in kinds.items():
		if len(names) < (1 if "function" in kind else MODELS_FEWEST):
			errors.append(f"{MODELS.as_posix()}: only {len(names)} names of the kind {kind}: the page or this check changed")
		for name in sorted(names):
			found = re.search(form[3:].replace("{}", re.escape(name)), sources[where]) if form.startswith("re:") \
				else form.replace("{}", name) in sources[where]
			if not found:
				errors.append(f"{MODELS.as_posix()}: {name} is no {kind} ({where})")
	return errors


def tree(folder):
	"""Every file under `folder`, relative path to bytes."""
	return {p.relative_to(folder).as_posix(): p.read_bytes() for p in sorted(folder.rglob("*")) if p.is_file()}


def structure_template_errors(template=TEMPLATE):
	"""What is wrong with the template's STRUCTURE.md.in: a section missing, or no title for janus new to render."""
	path = template / (STRUCTURE + ".in")
	if not path.is_file():
		return [f"no {path}"]
	text = path.read_text(encoding="utf-8")
	errors = [f"{path.name} has no {s!r}" for s in STRUCTURE_SECTIONS
		if not re.search("^" + re.escape(s) + "(?: |$)", text, re.M)]
	if "@JANUS_TITLE@" not in text:
		errors.append(f"{path.name} has no @JANUS_TITLE@: the project's page would not carry the game's title")
	return errors


def structure_errors(project, template=TEMPLATE):
	"""What is wrong with the STRUCTURE.md janus new wrote in `project`: missing, a token left, or not the template's
	text. Each token of STRUCTURE.md.in stands for any text on its line, the same text wherever the token repeats."""
	path = project / STRUCTURE
	if not path.is_file():
		return [f"{project} has no {STRUCTURE}"]
	got = path.read_text(encoding="utf-8")
	left = sorted(set(TOKEN.findall(got)))
	if left:
		return [f"{STRUCTURE} holds {', '.join(left)}: janus new didn't render it"]
	reference = template / (STRUCTURE + ".in")
	if not reference.is_file():
		return [f"no {reference}: the reference is missing"]
	want = reference.read_text(encoding="utf-8")
	parts, tokens, names, pattern = TOKEN.split(want), TOKEN.findall(want), {}, ""
	for i, part in enumerate(parts):
		pattern += re.escape(part)
		if i < len(tokens):
			if tokens[i] in names:
				pattern += f"(?P={names[tokens[i]]})"
			else:
				names[tokens[i]] = f"t{len(names)}"
				pattern += f"(?P<{names[tokens[i]]}>[^\\n]+)"
	if not re.fullmatch(pattern, got):
		return [f"{STRUCTURE} differs from the template's {STRUCTURE}.in, its tokens aside"]
	return []


def project_errors(project, template=TEMPLATE):
	"""What a project janus new made lacks of the template: its .claude folder, every file byte for byte, and its
	STRUCTURE.md rendered from STRUCTURE.md.in."""
	want = tree(template / CLAUDE)
	if not want:
		return [f"{template / CLAUDE} holds no file: the reference is empty"]
	if not (project / SKILL_DIR / "SKILL.md").is_file():
		return [f"{project} has no {SKILL_DIR.as_posix()}/SKILL.md"] + structure_errors(project, template)
	got = tree(project / CLAUDE)
	errors = [f"{CLAUDE}/{rel} is missing" for rel in want if rel not in got]
	errors += [f"{CLAUDE}/{rel} differs from the template's" for rel in want if rel in got and got[rel] != want[rel]]
	return errors + structure_errors(project, template)


def control():
	"""Each broken case must fail; returns the cases that passed."""
	passed = []
	base = Path(tempfile.mkdtemp(prefix="skill-check-"))
	try:
		def broken(name, change):
			copy = base / name
			shutil.copytree(TEMPLATE / SKILL_DIR, copy)
			change(copy)
			errors = skill_errors(copy)
			print(f"control {name}: {'fails as it must: ' + errors[0] if errors else 'PASSED'}")
			if not errors:
				passed.append(name)

		def no_front_matter(d):
			p = d / "SKILL.md"
			p.write_text(p.read_text(encoding="utf-8").split("---", 2)[2].lstrip(), encoding="utf-8", newline="\n")

		def broken_link(d):
			p = d / "SKILL.md"
			p.write_text(p.read_text(encoding="utf-8") + "\n[gone](reference/gone.md)\n", encoding="utf-8", newline="\n")

		def token(d):
			p = d / "reference" / "debugging.md"
			p.write_text(p.read_text(encoding="utf-8") + "\n@JANUS_ROOT@/bin/janus\n", encoding="utf-8", newline="\n")

		def no_header(d):
			p = d / "reference" / "traps.md"
			text = p.read_text(encoding="utf-8")
			p.write_text(text[text.index("-->") + 3:], encoding="utf-8", newline="\n")

		def other_name(d):
			p = d / "SKILL.md"
			p.write_text(p.read_text(encoding="utf-8").replace("name: janus", "name: saturn", 1), encoding="utf-8",
				newline="\n")

		broken("no_front_matter", no_front_matter)
		broken("broken_link", broken_link)
		broken("token", token)
		broken("no_header", no_header)
		broken("other_name", other_name)

		# What the page of models names, each renamed in its tool: as they are it passes
		sources = models_sources()
		for name, where, old, new in (("models_whole", MODELS_OPTION, "", ""), ("models_option", MODELS_OPTION, '"--sheet"', '"--pictures"'),
				("models_word", MODELS_BUILD, "MAX_FACES", "MOST_FACES"), ("models_function", MODELS_BUILD, "saturn_add_model_cost", "saturn_model_disc"),
				("models_key", MODELS_KEY, '\\"vdp1_ms\\"', '\\"vdp1\\"'), ("models_call", MODELS_PROGRAM, "render_fixed_xform", "render_list_xform"),
				("models_table", MODELS_OPTION, "_view_places", "_places"),
				("models_decision", MODELS_DECISION, '{ "extrude",', '{ "push",')):
			if old not in sources[where]:
				raise SystemExit(f"control: {old!r} isn't in {where}: the control no longer breaks anything")
			errors = models_errors(TEMPLATE / SKILL_DIR, {**sources, where: sources[where].replace(old, new) if old else sources[where]})
			if not old:
				print(f"control {name}: {'passes' if not errors else 'FAILED: ' + errors[0]}")
			else:
				print(f"control {name}: {'fails as it must: ' + errors[0] if errors else 'PASSED'}")
			if bool(errors) != bool(old):
				passed.append(name)

		# The template's STRUCTURE.md.in: as it is it passes; a section gone, or the title token gone, fails.
		def template_case(name, change):
			copy = base / f"template_{name}"
			copy.mkdir()
			shutil.copy2(TEMPLATE / (STRUCTURE + ".in"), copy)
			change(copy / (STRUCTURE + ".in"))
			errors = structure_template_errors(copy)
			if name == "whole":
				print(f"control template_whole: {'passes' if not errors else 'FAILED: ' + errors[0]}")
				if errors:
					passed.append("template_whole failed")
				return
			print(f"control template_{name}: {'fails as it must: ' + errors[0] if errors else 'PASSED'}")
			if not errors:
				passed.append(f"template_{name}")

		def edit(path, old, new):
			text = path.read_text(encoding="utf-8")
			if old not in text:
				raise SystemExit(f"control: {old!r} isn't in {path}: the control no longer breaks anything")
			path.write_text(text.replace(old, new), encoding="utf-8", newline="\n")

		template_case("whole", lambda p: None)
		template_case("no_disc", lambda p: edit(p, "## The disc\n", "## Disc\n"))
		template_case("no_title", lambda p: edit(p, "@JANUS_TITLE@", "GAME"))

		# A project: the template's folder copied and its STRUCTURE.md rendered (as janus new does, with a title) is
		# right; one file gone, one byte changed, none at all, no STRUCTURE.md, one with its token left, one with a
		# section gone, and one whose two titles differ fail.
		def project_case(name, change):
			project = base / f"project_{name}"
			shutil.copytree(TEMPLATE / CLAUDE, project / CLAUDE)
			rendered = (TEMPLATE / (STRUCTURE + ".in")).read_text(encoding="utf-8").replace("@JANUS_TITLE@", "MY GAME")
			(project / STRUCTURE).write_text(rendered, encoding="utf-8", newline="\n")
			change(project)
			errors = project_errors(project)
			if name == "whole":
				print(f"control project_whole: {'passes' if not errors else 'FAILED: ' + errors[0]}")
				if errors:
					passed.append("project_whole failed")
				return
			print(f"control project_{name}: {'fails as it must: ' + errors[0] if errors else 'PASSED'}")
			if not errors:
				passed.append(f"project_{name}")

		def one_gone(p):
			(p / SKILL_DIR / "reference" / "issues.md").unlink()

		def one_byte(p):
			f = p / SKILL_DIR / "reference" / "layers.md"
			data = f.read_bytes()
			f.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))

		def none(p):
			shutil.rmtree(p / CLAUDE)

		def structure_token(p):
			shutil.copy2(TEMPLATE / (STRUCTURE + ".in"), p / STRUCTURE)

		def title_differs(p):
			edit(p / STRUCTURE, "# MY GAME on the Saturn", "# OTHER on the Saturn")

		project_case("whole", lambda p: None)
		project_case("one_gone", one_gone)
		project_case("one_byte", one_byte)
		project_case("none", none)
		project_case("structure_gone", lambda p: (p / STRUCTURE).unlink())
		project_case("structure_token", structure_token)
		project_case("structure_section", lambda p: edit(p / STRUCTURE, "## The order\n", ""))
		project_case("structure_title", title_differs)
	finally:
		shutil.rmtree(base, ignore_errors=True)
	return passed


def main(argv):
	if argv[:1] == ["--control"]:
		passed = control()
		print(f"skill_check: control {'FAIL: ' + ', '.join(passed) if passed else 'PASS'}")
		return 1 if passed else 0
	errors = skill_errors(TEMPLATE / SKILL_DIR) + structure_template_errors()
	errors += models_errors(TEMPLATE / SKILL_DIR, models_sources())
	if argv[:1] == ["--project"] and len(argv) == 2:
		errors += project_errors(Path(argv[1]).resolve())
	elif argv:
		print(__doc__)
		return 2
	for e in errors:
		print(f"FAIL: {e}")
	files = len(tree(TEMPLATE / CLAUDE))
	print(f"skill_check: {'FAIL' if errors else 'PASS'} ({files} files in {TEMPLATE.name}/{CLAUDE}, and {TEMPLATE.name}/{STRUCTURE}.in)")
	return 1 if errors else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
