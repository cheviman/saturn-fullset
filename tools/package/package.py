#!/usr/bin/env python3
"""
Name:         package.py
Description:  The SDK's package for one platform (#657): the sh2eb-elf and m68k-elf toolchains (#19), Janus and its
              libraries built, the host tools, janus new's template, CMake and Ninja (#20), the emulator's headless and
              chevoz, the emulator with a window (#739), with the licenses, where each GPL source is (#659) and a manifest of every file,
              in one archive.
Version:      0.3.1
Created:      12-12-2026
Modified:     24-12-2026 (0.3.1: a file name janus update would refuse stops the package, #43),
              21-12-2026 (0.3.0: CMake and Ninja in bin/, build_tools.py, #20),
              21-12-2026 (0.2.7: a toolchain file Windows can't read stops the copy, naming it, #923),
              21-12-2026 (0.2.6: emu/third_party/saturn-fullset's licence gathered, chevoz's copies of this tree, #922),
              20-12-2026 (0.2.5: every Mach-O of the macOS stage against the oldest macOS it runs on, macos_floor.py, #19),
              18-12-2026 (0.2.4: the emulator is the submodule emu, saturn-chevoz, with its own submodules; the
              chevoz components' version is its commit, #656),
              18-12-2026 (0.2.3: the licence files libchdr's vendored zstd and miniz lack, from emu/third_party/licenses,
              #877),
              18-12-2026 (0.2.2: the zip's dates can't be in the future in any zone, #886),
              17-12-2026 (0.2.1: refuses when a licence file of third-party code the emulator links is missing, #873),
              13-12-2026 (0.2.0: chevoz, the window, beside the headless, #739; Linux's glibc ceiling, #723; Linux's gdb dynamic: the glibc component only for a static
              one)
Author:       Sebastian Toyos

    py tools/package/package.py --toolchain <sh2eb-elf> --m68k-toolchain <m68k-elf> --toolchain-sources <tarballs>
        [--platform windows-x64|linux-x64|macos-universal] [--work <folder>] [--out <folder>]
        [--headless <chevoz_headless>] [--window <chevoz>] [--libc-source <file>]... [--libyaul-ip <folder>] [--allow-stale-toolchain]
        [--allow-newer-glibc]

The toolchains are crosstool-ng's, built from sdk/toolchain/janus-build-scripts (sdk/toolchain/build.py); this
script builds the rest from this tree with CMake and the platform's own C compiler, and installs it into a copy of
the sh2eb-elf toolchain, which is the layout Janus is installed in (sdk/CMakeLists.txt's install: its toolchain file
finds the GCC beside it). The m68k-elf toolchain goes whole into m68k-elf/ of the same folder, where
sdk/cmake/saturn_m68k.cmake looks in an installed Janus. CMake, Ninja and Python are what it runs; no shell.

<tarballs> is the folder crosstool-ng kept the upstream sources in (CT_LOCAL_TARBALLS_DIR, ~/src): the manifest
names, for each toolchain, the exact tarball of every package its configuration built, and the package is not made
when one is missing, since then its GPL source could not go in the release beside it (#659). The release's source
archive of this tree is tools/package/sources.py's.

The toolchain must have been built from this commit's configuration: crosstool-ng keeps the .config it built with
in share/<target>-ct-ng.config.bz2, and it is compared symbol by symbol with janus-build-scripts' file for the
platform. --allow-stale-toolchain packages one that differs anyway, for a try on a machine whose toolchain is
older; its manifest then says "recipe_matches": false, and a release refuses it (check_sources.py).

A Linux package runs on the glibc of the machine its programs were built on or a later one: the release's is built
on Ubuntu 22.04 (glibc 2.35, #723), and tools/package/glibc_ceiling.py's ceiling is checked on every 64-bit program
of the stage. --allow-newer-glibc packages one over it anyway (built on a newer machine, for a try there); its
manifest then says "glibc": {"within": false}, and a release refuses it (check_sources.py).

The emulator's two programs carry third-party code (SDL3, Dear ImGui, libchdr and its codecs), and the package is not
made when a licence file of code they link is missing from this tree (#873): emu_licenses.py asks their build which
sources they compile, through CMake's file API. A --headless or --window given is asked of the build folder it is in.
"""

import argparse
import bz2
import datetime
import fnmatch
import hashlib
import json
import os
import platform as host_platform
import re
import shutil
import stat
import subprocess
import sys
import tarfile
import time
import zipfile
from pathlib import Path

import build_tools
import emu_licenses
import glibc_ceiling
import macos_floor

REPO = Path(__file__).resolve().parents[2]
CONFIGS = REPO / "sdk/toolchain/janus-build-scripts/configs"

# The platforms #657 names (decided 09-12-2026 on #19: macOS is one universal binary, x86_64 and arm64), each with
# janus-build-scripts' configuration its toolchains are built from, and the archive format its users unpack without
# installing anything: zip on Windows (Explorer opens it), tar.xz on Linux and macOS (tar is in both).
PLATFORMS = {
	"windows-x64": {"config": "host-x86_64-w64-mingw32.config", "archive": "zip", "exe": ".exe"},
	"linux-x64": {"config": "native-linux.config", "archive": "tar.xz", "exe": ""},
	"macos-universal": {"config": "native-macos.config", "archive": "tar.xz", "exe": ""},
}

# The oldest macOS the package runs on: Monterey (12), the Intel Mac that checks the x86_64 half by hand (#19's
# decision, 09-12-2026), in one place for the toolchain's build too (tools/package/macos_floor.py). CMake passes it
# to Clang as -mmacosx-version-min for the host tools and the emulators.
MACOS_DEPLOYMENT_TARGET = macos_floor.MACOS_DEPLOYMENT_TARGET

# The packages crosstool-ng builds, as its configuration names them (CT_<NAME>_VERSION, enabled by the symbol in the
# second column), with each one's tarball name and license. The licenses are the packages' own COPYING files, which
# crosstool-ng copies into share/licenses/<name> of the toolchain.
TOOLCHAIN_PACKAGES = [
	# (configuration name, enabling symbol (None: always), tarball base, license)
	("BINUTILS", None, "binutils", "GPL-3.0-or-later"),
	("GCC", None, "gcc", "GPL-3.0-or-later WITH GCC-exception-3.1"),
	("GDB", "CT_DEBUG_GDB", "gdb", "GPL-3.0-or-later"),
	("PICOLIBC", "CT_LIBC_PICOLIBC", "picolibc", "BSD-3-Clause and others (picolibc's COPYING.picolibc)"),
	("EXPAT", "CT_COMP_LIBS_EXPAT", "expat", "MIT"),
	("GETTEXT", "CT_COMP_LIBS_GETTEXT", "gettext", "GPL-3.0-or-later and LGPL-2.1-or-later"),
	("GMP", "CT_COMP_LIBS_GMP", "gmp", "LGPL-3.0-or-later or GPL-2.0-or-later"),
	("ISL", "CT_COMP_LIBS_ISL", "isl", "MIT"),
	("LIBICONV", "CT_COMP_LIBS_LIBICONV", "libiconv", "LGPL-2.1-or-later"),
	("MPC", "CT_COMP_LIBS_MPC", "mpc", "LGPL-3.0-or-later"),
	("MPFR", "CT_COMP_LIBS_MPFR", "mpfr", "LGPL-3.0-or-later"),
	("NCURSES", "CT_COMP_LIBS_NCURSES", "ncurses", "X11 (MIT-style)"),
	("ZLIB", "CT_COMP_LIBS_ZLIB", "zlib", "Zlib"),
	("ZSTD", "CT_COMP_LIBS_ZSTD", "zstd", "BSD-3-Clause or GPL-2.0-only"),
]
# The tarball extensions crosstool-ng fetches (scripts/functions' CT_GetFile tries them in this order).
TARBALL_EXTENSIONS = (".tar.xz", ".tar.lzma", ".tar.bz2", ".tar.gz", ".tgz", ".zip")

# A zip entry's date is a DOS date: a wall-clock time with no zone, which every unzipper (Expand-Archive, Explorer,
# unzip) reads as its own local time. The westmost zone is UTC-12 (IANA's Etc/GMT+12), so a date this many hours
# before the commit's UTC time is in the past for anyone, anywhere, who unpacks after the commit. Without it, west of
# UTC the files came out in the future and a fresh project's build re-ran CMake until ninja gave up (#886).
ZIP_WESTMOST_UTC_OFFSET_HOURS = 12

# A license whose terms ask for the source with the binary: the GNU licenses. "or" alternatives that give a
# non-copyleft choice still count, since we don't say which one we take.
COPYLEFT = re.compile(r"\b(L?GPL)-")

# The host tools tools/CMakeLists.txt installs (its install(TARGETS ...)), read back from CMake's install manifest.
HEADLESS_NAME = "chevoz_headless"
# chevoz, the emulator with a window (emu/CMakeLists.txt, CHEVOZ_WINDOW): janus run --window opens a disc in it (#739).
# Sebas chose on 13-12-2026 that the 0.1 package ships it, so getting started can show the disc running, not a PNG.
WINDOW_NAME = "chevoz"

# The files a toolchain folder holds that are not the toolchain: crosstool-ng's build log (paths of the machine that
# built it, megabytes of it), which the package leaves out.
TOOLCHAIN_LEFT_OUT = ("build.log.bz2",)

# The license files gathered from our tree into share/janus/licenses, by name: every third party's code that the
# package's programs and libraries hold keeps its license file beside it.
LICENSE_NAMES = ("LICENSE*", "COPYING*", "NOTICE*", "*-NOTICE.txt", "CREDITS.md", "AUTHORS", "CONTRIBUTORS", "OFL.txt")
# chevoz holds SDL3 (zlib), Dear ImGui (MIT) and its fonts (SIL OFL 1.1: Inter, JetBrains Mono, whose licence is
# OFL.txt, Font Awesome Free), each with its licence file in its folder (emu/CREDITS.md). emu/third_party/licenses
# holds the licence files of code a submodule vendors without them (libchdr's zstd and miniz, #877).
# emu/third_party/saturn-fullset holds this tree's own files chevoz compiles (satdisc's image builder, satdsp's
# disassembler), copied byte for byte with this tree's LICENSE since saturn-chevoz#300: the licences' check asks for
# that copy, as it asks for any folder under third_party (#922).
LICENSE_ROOTS = ("sdk/janus", "tools/third_party", "emu/third_party/cdblock", "emu/third_party/libchdr",
	"emu/third_party/SDL", "emu/third_party/imgui", "emu/third_party/fonts", "emu/third_party/licenses",
	"emu/third_party/saturn-fullset")


def log(msg):
	print(msg, flush=True)


class Stage:
	"""Prints how long each step took: a package build is long, and its log says where it is."""

	def __init__(self, name):
		self.name = name

	def __enter__(self):
		self.start = time.monotonic()
		log(f"== {self.name}")
		return self

	def __exit__(self, *exc):
		log(f"== {self.name}: {time.monotonic() - self.start:.1f} s")
		return False


def run(cmd, cwd=None, env=None):
	log("$ " + " ".join(str(c) for c in cmd))
	r = subprocess.run([str(c) for c in cmd], cwd=cwd, env=env)
	if r.returncode:
		raise SystemExit(f"package: {Path(str(cmd[0])).name} ended with {r.returncode}")


def git(*args, cwd=REPO):
	return subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, check=True).stdout.strip()


def sha256(path):
	h = hashlib.sha256()
	with open(path, "rb") as f:
		for block in iter(lambda: f.read(1 << 20), b""):
			h.update(block)
	return h.hexdigest()


def sdk_version():
	m = re.search(r"project\(janus VERSION (\d+\.\d+\.\d+)", (REPO / "sdk/CMakeLists.txt").read_text(encoding="utf-8"))
	if not m:
		raise SystemExit("package: no project(janus VERSION ...) in sdk/CMakeLists.txt")
	return m.group(1)


def host_platform_name():
	system = host_platform.system()
	if system == "Windows":
		return "windows-x64"
	if system == "Linux":
		return "linux-x64"
	if system == "Darwin":
		return "macos-universal"
	raise SystemExit(f"package: no package for {system}")


# ---- the toolchains ----

def ct_symbols(text):
	"""A crosstool-ng .config as {symbol: value}, "n" for the ones it writes as '# CT_X is not set'."""
	symbols = {}
	for line in text.splitlines():
		line = line.strip()
		if line.startswith("CT_") and "=" in line:
			key, value = line.split("=", 1)
			symbols[key] = value.strip('"')
		elif line.startswith("# CT_") and line.endswith(" is not set"):
			symbols[line[2:-len(" is not set")]] = "n"
	return symbols


def toolchain_config(root, target):
	path = Path(root) / "share" / f"{target}-ct-ng.config.bz2"
	if not path.is_file():
		raise SystemExit(f"package: {path} is missing: not a crosstool-ng toolchain for {target}")
	return ct_symbols(bz2.decompress(path.read_bytes()).decode("utf-8"))


# The symbols crosstool-ng's own configure writes about the machine it runs on (which tools it found, whether it can
# link statically), not choices of the recipe: a CI runner without svn says CT_CONFIGURE_has_svn is not set.
MACHINE_SYMBOLS = re.compile(r"^CT_CONFIGURE_has_")


def recipe_check(target, built, config_name):
	"""The symbols where the toolchain's own configuration and this commit's differ; [] when it was built from it."""
	recipe = ct_symbols((CONFIGS / target / config_name).read_text(encoding="utf-8"))
	return [k for k in sorted(set(built) | set(recipe))
		if not MACHINE_SYMBOLS.match(k) and built.get(k, "n") != recipe.get(k, "n")]


def toolchain_packages(built, tarballs, target):
	"""Each package the toolchain's configuration built: name, version, license and its exact tarball in <tarballs>."""
	packages = []
	missing = []
	for name, enabled_by, base, license_ in TOOLCHAIN_PACKAGES:
		if enabled_by and built.get(enabled_by) != "y":
			continue
		version = built.get(f"CT_{name}_VERSION")
		if not version:
			missing.append(f"{target}: CT_{name}_VERSION is not in its configuration")
			continue
		found = [tarballs / f"{base}-{version}{ext}" for ext in TARBALL_EXTENSIONS
			if (tarballs / f"{base}-{version}{ext}").is_file()]
		if not found:
			missing.append(f"{target}: no {base}-{version}.tar.* in {tarballs}")
			continue
		packages.append({"name": base, "version": version, "license": license_, "tarball": found[0]})
	if missing:
		raise SystemExit("package: the toolchain's sources are not all there (#659):\n  " + "\n  ".join(missing))
	return packages


def elf_is_static(path):
	"""True for an ELF program with no PT_INTERP: linked statically, so the C library it was linked with is inside it
	(the ELF format's program headers: e_phoff at 0x20, e_phentsize at 0x36, e_phnum at 0x38 in a 64-bit file)."""
	data = Path(path).read_bytes()
	if data[:4] != b"\x7fELF" or data[4] != 2:
		return False
	order = "little" if data[5] == 1 else "big"
	phoff = int.from_bytes(data[0x20:0x28], order)
	phentsize = int.from_bytes(data[0x36:0x38], order)
	phnum = int.from_bytes(data[0x38:0x3a], order)
	PT_INTERP = 3
	for i in range(phnum):
		at = phoff + i * phentsize
		if int.from_bytes(data[at:at + 4], order) == PT_INTERP:
			return False
	return True


def copy_toolchain(src, dst, keep_links):
	"""The toolchain into the stage, crosstool-ng's log left out. Windows has no links a user's unzip makes, so there
	every link becomes the file it points at (sdk/toolchain/README.md, Windows, step 6); a link Windows can't read (one
	a WSL copy left, a reparse point only WSL follows) stops the package, naming it."""
	def ignore(folder, names):
		return [n for n in names if Path(folder) == Path(src) and n in TOOLCHAIN_LEFT_OUT]
	failed = "package: these files of the toolchain can't be read (links copied from WSL? copy the toolchain following " \
		"its links, README's cp -rL):\n  "
	try:
		shutil.copytree(src, dst, symlinks=keep_links, ignore=ignore, dirs_exist_ok=True)
	except shutil.Error as e:
		bad = [str(a[0]) for a in e.args[0]][:8]
		raise SystemExit(failed + "\n  ".join(bad))
	if not keep_links:
		# On Windows, Python 3.14's shutil.copy2 copies a WSL link's reparse point as it is: copytree raises nothing,
		# and the copy can't be read either (WinError 1920), which showed only at the manifest (#923). Every copied
		# file must be readable.
		bad = []
		for folder, dirs, names in os.walk(dst):
			dirs.sort()
			for n in sorted(names):
				try:
					(Path(folder) / n).stat()
				except OSError:
					bad.append(str(Path(src) / (Path(folder) / n).relative_to(dst)))
		if bad:
			raise SystemExit(failed + "\n  ".join(bad[:8]))


# ---- what this tree builds ----

def cmake_host_args(plat):
	"""What the host programs need to run on a machine that has nothing installed: the C and C++ runtimes inside
	them, and on macOS both architectures from the oldest macOS supported."""
	if plat == "windows-x64":
		# MSVC's runtime statically (/MT): a clean Windows has no Visual C++ Redistributable.
		return ["-A", "x64", "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded"]
	if plat == "macos-universal":
		return ["-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64", f"-DCMAKE_OSX_DEPLOYMENT_TARGET={MACOS_DEPLOYMENT_TARGET}",
			"-DCMAKE_BUILD_TYPE=Release"]
	# Linux: glibc stays shared (every distribution has one); GCC's C++ runtime goes inside the headless, so a
	# distribution with an older libstdc++ runs it.
	return ["-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc"]


def read_install_manifest(build, prefix):
	"""The files CMake's install wrote, relative to the prefix, from install_manifest.txt."""
	path = Path(build) / "install_manifest.txt"
	files = set()
	prefix = Path(prefix).resolve()
	for line in path.read_text(encoding="utf-8").splitlines():
		if line.strip():
			files.add(Path(line).resolve().relative_to(prefix).as_posix())
	return files


def build_of(program):
	"""The CMake build folder a built program is in: the first folder above it with a CMakeCache.txt."""
	for folder in Path(program).resolve().parents:
		if (folder / "CMakeCache.txt").is_file():
			return folder
	raise SystemExit(f"package: {program} is not inside a CMake build folder, so its build can't say which third-party "
		"code it links (#873): give the program from the folder it was built in")


def emu_submodules_missing():
	"""The submodules under emu/ that are not checked out ('-' in git submodule status): emu itself and its own
	(third_party/libchdr, SDL, imgui), which only --recursive lists (#656)."""
	out = git("submodule", "status", "--recursive", "--", "emu")
	return [line.split()[1] for line in out.splitlines() if line.startswith("-")]


def check_emu_licenses(builds, cmake):
	"""The licence files of the third-party code the emulator's programs link, from each build's file API (#873);
	refuses, naming each one, when this tree lacks one. builds: [(build folder, its targets, configured just now)]."""
	need, unlicensed = set(), set()
	for build, targets, fresh in builds:
		if not fresh:
			emu_licenses.refresh(build, cmake)
		n, u, how = emu_licenses.required(build, LICENSE_NAMES, targets)
		log(f"package: {', '.join(targets)} in {build} link code under {len(n)} licence files (known by {how})")
		need.update(n)
		unlicensed.update(u)
	bad = [f"{rel} is missing: a licence file of third-party code the emulator links" for rel in
		emu_licenses.missing(sorted(need), REPO)]
	bad += [f"{rel}: the emulator links code from it and it has no licence file" for rel in sorted(unlicensed)]
	if bad:
		raise SystemExit("package: the emulator's third-party licences are not all there (#873):\n  " + "\n  ".join(bad))
	return sorted(need)


def find_built(build, name):
	hits = sorted(p for p in Path(build).rglob(name) if p.is_file())
	if not hits:
		raise SystemExit(f"package: no {name} under {build}")
	return hits[0]


def gather_licenses(stage):
	"""Our tree's license files into share/janus/licenses, folder by folder as they are in the tree."""
	out = stage / "share/janus/licenses"
	copied = []
	for rel in ("LICENSE", "emu/LICENSE", "emu/CREDITS.md"):
		dst = out / rel
		dst.parent.mkdir(parents=True, exist_ok=True)
		shutil.copy2(REPO / rel, dst)
		copied.append(rel)
	for root in LICENSE_ROOTS:
		base = REPO / root
		if not base.is_dir():
			raise SystemExit(f"package: {root} is missing (a submodule not checked out?)")
		for folder, dirs, names in os.walk(base):
			dirs.sort()
			for n in sorted(names):
				if any(fnmatch.fnmatch(n, pattern) for pattern in LICENSE_NAMES):
					rel = (Path(folder) / n).relative_to(REPO).as_posix()
					dst = out / rel
					dst.parent.mkdir(parents=True, exist_ok=True)
					shutil.copy2(Path(folder) / n, dst)
					copied.append(rel)
	return copied


# ---- the manifest ----

def classify(rel, janus_files, tools_files, nosys_files, headless_rel, window_rel, build_tool_files):
	for name, theirs in build_tool_files.items():
		if rel in theirs:
			return name
	if rel.startswith("m68k-elf/"):
		return "toolchain-m68k-elf"
	if rel in tools_files:
		return "host-tools"
	if rel in janus_files or rel in nosys_files:
		return "janus"
	if rel == headless_rel:
		return "chevoz-headless"
	if rel == window_rel:
		return "chevoz"
	if rel.startswith("share/janus/licenses/") or rel == "LICENSES.md":
		return "package"
	return "toolchain-sh2eb-elf"



def walk_files(stage):
	"""Every file under <stage>, links to files included (the tar keeps them as links). A link to a folder stops it:
	os.walk lists one among the folders and doesn't enter it, so neither the manifest nor the archive would hold it,
	and no toolchain built here has one (12-12-2026: none in the Linux sh2eb-elf and m68k-elf)."""
	files = []
	for folder, dirs, names in os.walk(stage):
		for d in dirs:
			if os.path.islink(os.path.join(folder, d)):
				raise SystemExit(f"package: {os.path.join(folder, d)} is a link to a folder, which the package can't hold")
		dirs.sort()
		for n in sorted(names):
			p = Path(folder) / n
			files.append(p.relative_to(stage).as_posix())
	return files


def refused_names(files):
	"""The files of a package whose names janus update refuses (#43; tools/janus/update.c, inner_path): it takes
	printable ASCII with none of the characters Windows reads as something else, and no part that is empty, ends in a
	dot or has a blank at an end; a link's name no blank at all. A package with another couldn't be updated to."""
	def good(part):
		return part and part[-1] != "." and part == part.strip(" ") and all(" " <= c <= "~" and c not in '\\:*?"<>|' for c in part)
	return [f for f in files if not all(good(part) for part in f.split("/"))]


def write_licenses_md(stage, components):
	lines = [
		"# What this package holds, its licenses, and where each source is",
		"",
		"Written by tools/package/package.py. Every file of the package is in MANIFEST.json with its component and its",
		"SHA-256. The sources named here are attached to the same release as this package (#659): the GNU licenses",
		"ask for the source of what is given in binary form, and the release carries it so nobody has to ask.",
		"",
		"| component | version | license | source in the release |",
		"|---|---|---|---|",
	]
	for c in components:
		sources = ", ".join(s["file"] for s in c["sources"]) or "-"
		lines.append(f"| {c['name']} | {c['version']} | {c['license']} | {sources} |")
		for p in c.get("packages", []):
			lines.append(f"| &nbsp;&nbsp;{p['name']} | {p['version']} | {p['license']} | {p['file']} |")
	lines += [
		"",
		"The license texts: share/licenses/ (the toolchains', as crosstool-ng copied them; m68k-elf/share/licenses/ for",
		"the 68000's; cmake/ and ninja/ beside them, whose programs are the ones their projects publish, at the address and",
		"with the SHA-256 MANIFEST.json gives), share/janus/licenses/ (this repository's and the third parties' code in Janus, the host tools and",
		"the emulator's two programs). stb_image and stb_truetype (tools/third_party/stb) carry their license, public domain or MIT,",
		"at the end of their own source.",
		"",
	]
	(stage / "LICENSES.md").write_text("\n".join(lines), encoding="utf-8", newline="\n")


# ---- the archive ----

def zip_date(mtime):
	"""The DOS date every zip entry gets: the commit's UTC time moved back to the westmost zone (#886)."""
	when = datetime.datetime.fromtimestamp(mtime, datetime.timezone.utc)
	when -= datetime.timedelta(hours=ZIP_WESTMOST_UTC_OFFSET_HOURS)
	return when.timetuple()[:6]


def make_archive(stage, out_file, kind, mtime):
	"""Entries sorted, every date the commit's (the zip's moved back by zip_date): the same stage gives the same
	archive."""
	root = stage.name
	entries = sorted(walk_files(stage))
	if kind == "zip":
		date = zip_date(mtime)
		with zipfile.ZipFile(out_file, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
			for rel in entries:
				info = zipfile.ZipInfo(f"{root}/{rel}", date_time=date)
				info.compress_type = zipfile.ZIP_DEFLATED
				mode = os.stat(stage / rel).st_mode
				info.external_attr = (stat.S_IMODE(mode) | stat.S_IFREG) << 16
				with open(stage / rel, "rb") as f:
					z.writestr(info, f.read())
		return
	def normalize(info):
		info.mtime = mtime
		info.uid = info.gid = 0
		info.uname = info.gname = ""
		return info
	with tarfile.open(out_file, "w:xz", format=tarfile.PAX_FORMAT) as t:
		folders = set()
		for rel in entries:
			parts = rel.split("/")[:-1]
			for i in range(1, len(parts) + 1):
				folder = "/".join(parts[:i])
				if folder not in folders:
					folders.add(folder)
					t.add(stage / folder, f"{root}/{folder}", recursive=False, filter=normalize)
			t.add(stage / rel, f"{root}/{rel}", recursive=False, filter=normalize)


# ---- the steps ----

def main(argv):
	ap = argparse.ArgumentParser(description="Builds the SDK's package for this platform (#657).")
	ap.add_argument("--toolchain", required=True, type=Path, help="the sh2eb-elf toolchain's folder")
	ap.add_argument("--m68k-toolchain", required=True, type=Path, help="the m68k-elf toolchain's folder")
	ap.add_argument("--toolchain-sources", required=True, type=Path, help="crosstool-ng's tarballs (CT_LOCAL_TARBALLS_DIR)")
	ap.add_argument("--platform", choices=sorted(PLATFORMS), default=None)
	ap.add_argument("--work", type=Path, default=None, help="build folders and the stage (default build/package/<platform>)")
	ap.add_argument("--out", type=Path, default=None, help="where the archive goes (default <work>)")
	ap.add_argument("--headless", type=Path, default=None, help="a built chevoz_headless instead of building emu/")
	ap.add_argument("--window", type=Path, default=None, help="a built chevoz instead of building emu/")
	ap.add_argument("--libc-source", type=Path, action="append", default=[],
		help="the source of the C library a static toolchain program was linked with (Linux's gdb, glibc)")
	ap.add_argument("--libyaul-ip", type=Path, default=REPO / "sdk/libyaul/libyaul/ip")
	ap.add_argument("--cmake", default=os.environ.get("CMAKE", "cmake"))
	ap.add_argument("--allow-stale-toolchain", action="store_true")
	ap.add_argument("--allow-newer-glibc", action="store_true",
		help="linux-x64: package programs that ask for a glibc or libstdc++ over the ceiling (#723)")
	args = ap.parse_args(argv)

	plat = args.platform or host_platform_name()
	spec = PLATFORMS[plat]
	version = sdk_version()
	commit = git("rev-parse", "HEAD")
	dirty = bool(git("status", "--porcelain", "--untracked-files=no"))
	commit_time = int(git("log", "-1", "--format=%ct", "HEAD"))
	name = f"janus-{version}-{plat}"
	work = (args.work or REPO / "build/package" / plat).resolve()
	out_dir = (args.out or work).resolve()
	stage = work / "stage" / name
	cmake = args.cmake
	tarballs = args.toolchain_sources.resolve()
	started = time.monotonic()
	log(f"package: {name} from {commit}{' (dirty tree)' if dirty else ''}")

	# The emulator's licences first (#873): what its programs link is known from their build's configure, and a
	# package without one of those licence files is not made, so it is said before the long steps.
	host = cmake_host_args(plat)
	headless_name = HEADLESS_NAME + spec["exe"]
	window_name = WINDOW_NAME + spec["exe"]
	targets = [t for t, given in ((HEADLESS_NAME, args.headless), (WINDOW_NAME, args.window)) if not given]
	emu_build = work / "emu"
	with Stage("emulator's licences"):
		builds = []
		if targets:
			absent = emu_submodules_missing()
			if absent:
				raise SystemExit("package: the emulator's build needs these submodules, with their code and licence files "
					"(#873): " + ", ".join(absent) + " (git submodule update --init --recursive emu)")
			emu_licenses.ask(emu_build)
			run([cmake, "-S", REPO / "emu", "-B", emu_build, "-DCHEVOZ_WINDOW=ON", *host])
			builds.append((emu_build, targets, True))
		for target, given in ((HEADLESS_NAME, args.headless), (WINDOW_NAME, args.window)):
			if given:
				builds.append((build_of(given), [target], False))
		emu_licences = check_emu_licenses(builds, cmake)

	# The toolchains: built from this commit's recipe, and every package's tarball at hand.
	recipe_matches = True
	toolchains = {}
	for target, root in (("sh2eb-elf", args.toolchain), ("m68k-elf", args.m68k_toolchain)):
		root = root.resolve()
		if not (root / "bin" / f"{target}-gcc{spec['exe']}").is_file():
			raise SystemExit(f"package: no bin/{target}-gcc{spec['exe']} in {root}")
		built = toolchain_config(root, target)
		differ = recipe_check(target, built, spec["config"])
		if differ:
			recipe_matches = False
			msg = (f"{root} was not built from this commit's {target}/{spec['config']}: "
				f"{len(differ)} symbols differ ({', '.join(differ[:6])}{'...' if len(differ) > 6 else ''})")
			if not args.allow_stale_toolchain:
				raise SystemExit("package: " + msg)
			log("package: WARNING " + msg)
		toolchains[target] = {"root": root, "config": built,
			"packages": toolchain_packages(built, tarballs, target)}

	if stage.exists():
		shutil.rmtree(stage)
	stage.mkdir(parents=True)

	with Stage("toolchains"):
		keep_links = plat != "windows-x64"
		copy_toolchain(toolchains["sh2eb-elf"]["root"], stage, keep_links)
		copy_toolchain(toolchains["m68k-elf"]["root"], stage / "m68k-elf", keep_links)
	toolchain_files = set(walk_files(stage))

	tools_build = work / "tools"
	with Stage("host tools"):
		run([cmake, "-S", REPO / "tools", "-B", tools_build, *host])
		run([cmake, "--build", tools_build, "--config", "Release", "--parallel"])
		run([cmake, "--install", tools_build, "--config", "Release", "--prefix", stage])
	tools_files = read_install_manifest(tools_build, stage)

	sdk_build = work / "sdk"
	with Stage("Janus"):
		run([cmake, "-S", REPO / "sdk", "-B", sdk_build, "-G", "Ninja", "--toolchain", REPO / "sdk/cmake/sh2eb-elf.cmake",
			"-DCMAKE_BUILD_TYPE=Release", f"-DSATURN_TOOLCHAIN={stage}", f"-DSATURN_HOST_TOOLS={tools_build}",
			f"-DLIBYAUL_IP_DIR={args.libyaul_ip.resolve()}", "-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"])
		run([cmake, "--build", sdk_build])
		run([cmake, "--install", sdk_build, "--prefix", stage])
	janus_files = read_install_manifest(sdk_build, stage)
	overwritten = sorted((janus_files | tools_files) & toolchain_files)
	if overwritten:
		raise SystemExit("package: the install overwrote the toolchain's " + ", ".join(overwritten[:8]))

	with Stage("nosys.specs"):
		# sdk/toolchain/README.md's last step of a toolchain, run here against the package's copy so it is built by
		# the package's own GCC on its own platform (a Windows toolchain is built on Linux, which can't run it).
		before = set(walk_files(stage))
		run([cmake, f"-DSATURN_TOOLCHAIN={stage}", f"-DBUILD_DIR={work / 'nosys'}", "-P",
			REPO / "sdk/toolchain/nosys/install.cmake"])
		nosys_files = {"sh2eb-elf/lib/nosys.specs", "sh2eb-elf/lib/libnosys-saturn.a"}
		missing = nosys_files - set(walk_files(stage))
		if missing:
			raise SystemExit(f"package: nosys/install.cmake did not write {sorted(missing)}")
		extra = set(walk_files(stage)) - before - nosys_files
		if extra:
			raise SystemExit(f"package: nosys/install.cmake wrote more than its two files: {sorted(extra)[:8]}")

	with Stage("emulator"):
		# The two programs from one build of emu/ (configured with the licences' check above): the window's SDL3 and
		# Dear ImGui are its pinned submodules, built statically into chevoz (CHEVOZ_WINDOW), so it needs nothing
		# installed but the system's graphics drivers.
		if targets:
			run([cmake, "--build", emu_build, "--config", "Release", "--target", *targets, "--parallel"])
		headless = args.headless.resolve() if args.headless else find_built(emu_build, headless_name)
		window = args.window.resolve() if args.window else find_built(emu_build, window_name)
		shutil.copy2(headless, stage / "bin" / headless_name)
		shutil.copy2(window, stage / "bin" / window_name)

	with Stage("CMake and Ninja"):
		# What a project's build runs, so a user installs neither (#20). Before the two checks below, which read them too.
		build_tool_components, build_tool_files = build_tools.install(stage, plat, work / "build-tools", cmake)

	glibc = None
	if plat == "linux-x64":
		with Stage("glibc ceiling"):
			# Every 64-bit program of the stage, the toolchains' included: one over the ceiling doesn't start on the
			# oldest distribution the package is for (#723).
			results = glibc_ceiling.scan(stage)
			bad, messages = glibc_ceiling.over(results, glibc_ceiling.GLIBC_CEILING, glibc_ceiling.GLIBCXX_CEILING)
			glibc = {"ceiling": glibc_ceiling.GLIBC_CEILING, "glibcxx_ceiling": glibc_ceiling.GLIBCXX_CEILING,
				"highest": glibc_ceiling.show(glibc_ceiling.highest(results, 1)),
				"highest_glibcxx": glibc_ceiling.show(glibc_ceiling.highest(results, 2)),
				"programs": len(results), "within": not bad}
			log(f"package: {len(results)} programs, highest GLIBC_{glibc['highest']}, GLIBCXX_{glibc['highest_glibcxx']}"
				f" (ceiling GLIBC_{glibc['ceiling']}, GLIBCXX_{glibc['glibcxx_ceiling']}): {len(bad)} over")
			if bad and not args.allow_newer_glibc:
				raise SystemExit("package: programs over the glibc ceiling; build on Ubuntu 22.04 (sdk/toolchain/README.md) or"
					" give --allow-newer-glibc:\n  " + "\n  ".join(messages[:12]))

	macos = None
	if plat == "macos-universal":
		with Stage("oldest macOS"):
			# Every Mach-O of the stage, the toolchains' included: a newer runner runs a program built for its own
			# macOS, so only what the program asks for shows that Monterey can't (cc1 asked for 15.0 and stopped on a
			# libc++ symbol Monterey lacks, run 50563765626, #19).
			results = macos_floor.scan(stage)
			bad = macos_floor.over(results, MACOS_DEPLOYMENT_TARGET)
			macos = {"floor": MACOS_DEPLOYMENT_TARGET, "newest": macos_floor.version_text(macos_floor.newest(results)),
				"files": len(results), "within": not bad}
			log(f"package: {len(results)} Mach-O files, newest minimum macOS {macos['newest']} (floor {macos['floor']}): "
				f"{len(bad)} over")
			if bad:
				raise SystemExit("package: Mach-O files that ask for a macOS newer than the package's oldest (a toolchain "
					"built without MACOSX_DEPLOYMENT_TARGET, sdk/toolchain/build.py):\n  " + "\n  ".join(bad[:12]))

	with Stage("licenses and manifest"):
		gather_licenses(stage)
		# Every licence file the check above asked for, in the package: one under a folder LICENSE_ROOTS doesn't walk
		# would be left out by gather_licenses.
		left_out = [rel for rel in emu_licences if not (stage / "share/janus/licenses" / rel).is_file()]
		if left_out:
			raise SystemExit("package: these licence files of the emulator's third-party code were not gathered (a folder "
				"LICENSE_ROOTS lacks, #873):\n  " + "\n  ".join(left_out))
		repo_archive = f"saturn-fullset-{commit[:12]}.tar.xz"   # tools/package/sources.py's name for it
		ours = {"commit": commit, "sources": [{"file": repo_archive}]}
		emu_commit = git("rev-parse", "HEAD:emu")   # the commit of saturn-chevoz the tree pins
		components = []
		for target in ("sh2eb-elf", "m68k-elf"):
			t = toolchains[target]
			c = t["config"]
			pkgs = [{"name": p["name"], "version": p["version"], "license": p["license"], "file": p["tarball"].name,
				"sha256": sha256(p["tarball"])} for p in t["packages"]]
			by = {p["name"]: p["version"] for p in pkgs}
			version_text = ", ".join(f"{n} {by[n]}" for n in ("gcc", "binutils", "gdb", "picolibc") if n in by)
			components.append({
				"name": f"toolchain-{target}",
				"version": version_text,
				"license": "GPL-3.0-or-later and others (the packages below)",
				"copyleft": True,
				"commit": commit,
				"recipe": f"sdk/toolchain/janus-build-scripts/configs/{target}/{spec['config']}",
				"recipe_matches": not recipe_check(target, c, spec["config"]),
				"crosstool_ng": git("rev-parse", "HEAD", cwd=REPO / "sdk/toolchain/janus-build-scripts/crosstool-ng")
					if (REPO / "sdk/toolchain/janus-build-scripts/crosstool-ng/.git").exists() else None,
				"packages": pkgs,
				# The recipe and crosstool-ng are in the tree's archive; each package's tarball beside it.
				"sources": [{"file": p["file"], "sha256": p["sha256"]} for p in pkgs] + ours["sources"],
			})
		gdb = stage / "bin" / f"sh2eb-elf-gdb{spec['exe']}"
		if plat == "linux-x64" and gdb.is_file() and elf_is_static(gdb):
			# A gdb built with CT_GDB_CROSS_STATIC=y (libyaul's setting; ours links it dynamically since 13-12-2026,
			# sdk/toolchain/README.md) carries the C library of the machine that built it, glibc (LGPL-2.1-or-later),
			# whose source then goes in the release too. None given: the component has no source and the release's
			# check fails (check_sources.py), as it must.
			libc = [{"file": p.name, "sha256": sha256(p)} for p in args.libc_source]
			components.append({"name": "glibc (inside bin/sh2eb-elf-gdb, linked statically)",
				"version": "the toolchain builder's", "license": "LGPL-2.1-or-later", "copyleft": True,
				"commit": None, "sources": libc, "files": [f"bin/sh2eb-elf-gdb{spec['exe']}"]})
		components += [
			{"name": "janus", "version": version, "license": "MIT and others (share/janus/licenses)", "copyleft": False,
				**ours},
			{"name": "host-tools", "version": version, "license": "MIT and others (share/janus/licenses)",
				"copyleft": False, **ours},
			# The emulator is saturn-chevoz, the submodule emu (#656): its version is the commit this tree pins, and its
			# source is in the tree's archive (sources.py's SUBMODULES).
			{"name": "chevoz-headless", "version": emu_commit[:12], "license": "GPL-2.0-or-later", "copyleft": True, **ours},
			# The window holds SDL3 and Dear ImGui, whose sources the tree's archive carries (sources.py's SUBMODULES):
			# the GPL asks for the whole program's source, the libraries it is linked with included.
			{"name": "chevoz", "version": emu_commit[:12],
				"license": "GPL-2.0-or-later (with SDL3: Zlib, Dear ImGui: MIT, its fonts: OFL-1.1)", "copyleft": True,
				**ours},
			{"name": "package", "version": version, "license": "MIT", "copyleft": False, **ours},
		]
		components += build_tool_components
		write_licenses_md(stage, components)
		refused = refused_names(walk_files(stage))
		if refused:
			raise SystemExit("package: janus update refuses these names (#43):\n  " + "\n  ".join(refused[:8]))
		files = []
		for rel in walk_files(stage):
			p = stage / rel
			files.append({"path": rel, "component": classify(rel, janus_files, tools_files, nosys_files, f"bin/{headless_name}",
				f"bin/{window_name}", build_tool_files),
				"size": p.stat().st_size, "sha256": sha256(p),
				"executable": bool(os.stat(p).st_mode & stat.S_IXUSR) if os.name != "nt" else rel.endswith((".exe", ".dll"))})
		manifest = {
			"package": name, "version": version, "platform": plat, "commit": commit, "dirty": dirty,
			"recipe_matches": recipe_matches, "made_by": "tools/package/package.py",
			**({"glibc": glibc} if glibc else {}),
			**({"macos": macos} if macos else {}),
			"components": components, "files": files,
		}
		(stage / "MANIFEST.json").write_text(json.dumps(manifest, indent="\t") + "\n", encoding="utf-8", newline="\n")
		counts = {}
		for f in files:
			counts[f["component"]] = counts.get(f["component"], 0) + 1
		log("package: files by component: " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))

	out_dir.mkdir(parents=True, exist_ok=True)
	out_file = out_dir / f"{name}.{spec['archive']}"
	with Stage("archive"):
		if out_file.exists():
			out_file.unlink()
		make_archive(stage, out_file, spec["archive"], commit_time)
	log(f"package: {out_file} {out_file.stat().st_size} bytes sha256 {sha256(out_file)}")
	log(f"package: done in {time.monotonic() - started:.0f} s")
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
