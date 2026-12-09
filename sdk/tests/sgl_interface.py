#!/usr/bin/env python3
#	Name:         sgl_interface.py
#	Description:  The SGL face's interface check (#18): libsgl's headers are what gen_interface.py writes from
#	              spec/sgl/interface.json, their layouts and values hold (interface_check.c, C), their macros do
#	              what interface.json says (macro_check.cpp, C++), every header compiles from C and from C++,
#	              and, given a SaturnRingLib checkout, every one of its samples compiles against them.
#	Version:      0.1.4
#	Created:      28-11-2026
#	Modified:     07-12-2026
#	              09-12-2026 (0.1.4: the base state's and the cells' generators are Janus's, #584)
#	Author:       Sebastian Toyos
#
#	    py sdk/tests/sgl_interface.py [--toolchain <dir with bin/sh2eb-elf-gcc>] [--srl <SaturnRingLib checkout>]
#
#	SaturnRingLib (MIT, https://github.com/ReyeMe/SaturnRingLib) is not in this repository: its checkout carries
#	Sega's SGL in modules/sgl, which this side of the clean room never reads (docs/cleanroom.md). Check it out
#	without that folder (from Git Bash with MSYS_NO_PATHCONV=1 in the environment: without it MSYS turns "/*" into a
#	Windows path, the pattern matches nothing and modules/sgl is checked out, 29-11-2026, #269):
#
#	    git clone --filter=blob:none --no-checkout https://github.com/ReyeMe/SaturnRingLib.git srl
#	    git -C srl sparse-checkout set --no-cone "/*" "!modules/sgl/"
#	    git -C srl sparse-checkout list
#	    git -C srl checkout
#	    git -C srl submodule update --init modules/SaturnMathPP modules/tlsf
#
#	The list must print "!modules/sgl/" as written, before the checkout. The exclusion has no leading slash on
#	purpose: Git Bash rewrites an argument that starts with "/" into a Windows path, and "!/modules/sgl/" became
#	"!C:/Program Files/Git/modules/sgl/", which excludes nothing (#247, where the checkout brought the folder in).
#	A pattern with a slash inside is anchored to the root anyway (gitignore's rules), so the two mean the same;
#	"*" for "/*" would not do, since a pattern with no slash matches every file at any depth and brings the folder
#	back. Measured on a repository of its own with that layout, from Git Bash, PowerShell and Linux.
#	modules/tlsf is for the samples that set SRL_MALLOC_METHOD to TLSF (sample_flags).
#
#	A sample is compiled, not linked: the link needs the library's functions, which libsgl gives one module at
#	a time. The flags are SaturnRingLib's own for a C++ file (saturnringlib/shared.mk, 796552f), with
#	libsgl's include folder where it puts Sega's.

import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
LIBSGL = os.path.join(ROOT, "sdk", "janus", "libsgl")
INCLUDE = os.path.join(LIBSGL, "include")

# SaturnRingLib's C++ flags (shared.mk's CCFLAGS and its .cxx rule) and its defaults for what a sample's
# makefile leaves unset: SRL_MODE NTSC, SRL_MAX_TEXTURES 100, one CD job, 255 files, 5 retries, 45 and 80
# characters for the debug print and log lines, and SGL's
# work area sizes (SGL_MAX_VERTICES 2500, SGL_MAX_POLYGONS 1700, SGL_MAX_EVENTS 64, SGL_MAX_WORKS 256,
# SGL_SLAVE_BUF_SIZE 71680).
SRL_CXX_FLAGS = ["-m2", "-O2", "-W", "-Wno-strict-aliasing", "-std=c++23", "-fpermissive", "-fno-exceptions",
	"-fno-rtti", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables", "-fno-threadsafe-statics",
	"-fno-use-cxa-atexit"]
SRL_DEFINES = ["SRL_MODE_NTSC", "SRL_MAX_TEXTURES=100", "SRL_MAX_CD_BACKGROUND_JOBS=1", "SRL_MAX_CD_FILES=255",
	"SRL_MAX_CD_RETRIES=5", "SRL_DEBUG_MAX_PRINT_LENGTH=45", "SRL_DEBUG_MAX_LOG_LENGTH=80", "SGL_MAX_VERTICES=2500", "SGL_MAX_POLYGONS=1700", "SGL_MAX_EVENTS=64",
	"SGL_MAX_WORKS=256", "SGL_SLAVE_BUF_SIZE=71680", "SRL_FRAMERATE=1"]
SRL_SOURCE_GLOBS = ["*.cxx", "*.cpp"]

# The samples whose sources need a build step of their own before they compile: shown as skipped, with why.
SRL_SKIPPED = {
	"Makefile - pre and post build": "its makefile's pre-build step writes the tmp.h its main.cxx includes",
}


def default_toolchain():
	for candidate in (os.environ.get("SATURN_TOOLCHAIN"), os.path.expanduser("~/.local/x-tools/sh2eb-elf")):
		if candidate and os.path.isdir(os.path.join(candidate, "bin")):
			return candidate
	return None


def tool(toolchain, name):
	path = os.path.join(toolchain, "bin", "sh2eb-elf-" + name)
	return path + ".exe" if os.name == "nt" and os.path.exists(path + ".exe") else path


def run(cmd):
	r = subprocess.run(cmd, capture_output=True, text=True)
	return r.returncode, (r.stdout + r.stderr).strip()


def check_generated():
	# The headers from interface.json, the sine table from math.md's rule (gen_sine.py checks it against the
	# SHA-256 math.md gives before it compares the file), slPerspective's tangents from polygon.md's rule and
	# records/slPerspective.txt (gen_tan.py checks the distances' SHA-256 the record gives, #506). Janus's base
	# state and cell set, which slInitSystem sets, are sdk/tests/first_state.py's (#584).
	for script in ("gen_interface.py", "gen_sine.py", "gen_tan.py"):
		code, out = run([sys.executable, os.path.join(LIBSGL, script), "--check"])
		if code:
			return False, out
	return check_list_first()


# list.c writes the first window's CMDCTRL and CMDLINK in every frame (system.md: the frames write the words of
# tables 1 and 2 again): its macros must be the base state's that slInitSystem writes, Janus's (#319, #584), as
# (macro, table, word).
FIRST_STATE_BASE = os.path.join(ROOT, "sdk", "janus", "libjanus", "kernel", "sys", "first-state-base.inc")
LIST_FIRST = (("SGL_FIRST_USER_CLIP_CTRL", 1, 0), ("SGL_FIRST_USER_CLIP_LINK", 1, 1), ("SGL_FIRST_LOCAL_CTRL", 2, 0),
	("SGL_FIRST_LOCAL_LINK", 2, 1))


def check_list_first():
	base = open(FIRST_STATE_BASE, encoding="utf-8").read()
	body = re.search(r"first_state_base_vdp1_cmdt\[[^=]*= \{(.*?)\n\};", base, re.S)
	if body is None:
		return False, "first-state-base.inc has no first_state_base_vdp1_cmdt"
	tables = [[int(v, 16) for v in re.findall(r"0x([0-9A-F]{4})", row)] for row in re.findall(r"\{([^{}]*)\}", body.group(1))]
	text = open(os.path.join(LIBSGL, "list.c"), encoding="utf-8").read()
	for name, t, w in LIST_FIRST:
		m = re.search(rf"#define {name}\s+0x([0-9A-F]{{4}})", text)
		if not m or int(m.group(1), 16) != tables[t][w]:
			return False, f"list.c's {name} isn't the base state's table {t} word {w}"
	return True, ""


def check_self(toolchain, scratch):
	results = []
	cc, cxx = tool(toolchain, "gcc"), tool(toolchain, "g++")
	common = ["-m2", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-I", INCLUDE, "-I", LIBSGL]
	results.append(("interface_check.c",) + run([cc, "-std=c11"] + common + [os.path.join(LIBSGL, "interface_check.c")]))
	results.append(("macro_check.cpp",) + run([cxx, "-std=c++23"] + common + [os.path.join(LIBSGL, "macro_check.cpp")]))
	headers = sorted(os.path.basename(h) for h in glob.glob(os.path.join(INCLUDE, "*.h")) if not h.endswith("_macros.h"))
	for header in headers:
		for lang, compiler, std, ext in (("C", cc, "-std=c11", ".c"), ("C++", cxx, "-std=c++23", ".cpp")):
			unit = os.path.join(scratch, f"alone_{header[:-2]}{ext}")
			with open(unit, "w") as f:
				f.write(f'#include "{header}"\n')
			results.append((f"{header} alone, {lang}",) + run([compiler, std] + common + [unit]))
	return results


def srl_samples(srl):
	samples = []
	for folder in sorted(glob.glob(os.path.join(srl, "Samples", "*"))):
		sources = []
		for pattern in SRL_SOURCE_GLOBS:
			sources += glob.glob(os.path.join(folder, "**", pattern), recursive=True)
		if sources:
			samples.append((os.path.basename(folder), sorted(sources)))
	return samples


def sample_settings(folder):
	"""A sample's makefile settings (NAME = value # comment), as shared.mk reads them."""
	settings = {}
	path = os.path.join(folder, "makefile")
	if os.path.exists(path):
		with open(path, encoding="utf-8", errors="replace") as f:
			for line in f:
				m = re.match(r"\s*([A-Z_][A-Z0-9_]*)\s*\??=\s*([^#\n]*)", line)
				if m:
					settings[m.group(1)] = m.group(2).strip()
	return settings


def sample_flags(srl, folder):
	"""What shared.mk adds for a sample's own settings: the SGL sound driver (SRL_USE_SGL_SOUND_DRIVER), its
	extra modules (MODULES_EXTRA, -I modules_extra/<name>/INC), TLSF (SRL_MALLOC_METHOD) and SGL's sizes."""
	settings = sample_settings(folder)
	defines = dict(d.split("=", 1) if "=" in d else (d, None) for d in SRL_DEFINES)
	for key in ("SGL_MAX_VERTICES", "SGL_MAX_POLYGONS", "SGL_MAX_EVENTS", "SGL_MAX_WORKS", "SRL_MAX_TEXTURES",
			"SRL_FRAMERATE", "SRL_MAX_CD_BACKGROUND_JOBS", "SRL_MAX_CD_FILES", "SRL_MAX_CD_RETRIES"):
		if settings.get(key):
			defines[key] = settings[key]
	if settings.get("SRL_USE_SGL_SOUND_DRIVER") == "1":
		defines["SRL_USE_SGL_SOUND_DRIVER"] = "1"
	includes = []
	if settings.get("SRL_MALLOC_METHOD") == "TLSF":
		defines["USE_TLSF_ALLOCATOR"] = None
		includes += ["-I", os.path.join(srl, "modules", "tlsf")]
	for module in settings.get("MODULES_EXTRA", "").split():
		includes += ["-I", os.path.join(srl, "modules_extra", module, "INC")]
	flags = [f"-D{k}" if v is None else f"-D{k}={v}" for k, v in defines.items()]
	return flags + includes


def check_srl(toolchain, srl):
	cxx = tool(toolchain, "g++")
	includes = ["-I", os.path.join(srl, "modules", "dummy"), "-I", os.path.join(srl, "modules", "SaturnMathPP"),
		"-I", INCLUDE, "-I", os.path.join(srl, "saturnringlib")]
	results = []
	for name, sources in srl_samples(srl):
		if name in SRL_SKIPPED:
			print(f"skip SaturnRingLib sample {name}: {SRL_SKIPPED[name]}")
			continue
		failed = []
		flags = sample_flags(srl, os.path.join(srl, "Samples", name))
		for src in sources:
			src_includes = ["-I", os.path.dirname(src)]
			code, out = run([cxx, "-fsyntax-only"] + SRL_CXX_FLAGS + flags + includes + src_includes + [src])
			if code:
				failed.append((os.path.relpath(src, srl), out))
		results.append((name, failed))
	return results


def main():
	parser = argparse.ArgumentParser(description="libsgl's interface check (#18)")
	parser.add_argument("--toolchain", default=default_toolchain())
	parser.add_argument("--srl", help="a SaturnRingLib checkout without modules/sgl")
	parser.add_argument("--errors", type=int, default=40, help="distinct errors shown")
	args = parser.parse_args()
	if not args.toolchain:
		print("FAIL no toolchain: --toolchain or SATURN_TOOLCHAIN")
		return 1
	if args.srl and os.path.isdir(os.path.join(args.srl, "modules", "sgl")):
		print("FAIL the SaturnRingLib checkout has modules/sgl, Sega's SGL: this side does not read it (docs/cleanroom.md)")
		return 1
	bad = 0
	ok, out = check_generated()
	print(("ok   " if ok else "FAIL ") + "headers are gen_interface.py's, list.c's first tables the base state's" +
		("" if ok else ": " + out))
	bad += not ok
	scratch = tempfile.mkdtemp()
	try:
		for name, code, out in check_self(args.toolchain, scratch):
			print(("ok   " if code == 0 else "FAIL ") + name)
			if code:
				print("\n".join("     " + line for line in out.splitlines()[:args.errors]))
			bad += code != 0
	finally:
		shutil.rmtree(scratch, ignore_errors=True)
	if args.srl:
		# The same error from a header SaturnRingLib shares is listed once, with how many samples hit it.
		distinct = {}
		srl_prefix = os.path.normpath(args.srl).replace("\\", "/")
		for name, failed in check_srl(args.toolchain, args.srl):
			print(("ok   " if not failed else "FAIL ") + f"SaturnRingLib sample {name}")
			for src, out in failed:
				for line in out.splitlines():
					if "error:" in line:
						line = line.replace("\\", "/").replace(srl_prefix, "<srl>")
						distinct.setdefault(line, set()).add(name)
			bad += bool(failed)
		for line, names in sorted(distinct.items(), key=lambda kv: (-len(kv[1]), kv[0]))[:args.errors]:
			print(f"     {len(names)} samples: {line}")
	print("ok" if bad == 0 else f"FAIL {bad}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
