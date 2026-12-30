#!/usr/bin/env python3
"""
Name:         ci_checks.py
Description:  The SDK's checks that CI runs (.github/workflows/sdk.yml, issue #19), in one list, each judged the
              way the round join scripts judge it, with every check of the list that does not run named with its
              reason. Nothing is skipped silently.
Version:      0.13.0
Created:      13-12-2026
Modified:     30-12-2026 (0.13.0: malloc's errno, #1231, a file's chunks, #1222, a map's cells,
              #1223, and packed saves, #1226 and #1259);
              30-12-2026 (0.12.4: the crash screen's silence, #1213);
              30-12-2026 (0.12.3: ip_code.py, cheviman/saturn-bios#3);
              30-12-2026 (0.12.2: menu_rows's frame is looked for in the menu's folder, #1166);
              29-12-2026 (0.12.1: the buttons' art has two files more, #1216);
              29-12-2026 (0.12.0: the lid, #1205, the watch, #1203, malloc's rule, #1202, and notice_halt, #1204);
              29-12-2026 (0.11.3: a background read that meets the V blank, #1207);
              29-12-2026 (0.11.2: when a list of SGL's goes, #550);
              29-12-2026 (0.11.1: the options of FORMAT bones, #1196, and a model's memories, #1200);
              29-12-2026 (0.11.0: the buttons' art and its sample, #1191);
              29-12-2026 (0.10.8: the rules of the SCU's DMA, #1154, and satasset's mesh of bones, #1173);
              29-12-2026 (0.10.7: menu_rows, the menu drawn by the program, #1166);
              28-12-2026 (0.10.6: scrn_sf_cc.py, #1139, and programs.py, #1138;
              0.10.5: cpu_sync_mutex.py, #1121);
              28-12-2026 (0.10.4: host_names_test.py, vdp1_unread_put.py and camera.py, #1094, #1106, #1108);
              28-12-2026 (0.10.3: cd_first_read.py, cpu_dual_restart.py, dbgio_blank.py and program_file.py with its
              control, #1111, #1089, #1110, #1112);
              28-12-2026 (0.10.2: cd_index.py, #1115);
              27-12-2026 (0.10.1: cd_settings.py, cheviman/saturn-fullset#1107);
              27-12-2026 (0.10.0: --boot-rom, the frame checks, pong's recording among them, and its moved control on
              chevoz's own boot ROM, with no console BIOS, cheviman/saturn-chevoz#335 and #261);
              27-12-2026 (0.9.5: notices.py, #1095);
              27-12-2026 (0.9.4: host_cmake.py, #1098);
              26-12-2026 (0.9.3: release.py, #440);
              24-12-2026 (0.9.2: assets_cc0.py, which no check ran);
              24-12-2026 (0.9.1: the Pong recording's frames among the frame checks, with their report, #1002)
              24-12-2026 (0.9.0: the samples' frames and what a failed one leaves, --frame-report, #690)
              24-12-2026 (0.8.2: size_report.py, #692)
              24-12-2026 (0.8.1: tools/tests' ctest projects too, #916; satvideo_jobs.py, #987)
              23-12-2026 (0.8.0: the PC's ctest projects of sdk/tests, run beside the rest, and their control, --jobs,
              --cmake and --ctest-root, #979)
              22-12-2026 (0.7.1: #964's check, libmic3d's cut of a face with corners far from the eye, and its control)
              21-12-2026 (0.7.0: janus_check.py on an installed Janus, --install, #876; 0.6.0: the Pong sample's tests from a recording and their control, cheviman/saturn-chevoz#261;
              0.5.0: #27's check, a game's logic on the PC; 0.4.0: #41's check, every C example of the documentation compiled, and its control;
              0.3.0: #40's check, the public headers against the last release's, and its control)
              13-12-2026 (0.2.0: #44's check, every public symbol documented, and its control)
Author:       Sebastian Toyos

    python3 sdk/tests/ci_checks.py [--build DIR] [--cc NAME] [--bios-dir DIR] [--emulator PATH]
                                   [--install DIR] [--only REGEX] [--timeout SECONDS] [--not-run NAME=REASON]
                                   [--cmake NAME] [--jobs N] [--ctest-root DIR] [--frame-report DIR] [--boot-rom FILE]

    python3 sdk/tests/ci_checks.py --bios-dir ~/bios
    python3 sdk/tests/ci_checks.py --only sgl_system --timeout 600
    python3 sdk/tests/ci_checks.py --only "^frame " --bios-dir ~/bios
    python3 sdk/tests/ci_checks.py --only "^frame |control moved" --boot-rom build/emu/chevoz-bootrom.bin
    python3 sdk/tests/ci_checks.py --only "^ctest " --cmake "C:/Program Files/CMake/bin/cmake.exe"

The BIOS checks boot the disc on the native emulator and need the BIOS files, which are never uploaded to GitHub
(not in the repository, artifacts or caches): without --bios-dir they are listed as NOT RUN with the reason
NO_BIOS. --boot-rom is chevoz's own boot ROM for the checks (chevoz-bootrom.bin, built beside its headless): the
frame checks and the moved control of pong's recording, and they alone, run on it, so they need no BIOS (GitHub's
runners, frames.yml); the console's BIOS stays the judge of everything else. A recording counts frames from power on:
pong's match starts with a press at frame 1080, long after either has started the program, so one recording and its
hashes serve both. janus check on a new project (#658) also needs a Janus installed for this machine, --install's; CI's
packages are checked without a BIOS (package.yml), so this is the one run on each of the three systems by hand or by
the join (#876). --not-run names the extra checks the workflow passes with its own reason. The documentation's check (#44,
sdk/docs/build.py) needs Doxygen: $JANUS_DOXYGEN or doxygen on PATH (the workflow installs 1.18.0). The
examples' check (#41, sdk/tests/doc_examples.py) needs sh2eb-elf-gcc, found under $SATURN_TOOLCHAIN (the workflow
sets it) or ~/.local/x-tools/sh2eb-elf, and no build of the SDK. The log of every check goes to
build/ci-logs/<slug>.log; the totals go to GITHUB_STEP_SUMMARY when the environment has it.

A sample's frame (#690) that isn't its expected.json's leaves in --frame-report the expected, obtained and diff
pictures (framecheck.py --report), and ran.json there names the frame checks that ran and those that failed: .github/workflows/frames.yml puts
them on the pull request (frame_comment.py).

The PC's ctest projects (#979) are every folder under sdk/tests and tools/tests whose CMakeLists.txt calls
enable_testing or add_test, found there, so a new one can't be left out in silence: each is configured, built and tested (ctest, with
the PC's own compiler and no BIOS) as a check of its own. --jobs of them run at once (threads), beside the other
checks, and their results print at the end in the list's order. --cmake is the CMake to use, ctest being the one
beside it; on Windows the native one (MSYS2's, which Git Bash finds first, is another toolchain).
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PY = sys.executable
EXE = ".exe" if os.name == "nt" else ""

NO_BIOS = ("needs a BIOS to boot the disc on the native emulator; BIOS files are never uploaded to GitHub "
	"(not in the repository, artifacts or caches): run it where a BIOS is, with --bios-dir (#722)")

NO_INSTALL = ("needs a Janus installed for this machine: give its folder with --install (cmake --install of the tools' "
	"and the sdk's builds, or an unpacked package) (#876)")

# The workflow passes its own with --not-run: the emulator's case files it can't make this way.
NOT_IN_CI = []

# The buttons' art is drawn again only where Pillow is (#1191). It is imported and not looked for: the one of a Python with
# threads is found by the same version without them, which can't load it.
try:
	import PIL.Image  # noqa: F401
	HAS_PILLOW = True
except ImportError:
	HAS_PILLOW = False
if not HAS_PILLOW:
	NOT_IN_CI.append(("button_art --check (#1191)", "needs Pillow (python -m pip install pillow)"))

# #256's known failure, judged by its FAIL line as the round joins do.
SGL_MATH_KNOWN = {"slInversMatrix", "slLookAt#3", "slLookAt#4", "slInversMatrix#1", "slInversMatrix#2",
	"slInversMatrix#4", "slInversMatrix#5"}


class Check:
	"""One check of the list: what to run, and how its exit code and output are judged."""

	def __init__(self, name, argv, judge=None, needs_bios=False, needs_install=False, steps=None, boot_rom=False):
		self.name = name
		# What runs, in order, each a (step's name, argv) until one fails: most checks are one.
		self.steps = steps if steps is not None else [(None, argv)]
		# Run in the pool beside the other checks: the ctest projects, which share nothing with them.
		self.beside = steps is not None
		self.judge = judge if judge is not None else (lambda code, out: code == 0)
		self.needs_bios = needs_bios
		self.needs_install = needs_install
		# A check that --boot-rom serves in the place of a BIOS.
		self.boot_rom = boot_rom

	def not_run(self, args):
		"""Why this check can't run with those options, or None."""
		if self.needs_bios and args.bios_dir is None and not (self.boot_rom and args.boot_rom):
			return NO_BIOS
		if self.needs_install and args.install is None:
			return NO_INSTALL
		return None


def ctest_projects(root):
	"""Every folder under root whose CMakeLists.txt calls enable_testing or add_test, a submodule's apart (cJSON's has
	its own tests, not ours). The submodules are .gitmodules's: a copy of the tree may lack their .git."""
	modules = {ROOT / path for path in re.findall(r"(?m)^\s*path\s*=\s*(\S+)", (ROOT / ".gitmodules").read_text(encoding="utf-8"))}
	found = []
	for lists in sorted(root.rglob("CMakeLists.txt")):
		if modules.intersection(lists.parents):
			continue
		if re.search(r"(?m)^[ \t]*(enable_testing|add_test)[ \t]*\(", lists.read_text(encoding="utf-8", errors="replace")):
			found.append(lists.parent)
	return found


def ctest_checks(args):
	"""One check a ctest project: configure, build and test it, in <build>/ctest/<its path>. A folder with no test
	fails (--no-tests=error)."""
	cmake = shutil.which(args.cmake) or args.cmake
	ctest = shutil.which("ctest", path=str(Path(cmake).parent)) or "ctest"
	result = []
	for root, project in [(ROOT / root, project) for root in args.ctest_root.split(",")
			for project in ctest_projects(ROOT / root)]:
		name = project.relative_to(root).as_posix()
		binary = str(ROOT / args.build / "ctest" / name)
		result.append(Check(f"ctest {name}", None, steps=[
			# Release for both kinds of generator: the single-configuration ones here, the others at --build's --config.
			("configure", [cmake, "-S", str(project), "-B", binary, "-DCMAKE_BUILD_TYPE=Release",
				f"-DPython3_EXECUTABLE={PY}"]),
			("build", [cmake, "--build", binary, "--config", "Release", "--parallel", "4"]),
			# --parallel: unpack's three tests take 9 s each, and no project's tests share anything.
			("test", [ctest, "--test-dir", binary, "-C", "Release", "--output-on-failure", "--no-tests=error",
				"--parallel", "4"]),
		]))
	return result


# Where the ctest projects are: the SDK's, and the PC tools' (#916). No two may have the same path below their root.
CTEST_ROOTS = "sdk/tests,tools/tests"

# The samples whose frame has an expected.json (#690): the disc, with its folder before it when it isn't its own name's,
# the file, and framecheck.py's other options.
FRAMES = [
	("hello", "hello/expected.json", []),
	("asset", "asset/expected.json", []),
	("reload", "asset/expected.json", []),	# the same picture, in the same place
	("tiles", "tiles/expected.json", []),
	("palette", "palette/expected.json", []),
	("tga", "tga/expected.json", []),
	("fiber", "fiber/expected.json", []),
	("fade", "fade/expected.json", []),
	("menu", "menu/expected.json", ["--input", "sdk/samples/menu/input.json"]),
	("menu/menu_rows", "menu/expected-rows.json", ["--input", "sdk/samples/menu/input-rows.json"]),
	("buttons", "buttons/check/held.json", ["--input", "sdk/samples/buttons/input-held.json"]),
	("wheel_force", "wheel_force/expected.json", ["--input", "sdk/samples/wheel_force/input.json"]),
	("ember_tide", "ember_tide/check/expected.json", []),
	("demo3d", "demo3d/check/expected.json", []),
]
FRAME_PREFIX = "frame "


def frame_checks(args):
	"""One check a sample's frame, whose report is its folder of --frame-report when it fails."""
	ini = str(frames_ini(args))
	discs = [(disc.rpartition("/")[0] or disc, disc.rpartition("/")[2], expected, more)
		for disc, expected, more in FRAMES]
	return [Check(f"{FRAME_PREFIX}{name}", [PY, "sdk/tests/framecheck.py",
		f"{args.build}/sdk/samples/{folder}/{name}.cue", f"sdk/samples/{expected}",
		str(ROOT / args.build / "ci-logs" / f"frame_{name}.png"), "--config", ini,
		"--report", str(frame_report(args) / name), "--report-name", name, *more], needs_bios=True, boot_rom=True)
		for folder, name, expected, more in discs] + [
		# cheviman/saturn-chevoz#261's test of a recording, with a sample's report when a frame of it changes (#1002).
		Check(f"{FRAME_PREFIX}pong_replay", [PY, "sdk/tests/replay_check.py",
			f"{args.build}/sdk/samples/pong/pong.cue", "sdk/tests/game2d/pong_replay.jsonl",
			"sdk/tests/game2d/pong_replay.hashes", "--config", ini,
			"--out", str(ROOT / args.build / "ci-logs" / "pong_replay"),
			"--report", str(frame_report(args) / "pong_replay"), "--report-name", "pong_replay"], needs_bios=True,
			boot_rom=True)]


def frame_report(args):
	return ROOT / (args.frame_report or f"{args.build}/frame-report")


# The control of the ctest checks: what each of these projects holds, and what must be said of it.
CTEST_CONTROL = {
	"passes": ("add_executable(t t.c)\nenable_testing()\nadd_test(NAME t COMMAND t)\n",
		"int main(void) { return 0; }\n"),
	"configure_fails": ("message(FATAL_ERROR \"control: the configure fails\")\nenable_testing()\n", None),
	# As smpc_test stopped linking with #932.
	"link_fails": ("add_executable(t t.c)\nenable_testing()\nadd_test(NAME t COMMAND t)\n",
		"void missing(void);\nint main(void) { missing(); return 0; }\n"),
}


def ctest_control(args):
	"""Writes CTEST_CONTROL's projects and runs this script on them: the good one must be ok, the other two FAIL at
	the step each breaks. Returns the exit code of the control: 0, or 1."""
	root = ROOT / args.build / "ctest-control"
	for name, (lists, source) in CTEST_CONTROL.items():
		folder = root / "projects" / name
		folder.mkdir(parents=True, exist_ok=True)
		(folder / "CMakeLists.txt").write_text(
			f"cmake_minimum_required(VERSION 3.21)\nproject({name} LANGUAGES C)\n{lists}", encoding="utf-8")
		if source is not None:
			(folder / "t.c").write_text(source, encoding="utf-8")
	done = subprocess.run([PY, str(Path(__file__).resolve()), "--build", str(root / "build"), "--ctest-root",
		str(root / "projects"), "--only", "^ctest ", "--cmake", args.cmake, "--jobs", str(args.jobs)], cwd=ROOT,
		capture_output=True, text=True, errors="replace")
	print(done.stdout + done.stderr)
	said = ("ok   ctest passes (", "FAIL ctest configure_fails: configure (", "FAIL ctest link_fails: build (",
		"ci_checks: 1 ok, 2 FAIL, 0 not run")
	missing = [line for line in said if line not in done.stdout]
	for line in missing:
		print(f"FAIL the control: not said: {line}")
	ok = done.returncode == 1 and not missing
	print("ok   the control: the broken projects fail" if ok else f"FAIL the control: exit code {done.returncode}")
	return 0 if ok else 1


def checks(args):
	"""All the checks, in the order of the list; the BIOS ones are built with args.emulator and args.bios_dir as
	given (main() decides whether to run them)."""
	B = args.build
	CC = args.cc
	emu = ["--emulator", args.emulator, "--bios", "us", "--bios-dir", str(args.bios_dir)]
	return [
		# #44: every public symbol of the installed headers documented, no broken reference (sdk/docs/build.py, the
		# site's own Doxyfile); its control: an undocumented function, a broken reference and a header with no @file
		# must fail, their documented twin pass.
		Check("docs --check (#44)", [PY, "sdk/docs/build.py", "--check", "--out", f"{B}/docs"]),
		Check("docs --control (#44)", [PY, "sdk/docs/build.py", "--control", "--out", f"{B}/docs"]),
		# #40: what a program of the last release would no longer find is named in CHANGELOG.md; its control: one change
		# of each kind. It reads the release's tag (sdk.yml fetches the tags).
		Check("assets_cc0", [PY, "sdk/tests/assets_cc0.py"]),
		*([Check("button_art --check (#1191)", [PY, "sdk/art/buttons/make_buttons.py", "--check"]),
			Check("button_art --control", [PY, "sdk/art/buttons/make_buttons.py", "--check", "--control"],
				judge=lambda code, out: code == 1 and "87 files, 1 differ" in out)] if HAS_PILLOW else []),
		# #1098: an MSYS or Cygwin CMake is refused by the toolchain file, by its name; skipped, and said, where there is none.
		Check("host_cmake (#1098)", [PY, "sdk/tests/host_cmake.py"]),
		Check("host_cmake --control (#1098)", [PY, "sdk/tests/host_cmake.py", "--control"]),
		Check("api_changes (#40)", [PY, "sdk/tests/api_changes.py", "--out", f"{B}/api"]),
		Check("api_changes --control (#40)", [PY, "sdk/tests/api_changes.py", "--control", "--out", f"{B}/api"]),
		# #41: every C example of the public headers and the pages compiled with sh2eb-elf-gcc; its control: a function
		# that doesn't exist, an argument too many, an undeclared variable, a wrong field and a variable nobody set
		# must fail.
		Check("doc_examples (#41)", [PY, "sdk/tests/doc_examples.py", "--out", f"{B}/doc-examples"]),
		Check("doc_examples --control (#41)", [PY, "sdk/tests/doc_examples.py", "--control", "--out",
			f"{B}/doc-examples"]),
		# #27: gamemath on this machine gives the SH-2's words, and EMBER TIDE plays; its control: a rounded fix16_mul.
		# The comparison with the emulator's work RAM (--sdk) is the next one, with a BIOS.
		Check("host (#27)", [PY, "sdk/tests/host.py", "--host-tools", f"{B}/tools", "--cc", CC, "--control"]),
		Check("host --sdk (#27)", [PY, "sdk/tests/host.py", "--host-tools", f"{B}/tools", "--cc", CC,
			"--sdk", f"{B}/sdk", "--control"] + emu, needs_bios=True),
		# #987: satvideo's file is the same with any number of threads; its control: another rate gives another file.
		Check("satvideo_jobs (#987)", [PY, "tools/tests/satvideo_jobs.py", f"{B}/tools/satvideo{EXE}"]),
		# #1094: the host tools in a folder named in letters outside the ANSI code page.
		Check("host_names (#1094)", [PY, "tools/tests/host_names_test.py", f"{B}/tools"]),
		# #692: a program's size by memory against its link map, and its budgets, each failing one byte under.
		Check("size_report (#692)", [PY, "sdk/tests/size_report.py", f"{B}/sdk"]),
		Check("size_models (#1200)", [PY, "sdk/tests/size_models.py", f"{B}/tools/satasset{EXE}", f"{B}/tools/satsym{EXE}"]),
		# cheviman/saturn-bios#3: an IP.BIN with none of libyaul's pieces, by the commands the build runs, and the default as it was.
		Check("ip_code (saturn-bios#3)", [PY, "sdk/tests/ip_code.py", f"{B}/sdk"]),
		Check("sgl_names", [PY, "sdk/tests/sgl_names.py", f"{B}/sdk"]),
		Check("sgl_list --cc", [PY, "sdk/tests/sgl_list.py", "--cc", CC]),
		Check("sgl_list --cc controls", [PY, "sdk/tests/sgl_list.py", "--cc", CC, "--controls"]),
		Check("sgl_registers --cc", [PY, "sdk/tests/sgl_registers.py", "--cc", CC]),
		Check("sgl_registers --cc controls", [PY, "sdk/tests/sgl_registers.py", "--cc", CC, "--controls"]),
		# #964: libmic3d's cut of a face with corners far from the eye, on render.c's text; its control: the cut
		# without the far test, as it was, must fail. #1124: and the cut to the program's limit, with its own controls.
		Check("mic3d_clip (#964)", [PY, "sdk/tests/mic3d_clip.py", "--cc", CC]),
		Check("mic3d_clip --control", [PY, "sdk/tests/mic3d_clip.py", "--cc", CC, "--control"]),
		# #1154: what the SCU's DMA takes, rule by rule, on this machine.
		Check("dma_refused --host (#1154)", [PY, "sdk/tests/dma_refused.py", "--host", "--cc", CC]),
		# #1173: a glTF's skin as a mesh of bones against the glTF's own arithmetic, with its controls.
		Check("satasset_bones (#1173)", [PY, "sdk/tests/satasset_bones.py", f"{B}/tools/satasset{EXE}", "--cc", CC]),
		Check("saturn_asset_bones (#1196)", [PY, "sdk/tests/saturn_asset_bones.py", f"{B}/tools/satasset{EXE}", "--cc", CC]),
		Check("gen_interface --check", [PY, "sdk/janus/libsgl/gen_interface.py", "--check"]),
		Check("gen_sine --check", [PY, "sdk/janus/libsgl/gen_sine.py", "--check"]),
		Check("gen_first_state_base --check", [PY, "sdk/janus/libjanus/kernel/sys/gen_first_state_base.py",
			"--check"]),
		Check("sh1 check", [PY, "sdk/toolchain/sh1/check.py"]),
		Check("sgl_list native", [PY, "sdk/tests/sgl_list.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("sgl_list native --wrong", [PY, "sdk/tests/sgl_list.py", f"{B}/sdk", "--wrong"] + emu, needs_bios=True),
		Check("sgl_system", [PY, "sdk/tests/sgl_system.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("sgl_system --control twice",
			[PY, "sdk/tests/sgl_system.py", f"{B}/sdk", "--control", "twice"] + emu,
			judge=lambda code, out: code == 1 and "FAIL 4 parts" in out and out.count("times, at [") >= 4,
			needs_bios=True),
		Check("sgl_system --control empty",
			[PY, "sdk/tests/sgl_system.py", f"{B}/sdk", "--control", "empty"] + emu,
			judge=lambda code, out: code == 1 and "FAIL 4 parts" in out and out.count("region at 60040") >= 4,
			needs_bios=True),
		Check("sgl_system --control whole",
			[PY, "sdk/tests/sgl_system.py", f"{B}/sdk", "--control", "whole"] + emu,
			judge=lambda code, out: code != 0 and "FAIL" in out,
			needs_bios=True),
		Check("sgl_system --control word",
			[PY, "sdk/tests/sgl_system.py", f"{B}/sdk", "--control", "word"] + emu,
			judge=lambda code, out: code == 1 and "FAIL 1 parts" in out and "CMDXA" in out,
			needs_bios=True),
		Check("sgl_synch --rule (#550)", [PY, "sdk/tests/sgl_synch.py", "--rule"]),
		Check("sgl_synch (#550)", [PY, "sdk/tests/sgl_synch.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("sgl_synch_fbcr (#1206)", [PY, "sdk/tests/sgl_synch_fbcr.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("cd_first_read (#1111)", [PY, "sdk/tests/cd_first_read.py", f"{B}/sdk/tests/cd_first_read"] + emu,
			needs_bios=True),
		Check("cd_read_blank (#1207)", [PY, "sdk/tests/cd_read_blank.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("cd_lid (#1205)", [PY, "sdk/tests/cd_lid.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("watch (#1203)", [PY, "sdk/tests/watch.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("crash_sound (#1213)", [PY, "sdk/tests/crash_sound.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("crash_sound --control (#1213)", [PY, "sdk/tests/crash_sound.py", f"{B}/sdk", "--control"] + emu, needs_bios=True),
		Check("malloc_rule (#1202)", [PY, "sdk/tests/malloc_rule.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("malloc_rule --control norule (#1202)", [PY, "sdk/tests/malloc_rule.py", f"{B}/sdk", "--control", "norule"] + emu, needs_bios=True),
		Check("malloc_errno (#1231)", [PY, "sdk/tests/malloc_errno.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("cd_store (#1222)", [PY, "sdk/tests/cd_store.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("cell_cache (#1223)", [PY, "sdk/tests/cell_cache/cell_cache.py", f"{B}/sdk/tests/cell_cache"] + emu, needs_bios=True),
		Check("save_pack (#1226)", [PY, "sdk/tests/save_pack.py", f"{B}/sdk/tests/save_pack"] + emu, needs_bios=True),
		Check("dsp_silence (#1238)", [PY, "sdk/tests/dsp_silence.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("priority (#1243)", [PY, "sdk/tests/game2d/priority.py", f"{B}/sdk/tests/game2d"] + emu, needs_bios=True),
		Check("sound_place (#1242)", [PY, "sdk/tests/sound_place.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("cpu_dual_restart (#1089)", [PY, "sdk/tests/cpu_dual_restart.py", f"{B}/sdk/tests/cpu_dual_restart"] + emu,
			needs_bios=True),
		Check("cpu_sync_mutex (#1121)", [PY, "sdk/tests/cpu_sync_mutex.py", f"{B}/sdk/tests/cpu_sync_mutex"] + emu,
			needs_bios=True),
		Check("dbgio_blank (#1110)", [PY, "sdk/tests/dbgio_blank.py", f"{B}/sdk/tests/dbgio_blank"] + emu,
			needs_bios=True),
		Check("vdp1_unread_put (#1106)", [PY, "sdk/tests/vdp1_unread_put.py", f"{B}/sdk/tests/vdp1_unread_put"] + emu,
			needs_bios=True),
		Check("programs (#1138)", [PY, "sdk/tests/programs.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("scrn_sf_cc (#1139)", [PY, "sdk/tests/scrn_sf_cc.py", f"{B}/sdk/tests/scrn_sf_cc"] + emu, needs_bios=True),
		Check("rotation_camera (#1108)", [PY, "sdk/tests/rotation_camera/camera.py", f"{B}/sdk/tests/rotation_camera"] + emu,
			needs_bios=True),
		Check("program_file (#1112)", [PY, "sdk/tests/program_file.py", f"{B}/sdk"]),
		Check("program_file's control (#1112)", [PY, "sdk/tests/program_file.py", f"{B}/sdk", "--control"],
			judge=lambda code, out: code == 1),
		Check("cd_settings (#1107)", [PY, "sdk/tests/cd_settings.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("sgl_events (#16)", [PY, "sdk/tests/sgl_events.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("sgl_math (#256)", [PY, "sdk/tests/sgl_math.py", f"{B}/sdk"] + emu,
			judge=lambda code, out: code == 1 and "FAIL 7 of 30" in out and
				{l.split(":")[0][5:].strip() for l in out.splitlines() if l.startswith("DIFF ")} == SGL_MATH_KNOWN,
			needs_bios=True),
		# cheviman/saturn-chevoz#261: a sample's test from a recording. pong.py plays pong_replay.jsonl, the script's match
		# recorded by chevoz_headless --record, and judges it by its model of the rules; replay_check.py is a project's
		# test of the same recording, the hashes at the frames pong.py judged (frame_checks); its control, START one
		# frame later, must fail at 1084, the first frame START changes.
		Check("pong --replay (saturn-chevoz#261)", [PY, "sdk/tests/game2d/pong.py", f"{B}/sdk/samples/pong/pong.cue",
			"--replay", "sdk/tests/game2d/pong_replay.jsonl"] + emu, needs_bios=True),
		Check("replay_check pong --control moved (saturn-chevoz#261)", [PY, "sdk/tests/replay_check.py",
			f"{B}/sdk/samples/pong/pong.cue", "sdk/tests/game2d/pong_replay_moved.jsonl",
			"sdk/tests/game2d/pong_replay.hashes", "--expect-fail", "frame 1084:"]
			+ (["--config", str(frames_ini(args)), "--out", str(ROOT / B / "ci-logs" / "pong_moved")] if args.boot_rom
				else emu), needs_bios=True, boot_rom=True),
		# #1002: one dot of one frame's expected picture moved: the report is of that dot.
		Check("replay_check pong --control-dot (#1002)", [PY, "sdk/tests/replay_check.py",
			f"{B}/sdk/samples/pong/pong.cue", "sdk/tests/game2d/pong_replay.jsonl",
			"sdk/tests/game2d/pong_replay.hashes", "--control-dot", "1200,123,45",
			"--out", f"{B}/ci-logs/pong_control"] + emu, needs_bios=True),
		# #690: what a frame check that fails leaves, on frames made there, and the comment made of it, on a GitHub made there.
		Check("notices (#1095)", [PY, "sdk/tests/notices.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("notices --control (#1095)", [PY, "sdk/tests/notices.py", f"{B}/sdk", "--control"] + emu, needs_bios=True),
		Check("notices_halt (#1204)", [PY, "sdk/tests/notices_halt.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("notices_halt --control (#1204)", [PY, "sdk/tests/notices_halt.py", f"{B}/sdk", "--control"] + emu, needs_bios=True),
		# #1115: a folder's files found from memory; the script runs its control too.
		Check("cd_index (#1115)", [PY, "sdk/tests/cd_index.py", f"{B}/sdk"] + emu, needs_bios=True),
		# #1259: the console's packers give the PC's bytes, in the time they have; its control: a byte of each block changed.
		Check("state_pack (#1259)", [PY, "sdk/tests/state_pack.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("state_pack --control (#1259)", [PY, "sdk/tests/state_pack.py", f"{B}/sdk", "--control"] + emu, needs_bios=True),
		Check("frame_comment_test (#690)", [PY, "sdk/tests/frame_comment_test.py", f"{B}/tools/janus{EXE}"]),
		# #658, #860, #52: a project janus new makes from the install passes janus check, and its controls fail.
		Check("janus_check (#658)", [PY, "sdk/tests/janus_check.py", str(args.install), str(emulator_ini(args))],
			needs_bios=True, needs_install=True),
		# #440: a project from janus new becomes a release; a changed frame and a program that doesn't build are none.
		Check("release (#440)", [PY, "sdk/tests/release.py", str(args.install), str(emulator_ini(args))],
			needs_bios=True, needs_install=True),
		# #979: sdk/tests' and tools/tests' ctest projects for the PC, after their control: a project that doesn't configure or link
		# must be a FAIL.
		Check("ctest_control (#979)", [PY, "sdk/tests/ci_checks.py", "--ctest-control", "--build", B, "--cmake",
			args.cmake]),
	] + frame_checks(args) + ctest_checks(args)


def frames_ini(args):
	"""The emulator.ini of the frame checks: emulator_ini's, or, with --boot-rom, one whose BIOS is that file."""
	return ROOT / args.build / "ci-logs" / "boot-rom.ini" if args.boot_rom else emulator_ini(args)


def emulator_ini(args):
	"""Where main() writes the emulator.ini janus check reads (janus check has no --bios-dir)."""
	return ROOT / args.build / "ci-logs" / "emulator.ini"


def run_check(check, logs, timeout):
	"""Runs one check's steps, writes their stdout+stderr to its log, and judges it. Returns (ok, seconds, the failed
	step's name or None, the output). It prints nothing: the checks beside the rest run it in threads."""
	slug = re.sub(r"[^A-Za-z0-9]+", "_", check.name).strip("_")
	log = logs / f"{slug}.log"
	start = time.monotonic()
	code, step = 0, None
	with open(log, "w", encoding="utf-8", errors="replace") as f:
		for step, argv in check.steps:
			try:
				done = subprocess.run(argv, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
					timeout=max(0.0, timeout - (time.monotonic() - start)))
				code = done.returncode
			except subprocess.TimeoutExpired:
				code = -1
				f.write("timeout\n")
			except OSError as error:
				code = -1
				f.write(f"{argv[0]}: {error}\n")
			f.flush()
			if code != 0:
				break
	out = log.read_text(encoding="utf-8", errors="replace")
	seconds = time.monotonic() - start
	ok = check.judge(code, out)
	return ok, seconds, None if ok else step, out


def report(check, ok, seconds, step, out):
	"""Prints a check's verdict, with the step that failed when it has more than one, and the tail of its log on a
	FAIL."""
	verdict = "ok" if ok else "FAIL"
	at = f": {step}" if step is not None else ""
	print(f"{verdict:4} {check.name}{at} ({seconds:.0f} s)", flush=True)
	if not ok:
		for line in out.splitlines()[-15:]:
			print(f"    {line}", flush=True)


def summary(rows, not_run, total_seconds):
	"""The Markdown table of GITHUB_STEP_SUMMARY when the environment has it, and the totals line."""
	n_ok = sum(1 for _, ok, _ in rows if ok)
	n_fail = len(rows) - n_ok
	n_not = len(not_run)
	print(f"ci_checks: {n_ok} ok, {n_fail} FAIL, {n_not} not run, {total_seconds:.0f} s", flush=True)
	path = os.environ.get("GITHUB_STEP_SUMMARY")
	if not path:
		return
	lines = ["| check | verdict | seconds |", "| --- | --- | --- |"]
	for (check, ok, seconds) in rows:
		lines.append(f"| {check.name} | {'ok' if ok else 'FAIL'} | {seconds:.0f} |")
	if not_run:
		lines.append("")
		lines.append("**Not run**")
		for name, reason in not_run:
			lines.append(f"- **{name}**: {reason}")
	with open(path, "a", encoding="utf-8") as f:
		f.write("\n".join(lines) + "\n")


def main():
	parser = argparse.ArgumentParser(description="The SDK's CI checks, each judged the way the round joins judge it.")
	parser.add_argument("--build", default="build", help="root of the builds (default build)")
	parser.add_argument("--cc", default="gcc", help="host C compiler for the --cc forms (default gcc)")
	# The variable is for a CI runner that has a BIOS: a workflow file doesn't say where (.github/workflows/frames.yml).
	parser.add_argument("--bios-dir", default=os.environ.get("JANUS_BIOS_DIR") or None,
		help="a folder with the BIOS files; only when given, here or in JANUS_BIOS_DIR, the BIOS checks run")
	parser.add_argument("--emulator", help="the native emulator (default <build>/emu/chevoz_headless)")
	parser.add_argument("--boot-rom", metavar="FILE", help="chevoz's own boot ROM for the checks: the frame checks boot "
		"on it, with no console BIOS")
	parser.add_argument("--install", help="an installed Janus of this machine; only when given, janus_check runs (#876)")
	parser.add_argument("--only", help="run only the checks whose name matches this regex")
	parser.add_argument("--timeout", type=int, default=7200, help="seconds per check (default 7200)")
	parser.add_argument("--not-run", action="append", default=[], metavar="NAME=REASON",
		help="an extra line printed as NOT RUN with that reason (repeatable)")
	parser.add_argument("--cmake", default="cmake", help="the CMake of the ctest checks (default cmake)")
	# Half of this machine's cores at most (16 of 32 here), and no more than it has.
	parser.add_argument("--jobs", type=int, default=min(16, os.cpu_count() or 1),
		help="ctest projects run at once (default the machine's cores, up to 16)")
	parser.add_argument("--ctest-root", default=CTEST_ROOTS,
		help=f"where the ctest projects are, separated by commas (default {CTEST_ROOTS})")
	parser.add_argument("--frame-report", metavar="DIR",
		help="where a frame check that fails leaves its pictures (default <build>/frame-report)")
	parser.add_argument("--ctest-control", action="store_true",
		help="only run the control of the ctest checks, and exit")
	args = parser.parse_args()
	# A failed check prints the tail of its log, which may hold a compiler's bytes in another code page: the console or
	# pipe that can't encode them gets a stand-in instead of an exception.
	sys.stdout.reconfigure(errors="replace")
	if args.ctest_control:
		return ctest_control(args)

	if args.emulator is None:
		args.emulator = str(ROOT / args.build / "emu" / "chevoz_headless")
		if os.name == "nt":
			args.emulator += ".exe"

	all_checks = checks(args)
	if args.only:
		pattern = re.compile(args.only)
		all_checks = [c for c in all_checks if pattern.search(c.name)]

	logs = ROOT / args.build / "ci-logs"
	logs.mkdir(parents=True, exist_ok=True)
	if args.bios_dir is not None:
		emulator_ini(args).write_text("[emulator]\nuse = native\nnative = %s\n[bios]\ndefault = us\ndir = %s\n" % (
			Path(args.emulator).resolve().as_posix(), Path(args.bios_dir).resolve().as_posix()), encoding="utf-8")
	if args.boot_rom:
		if not Path(args.boot_rom).is_file():
			print(f"ci_checks: --boot-rom {args.boot_rom}: no such file")
			return 2
		frames_ini(args).write_text("[emulator]\nuse = native\nnative = %s\n[bios]\ndefault = %s\n" % (
			Path(args.emulator).resolve().as_posix(), Path(args.boot_rom).resolve().as_posix()), encoding="utf-8")

	# An earlier run's pictures say nothing of this one.
	shutil.rmtree(frame_report(args), ignore_errors=True)

	start = time.monotonic()
	rows = []
	not_run = []
	with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
		# Submitted first, so they run while the other checks do; their results are read, and printed, in the list's
		# order.
		beside = {c.name: pool.submit(run_check, c, logs, args.timeout) for c in all_checks
			if c.beside and c.not_run(args) is None}
		if beside:
			print(f"run  {len(beside)} ctest projects, {args.jobs} at once, beside the rest", flush=True)
		for check in all_checks:
			if check.not_run(args) is not None:
				not_run.append((check.name, check.not_run(args)))
				continue
			if check.beside:
				result = beside[check.name].result()
			else:
				print(f"run  {check.name}", flush=True)
				result = run_check(check, logs, args.timeout)
			report(check, *result)
			rows.append((check, result[0], result[1]))

	frames = [(check.name[len(FRAME_PREFIX):], ok) for check, ok, _ in rows if check.name.startswith(FRAME_PREFIX)]
	if frames:
		frame_report(args).mkdir(parents=True, exist_ok=True)
		(frame_report(args) / "ran.json").write_text(json.dumps({"checks": [name for name, _ in frames],
			"failed": [name for name, ok in frames if not ok]}) + "\n", encoding="utf-8")
	for check in all_checks:
		if check.not_run(args) is not None:
			print(f"NOT RUN {check.name}: {check.not_run(args)}", flush=True)
	# The ctest control counts what doesn't run: only the whole list has these.
	for name, reason in NOT_IN_CI if args.ctest_root == CTEST_ROOTS else []:
		print(f"NOT RUN {name}: {reason}", flush=True)
		not_run.append((name, reason))
	for entry in args.not_run:
		name, _, reason = entry.partition("=")
		print(f"NOT RUN {name}: {reason}", flush=True)
		not_run.append((name, reason))

	# The control's run (--ctest-root) fails on purpose: its table isn't the job's.
	if args.ctest_root != CTEST_ROOTS:
		os.environ.pop("GITHUB_STEP_SUMMARY", None)
	summary(rows, not_run, time.monotonic() - start)
	return 1 if any(not ok for _, ok, _ in rows) else 0


if __name__ == "__main__":
	sys.exit(main())