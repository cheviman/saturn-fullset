#!/usr/bin/env python3
"""
Name:         build.py
Description:  One toolchain built from janus-build-scripts (#19): crosstool-ng with this commit's configuration for a
              target and a host; for sh2eb-elf on Linux and macOS, nosys.specs (nosys/install.cmake); for Windows,
              the steps after crosstool-ng that sdk/toolchain/README.md lists by hand (the LTO plugin with a 64-bit
              off_t, libwinpthread-1.dll beside the programs, the links copied as files). CI builds with it: the
              SDK's checks (.github/workflows/sdk.yml) and the packages (.github/workflows/package.yml, #657).
Version:      0.3.2
Created:      12-12-2026
Modified:     20-12-2026 (0.3.2: macOS builds for Monterey, MACOSX_DEPLOYMENT_TARGET, and checks every Mach-O asks for it, #19);
              19-12-2026 (0.3.1: ncurses from the GNU mirror first, checked by crosstool-ng's sha512, #19);
              15-12-2026 (MacPorts where Homebrew is not, macOS 12 on the Intel Mac, ~/src made for the tarballs, #19);
              13-12-2026 (the build machine's glibc against the release's ceiling, #723; joined with main's,
              fc4fe9f8: macOS's Homebrew PATH, the case-sensitive disk image, nosys.specs; one command line, this one)
Author:       Sebastian Toyos

    python3 sdk/toolchain/build.py --target sh2eb-elf|m68k-elf --host linux|windows|macos [--prefix <folder>]
        [--work <folder>] [--tarballs <folder>] [--offline] [--build-toolchain <folder>] [--crosstool-ng <folder>]

    python3 sdk/toolchain/build.py --target sh2eb-elf --host linux
    python3 sdk/toolchain/build.py --target sh2eb-elf --host macos --prefix ~/.local/x-tools

Runs on Linux (hosts linux and windows: the Windows one is a Canadian build, sdk/toolchain/README.md) and on macOS
(host macos, on that Mac's own architecture; tools/package/lipo_merge.py makes the universal folder of two). The
toolchain's own build needs a POSIX shell and GNU make, as crosstool-ng and GCC's configure are shell scripts: that
is the one step of the SDK that does (sdk/toolchain/README.md); this script only runs it the same way everywhere.
Each stage prints how long it took.

The configuration is configs/<target>/<the host's file>. The toolchain goes into <prefix>/<target>, or
<prefix>/HOST-x86_64-w64-mingw32/<target> for Windows (the configuration's CT_PREFIX_DIR, with CT_PREFIX set to
<prefix>; by default ~/.local/x-tools, where sdk/cmake/sh2eb-elf.cmake looks). The work folder is
<work>/<host>/<target>, <work> by default build/toolchain under the repository's root. The configuration is copied
as it is: the package checks that the toolchain's own copy of it (share/<target>-ct-ng.config.bz2) is this commit's
file, so nothing here edits it. That is also why --tarballs works through HOME: the configuration keeps the upstream
tarballs in ${HOME}/src (CT_LOCAL_TARBALLS_DIR, and CT_SAVE_TARBALLS saves the ones it downloads there), so HOME is
pointed at a folder whose src is <tarballs>.

macOS needs Homebrew's packages (README.md, "macOS"): the GNU tools go first on the PATH this script gives
crosstool-ng, from each package's gnubin folder, and binutils last, as crosstool-ng's own CI does, so that Apple's
ar and ranlib stay the ones that build the host's programs. crosstool-ng refuses a file system that does not tell a
from A, macOS's default: there the build and the install go to a case-sensitive sparse disk image beside the work
folder, and the toolchain is copied out of it to the prefix.

--crosstool-ng is a checkout of crosstool-ng at the submodule's commit, for a tree checked out on Windows and built
in WSL: git's core.autocrlf gives the submodule CRLF line ends (the repository's .gitattributes doesn't reach into a
submodule), and its ./bootstrap then stops on "bash\r" (12-12-2026).

A Linux toolchain's programs ask for the glibc of the machine that built them or a later one. The release's is
built on Ubuntu 22.04 (glibc 2.35, tools/package/glibc_ceiling.py's ceiling, #723); on a newer machine this script
says so before building, since package.py will refuse what it builds (or mark it with --allow-newer-glibc).

--offline runs crosstool-ng in a network namespace of its own (unshare --net), so it can only build from the
tarballs already there: #659's check that the release's sources alone build the toolchain.

The command line is this one, not main's "<target>/<configuration>" of fc4fe9f8: the host is what the Windows
steps, the package's platforms and the install folder depend on, and each host has exactly one configuration file,
so naming the file added nothing (13-12-2026).
"""

import argparse
import hashlib
import os
import platform
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SCRIPTS = HERE / "janus-build-scripts"
CT_NG_SRC = SCRIPTS / "crosstool-ng"
MACOS = platform.system() == "Darwin"
sys.path.insert(0, str(ROOT / "tools/package"))
import glibc_ceiling  # noqa: E402 (the release's ceiling, one place)
import macos_floor  # noqa: E402 (the oldest macOS the package runs on, one place)

CONFIG_BY_HOST = {
	"linux": "native-linux.config",
	"windows": "host-x86_64-w64-mingw32.config",
	"macos": "native-macos.config",
}
# The Windows toolchain's host triplet (the configuration's CT_HOST): crosstool-ng's install folder is
# HOST-<triplet>/<target>, and mingw-w64's tools carry it as their prefix.
MINGW = "x86_64-w64-mingw32"
# Ubuntu's mingw-w64 (package g++-mingw-w64-x86-64-posix): the posix threads variant's names end in -posix, and its
# winpthreads DLL is here (sdk/toolchain/README.md, Windows, steps 2 and 5).
MINGW_POSIX_SUFFIX = "-posix"
MINGW_WINPTHREAD = Path(f"/usr/{MINGW}/lib/libwinpthread-1.dll")
# Where WSL serves the sockets that run Windows programs from Linux (binfmt_misc's WSLInterop): hidden for the
# Canadian build, or GCC's configure runs the .exe it just built and decides it is not cross compiling
# (sdk/toolchain/README.md, Windows, step 3).
WSL_RUN = Path("/run/WSL")
# binutils is configured with _FILE_OFFSET_BITS=64 and GCC's lto-plugin is not; on Windows long is 32 bits, so the two
# read ld_plugin_input_file's off_t fields differently and the plugin claims nothing (README, Windows, step 4).
LTO_PLUGIN_CFLAGS = "-O2 -g -pipe -I{complibs}/include -D_FILE_OFFSET_BITS=64"
# The disk image's size is a ceiling, not what it takes: a sparse image grows as it is written. The sh2eb-elf
# build with both multilibs left about 6 GB in .build on Linux (05-12-2026), and the install is 0.3 GB.
IMAGE_SIZE = "20g"
# Tarballs taken from a mirror crosstool-ng doesn't try first, by the configuration's CT_<KEY>_VERSION. ncurses: its
# first mirror in crosstool-ng is invisible-mirror.net, which gave GitHub's Linux runner (sh2eb-elf) a file whose
# sha512 wasn't the tarball's, a different one in each of two runs (50529061442 and 50529058096, 19-12-2026), while
# the m68k-elf job beside it got the tarball; from this machine both mirrors gave it that day. //? Why the runner got
# another file is not known (an error page is likely: the size wasn't logged). The GNU mirror is the second one
# crosstool-ng lists, and the file is kept only if crosstool-ng's own sha512 matches.
FALLBACK_SOURCES = {
	"NCURSES": "https://ftp.gnu.org/gnu/ncurses/ncurses-{version}.tar.gz",
}
FALLBACK_TIMEOUT = 120  # seconds for one download; ncurses 6.1 is 3.4 MB
# Mach-O's magic numbers as a file's first four bytes: thin 64-bit and 32-bit (either byte order) and universal.
MACHO_MAGIC = (b"\xcf\xfa\xed\xfe", b"\xfe\xed\xfa\xcf", b"\xce\xfa\xed\xfe", b"\xfe\xed\xfa\xce",
	b"\xca\xfe\xba\xbe")
# Homebrew's packages whose GNU tools crosstool-ng's configure and scripts call by their plain names (sed, make,
# grep, tar, libtool, awk, sha512sum, install), from their gnubin folders.
GNUBIN = ("coreutils", "findutils", "gnu-sed", "gnu-tar", "grep", "make", "libtool", "gawk")
# Keg-only packages put on the PATH by their bin folder: macOS's own bison (2.3), flex, m4 and makeinfo are older
# than the configurations' checks (CT_CONFIGURE_has_bison_2_7_or_newer, ...).
KEG_BIN = ("bison", "flex", "m4", "texinfo", "ncurses")
# What README.md lists for macOS, installed by the CI's step.
BREW = ("autoconf", "automake", "bash", "binutils", "bison", "coreutils", "findutils", "flex", "gawk", "gnu-sed",
	"gnu-tar", "grep", "help2man", "libtool", "lzip", "m4", "make", "meson", "ncurses", "ninja", "texinfo", "wget",
	"xz", "zstd", "gettext")
# MacPorts, where Homebrew no longer installs: macOS 12 and older (the Intel Mac, on Monterey, #19). Every GNU package
# puts its plain names in one gnubin folder, the tools Homebrew keeps keg-only are plain in its bin, and binutils'
# plain names are in a folder named by the host's triplet (/opt/local/x86_64-apple-darwin21.6.0/bin on that Mac).
MACPORTS = Path("/opt/local")
PORTS = ("autoconf", "automake", "bash", "binutils", "bison", "coreutils", "findutils", "flex", "gawk", "gettext",
	"gmake", "gnutar", "grep", "gsed", "help2man", "libtool", "lzip", "m4", "meson", "ncurses", "ninja", "texinfo",
	"wget", "xz", "zstd")
# The names crosstool-ng calls that macOS has older or BSD versions of: from MacPorts' gnubin, or its bin.
PORT_GNUBIN = ("sed", "make", "grep", "tar", "libtool", "awk", "sha512sum", "install", "find", "xargs", "m4")
PORT_BIN = ("bison", "flex", "makeinfo", "help2man", "autoconf", "automake", "bash", "lzip", "xz", "zstd")


def log(msg):
	print(msg, flush=True)


def stage(name, start):
	log(f"build: {name} took {time.monotonic() - start:.0f} s")


def run(cmd, env=None, cwd=None):
	log("$ " + " ".join(str(c) for c in cmd))
	r = subprocess.run([str(c) for c in cmd], env=env, cwd=cwd)
	if r.returncode:
		raise SystemExit(f"build: {Path(str(cmd[0])).name} ended with {r.returncode}")


def config_value(config, name):
	for line in config.read_text(encoding="utf-8").splitlines():
		if line.startswith(f"{name}="):
			return line.split("=", 1)[1].strip('"')
	raise SystemExit(f"build: {config} has no {name}")


def chksum(ct_src, name, version, tarball):
	"""crosstool-ng's own sha512 of a package's tarball (packages/<name>/<version>/chksum), the one it checks."""
	for line in (ct_src / "packages" / name / version / "chksum").read_text(encoding="utf-8").splitlines():
		kind, file, digest = (line.split() + ["", "", ""])[:3]
		if kind == "sha512" and file == tarball:
			return digest
	raise SystemExit(f"build: crosstool-ng's chksum for {name} {version} has no sha512 of {tarball}")


def fetch_fallbacks(config, ct_src, tarballs):
	"""The tarballs of FALLBACK_SOURCES not yet in tarballs, downloaded from the fallback mirror and kept only if
	crosstool-ng's own sha512 matches; crosstool-ng then takes them from its local tarballs folder. A mirror that
	fails or gives another file is left to crosstool-ng's own download, which says why."""
	for key, url in FALLBACK_SOURCES.items():
		version = config_value(config, f"CT_{key}_VERSION")
		url = url.format(version=version)
		tarball = url.rsplit("/", 1)[1]
		dst = tarballs / tarball
		if dst.is_file():
			continue
		expected = chksum(ct_src, key.lower(), version, tarball)
		t = time.monotonic()
		try:
			with urllib.request.urlopen(url, timeout=FALLBACK_TIMEOUT) as response:
				data = response.read()
		except OSError as e:
			log(f"build: {url}: {e}; crosstool-ng downloads {tarball} itself")
			continue
		got = hashlib.sha512(data).hexdigest()
		if got != expected:
			log(f"build: {url} gave {len(data)} bytes, sha512 {got[:16]}..., not crosstool-ng's {expected[:16]}...; "
				f"crosstool-ng downloads {tarball} itself")
			continue
		tmp = dst.with_suffix(dst.suffix + ".part")
		tmp.write_bytes(data)
		tmp.replace(dst)
		stage(f"{tarball} from {url} (sha512 as crosstool-ng's)", t)


def brew_prefix(package=None):
	cmd = ["brew", "--prefix"] + ([package] if package else [])
	return Path(subprocess.run(cmd, capture_output=True, text=True, check=True).stdout.strip())


def environment():
	"""The environment crosstool-ng is built and run in, and the flags its own build alone takes: on macOS, the GNU
	tools first and binutils last, from Homebrew or else from MacPorts."""
	env = dict(os.environ)
	if not MACOS:
		return env, {}
	# Apple's clang and ld build for the SDK's own macOS when nothing says otherwise: CI's macos-15 cc1 asked for 15.0
	# and called a libc++ function Monterey's /usr/lib/libc++.1.dylib lacks, so it stopped there (run 50563765626).
	# crosstool-ng passes the variable on to every configure and make it runs (it unsets MAKEFLAGS and GREP_OPTIONS).
	env["MACOSX_DEPLOYMENT_TARGET"] = macos_floor.MACOS_DEPLOYMENT_TARGET
	# Homebrew when it has the packages; else MacPorts, if it is there: the Intel Mac keeps an old Homebrew in
	# /usr/local without them beside the MacPorts that has them (15-12-2026).
	first = missing = None
	if shutil.which("brew"):
		try:
			first = [brew_prefix(p) / "libexec/gnubin" for p in GNUBIN]
			first += [brew_prefix(p) / "bin" for p in KEG_BIN]
			missing = [str(p) for p in first if not p.is_dir()]
		except subprocess.CalledProcessError as e:
			# An older Homebrew's "brew --prefix <package>" fails for a package it hasn't installed.
			first, missing = [], [" ".join(e.cmd)]
	if (first is None or missing) and (MACPORTS / "bin/port").is_file():
		return macports_environment(env)
	if first is None:
		raise SystemExit("build: macOS needs Homebrew's or MacPorts' GNU tools (README, macOS)")
	if missing:
		raise SystemExit("build: missing Homebrew packages' folders (brew install " + " ".join(BREW) + "):\n  " +
			"\n  ".join(missing))
	brew = brew_prefix()
	env["PATH"] = os.pathsep.join([str(p) for p in first] + [str(brew / "bin"), env["PATH"],
		str(brew_prefix("binutils") / "bin")])
	# crosstool-ng's own configure links kconfig against ncurses and gettext's libintl, both keg-only.
	inc = " ".join(f"-I{brew_prefix(p)}/include" for p in ("ncurses", "gettext"))
	lib = " ".join(f"-L{brew_prefix(p)}/lib" for p in ("ncurses", "gettext"))
	env["CPPFLAGS"] = (env.get("CPPFLAGS", "") + " " + inc).strip()
	env["LDFLAGS"] = (env.get("LDFLAGS", "") + " " + lib).strip()
	return env, {}


def macports_environment(env):
	"""MacPorts' gnubin and bin first, binutils' triplet folder last (as Homebrew's, so Apple's ar and ranlib build the
	host's programs). The include and library flags go to crosstool-ng's own build only: MacPorts' include folder
	holds every port, not one package as a Homebrew keg does, and a GCC configured with it could link a dylib of
	/opt/local (gettext's libintl, zstd) that a machine without MacPorts doesn't have."""
	gnubin, bin_ = MACPORTS / "libexec/gnubin", MACPORTS / "bin"
	binutils = sorted(MACPORTS.glob("*-apple-darwin*/bin"))
	missing = [str(gnubin / t) for t in PORT_GNUBIN if not (gnubin / t).exists()]
	missing += [str(bin_ / t) for t in PORT_BIN if not (bin_ / t).exists()]
	if not binutils or not (binutils[-1] / "objcopy").exists():
		missing.append(str(MACPORTS / "<triplet>/bin/objcopy"))
	if missing:
		raise SystemExit("build: missing MacPorts' tools (sudo port install " + " ".join(PORTS) + "):\n  " +
			"\n  ".join(missing))
	env["PATH"] = os.pathsep.join([str(gnubin), str(bin_), env["PATH"], str(binutils[-1])])
	# kconfig, in crosstool-ng's own build, links ncurses and gettext's libintl.
	own = {"CPPFLAGS": (env.get("CPPFLAGS", "") + f" -I{MACPORTS}/include").strip(),
		"LDFLAGS": (env.get("LDFLAGS", "") + f" -L{MACPORTS}/lib").strip()}
	return env, own


def case_sensitive(folder):
	"""crosstool-ng refuses a file system that does not tell a from A (crosstool-NG.sh, "is *not* case-sensitive!";
	macOS's default, libyaul-build-scripts#8)."""
	folder.mkdir(parents=True, exist_ok=True)
	probe = folder / ".case-probe"
	probe.write_text("a")
	try:
		return not (folder / ".CASE-PROBE").exists()
	finally:
		probe.unlink()


def attach_image(folder):
	"""A case-sensitive sparse disk image mounted at folder (made the first time): crosstool-ng checks both its work
	folder and its prefix."""
	image = folder.with_suffix(".sparseimage")
	if not image.exists():
		run(["hdiutil", "create", image, "-type", "SPARSE", "-size", IMAGE_SIZE, "-fs", "Case-sensitive APFS",
			"-volname", folder.name], cwd=ROOT)
	folder.mkdir(parents=True, exist_ok=True)
	if not os.path.ismount(folder):
		run(["hdiutil", "attach", image, "-mountpoint", folder, "-nobrowse"], cwd=ROOT)
	return image


def foreign_dylibs(tree):
	"""The libraries a Mach-O program or library of the tree links from outside macOS's own (/usr/lib, /System): a
	Mac without them couldn't run it. Apple's clang searches /usr/local by default, so a Homebrew there leaks into
	what configure finds: sh2eb-elf-gdb linked /usr/local/opt/xz/lib/liblzma.5.dylib on the Intel Mac (15-12-2026)."""
	found = []
	for path in sorted(p for p in tree.rglob("*") if p.is_file() and not p.is_symlink()):
		with open(path, "rb") as f:
			magic = f.read(4)
		if magic not in MACHO_MAGIC:
			continue
		out = subprocess.run(["otool", "-L", path], capture_output=True, text=True, check=True).stdout
		for line in out.splitlines()[1:]:
			lib = line.strip().split(" (")[0]
			if lib and not lib.startswith(("/usr/lib/", "/System/", "@rpath/", "@loader_path/", "@executable_path/")):
				found.append(f"{path.relative_to(tree)}: {lib}")
	return found


def collisions(tree):
	"""Names in one folder that differ only in case: copied to a case-insensitive file system they would overwrite
	each other."""
	found = []
	for dirpath, dirnames, filenames in os.walk(tree):
		seen = {}
		for name in dirnames + filenames:
			other = seen.setdefault(name.lower(), name)
			if other != name:
				found.append(f"{dirpath}: {other} and {name}")
	return found


def crosstool_ng(env, src, own):
	"""ct-ng built in its own folder (--enable-local), once; own is what that build alone takes (environment())."""
	ct_ng = src / "ct-ng"
	if ct_ng.is_file():
		return ct_ng
	if not (src / "bootstrap").is_file():
		raise SystemExit(f"build: {src} is empty: git submodule update --init sdk/toolchain/janus-build-scripts/crosstool-ng")
	with open(src / "bootstrap", "rb") as f:
		if b"\r\n" in f.readline():
			raise SystemExit(f"build: {src} has CRLF line ends (a Windows checkout): give --crosstool-ng a clone with LF")
	start = time.monotonic()
	env = {**env, **own}
	run(["./bootstrap"], env=env, cwd=src)
	run(["./configure", "--enable-local"], env=env, cwd=src)
	run(["make"], env=env, cwd=src)
	stage("crosstool-ng's own build", start)
	return ct_ng


def mingw_posix_shim(work):
	"""A folder of links to mingw-w64's posix variant without the -posix suffix (README, Windows, step 2): gdb 16 needs
	std::mutex, which the win32 variant Ubuntu calls by the plain names doesn't have."""
	shim = work / "mingw-posix-shim"
	shim.mkdir(parents=True, exist_ok=True)
	found = sorted(Path("/usr/bin").glob(f"{MINGW}-*{MINGW_POSIX_SUFFIX}"))
	if not found:
		raise SystemExit(f"build: no /usr/bin/{MINGW}-*{MINGW_POSIX_SUFFIX}: install mingw-w64 (README, Linux, step 1)")
	for f in found:
		link = shim / f.name[:-len(MINGW_POSIX_SUFFIX)]
		if link.is_symlink() or link.exists():
			link.unlink()
		link.symlink_to(f)
	return shim


def windows_after(target, work, toolchain, env, gcc_version):
	"""README's Windows steps 4 to 6 on the built toolchain."""
	build_top = work / ".build" / f"HOST-{MINGW}" / target
	plugin = build_top / "build/build-cc-gcc-final/lto-plugin"
	env = dict(env)
	env["PATH"] = f"{build_top / 'buildtools/bin'}{os.pathsep}{env['PATH']}"
	run(["make", "-C", plugin, "clean"], env=env)
	run(["make", "-C", plugin, f"CFLAGS={LTO_PLUGIN_CFLAGS.format(complibs=build_top / 'buildtools/complibs-host')}"],
		env=env)
	for folder in (f"libexec/gcc/{target}/{gcc_version}", "lib/bfd-plugins"):
		dst = toolchain / folder / "liblto_plugin.dll"
		if dst.is_symlink():
			dst.unlink()
		shutil.copy2(plugin / ".libs/liblto_plugin.dll", dst)
		run([f"{MINGW}-strip", dst], env=env)
	if not MINGW_WINPTHREAD.is_file():
		raise SystemExit(f"build: {MINGW_WINPTHREAD} is missing (mingw-w64's posix variant)")
	for folder in ("bin", f"{target}/bin", f"libexec/gcc/{target}/{gcc_version}"):
		shutil.copy2(MINGW_WINPTHREAD, toolchain / folder)
	# The links crosstool-ng leaves (bin/<target>-cc.exe, a license, the plugin's) become the files they point at:
	# Windows can't follow a Linux link, and a copy through \\wsl.localhost can't read one (README, step 6).
	links = [p for p in toolchain.rglob("*") if p.is_symlink()]
	for link in links:
		target_path = link.resolve()
		link.unlink()
		if target_path.is_dir():
			shutil.copytree(target_path, link)
		else:
			shutil.copy2(target_path, link)
	log(f"build: {len(links)} links copied as files")


def main(argv):
	ap = argparse.ArgumentParser(description="Builds one toolchain from janus-build-scripts (#19).")
	ap.add_argument("--target", required=True, choices=("sh2eb-elf", "m68k-elf"))
	ap.add_argument("--host", required=True, choices=sorted(CONFIG_BY_HOST))
	ap.add_argument("--prefix", type=Path, default=Path.home() / ".local/x-tools",
		help="the toolchain goes to PREFIX/<target> (default ~/.local/x-tools)")
	ap.add_argument("--work", type=Path, default=ROOT / "build/toolchain",
		help="the work folders' root: <work>/<host>/<target> (default build/toolchain)")
	ap.add_argument("--tarballs", type=Path, default=None, help="the upstream tarballs' folder (default ~/src)")
	ap.add_argument("--offline", action="store_true", help="no network: only the tarballs already there")
	ap.add_argument("--crosstool-ng", type=Path, default=CT_NG_SRC, help="crosstool-ng's source (default the submodule)")
	ap.add_argument("--build-toolchain", type=Path, default=None,
		help="windows: the Linux toolchain of the same target, first on PATH (default <prefix>/<target>)")
	args = ap.parse_args(argv)

	if os.name == "nt":
		raise SystemExit("build: the toolchain builds on Linux (for Linux and Windows) and on macOS (README)")
	started = time.monotonic()
	config = SCRIPTS / "configs" / args.target / CONFIG_BY_HOST[args.host]
	prefix = args.prefix.expanduser().resolve()
	work_root = args.work.expanduser().resolve()
	work = work_root / args.host / args.target
	env, own = environment()
	ct_ng = crosstool_ng(env, args.crosstool_ng.resolve(), own)

	# On macOS a case-insensitive work folder moves into a case-sensitive image, the install with it; anywhere else
	# it is an error.
	stage_prefix = prefix
	volume = None
	if not case_sensitive(work):
		if not MACOS:
			raise SystemExit(f"build: {work} is on a file system that does not tell upper from lower case, which "
				"crosstool-ng refuses: build on a case-sensitive one (README)")
		volume = work_root / f"{args.host}-{args.target}-cs"
		attach_image(volume)
		work = volume / "work"
		stage_prefix = volume / "x-tools"
	work.mkdir(parents=True, exist_ok=True)
	env["CT_PREFIX"] = str(stage_prefix)
	if args.tarballs:
		home = work / "home"
		home.mkdir(exist_ok=True)
		src = home / "src"
		args.tarballs.expanduser().resolve().mkdir(parents=True, exist_ok=True)
		if src.is_symlink() or src.exists():
			src.unlink()
		src.symlink_to(args.tarballs.expanduser().resolve(), target_is_directory=True)
		env["HOME"] = str(home)
	else:
		# crosstool-ng saves the tarballs only into a folder that exists: on the Intel Mac, with no ~/src, they stayed
		# in the work folder's .build and package.py found none (15-12-2026).
		(Path(env.get("HOME", str(Path.home()))) / "src").mkdir(exist_ok=True)

	shutil.copy2(config, work / ".config")
	if not args.offline:
		tarballs = args.tarballs.expanduser().resolve() if args.tarballs else Path(env.get("HOME", str(Path.home()))) / "src"
		fetch_fallbacks(config, args.crosstool_ng.resolve(), tarballs)
	if (work / "patches").exists():
		shutil.rmtree(work / "patches")
	shutil.copytree(SCRIPTS / "patches", work / "patches")

	if args.host == "windows":
		linux = (args.build_toolchain or prefix / args.target).expanduser().resolve()
		if not (linux / "bin" / f"{args.target}-gcc").is_file():
			raise SystemExit(f"build: the Windows toolchain is built with the Linux one first on PATH: none in {linux}")
		env["PATH"] = os.pathsep.join([str(mingw_posix_shim(work)), str(linux / "bin"), env["PATH"]])
		toolchain = prefix / f"HOST-{MINGW}" / args.target
	else:
		toolchain = prefix / args.target

	cmd = [str(ct_ng), "build"]
	hide_wsl = args.host == "windows" and WSL_RUN.exists()
	if hide_wsl or args.offline:
		# A namespace of the build's own: no root needed, the rest of the system untouched.
		flags = ["--map-current-user", "--keep-caps"] + (["--mount"] if hide_wsl else []) + (["--net"] if args.offline else [])
		inner = (f"mount -t tmpfs none {WSL_RUN} && " if hide_wsl else "") + 'exec "$0" "$@"'
		cmd = ["unshare", *flags, "sh", "-c", inner, *cmd]
	log(f"build: {args.target} for {args.host} from {config.relative_to(ROOT)} into {toolchain}, work {work}")
	if args.host == "linux":
		libc = os.confstr("CS_GNU_LIBC_VERSION") or ""
		mine = libc.split()[-1] if libc.startswith("glibc ") else None
		ceiling = glibc_ceiling.GLIBC_CEILING
		if mine and glibc_ceiling.version_tuple(mine) > glibc_ceiling.version_tuple(ceiling):
			log(f"build: this machine's glibc is {mine}, over the release's {ceiling}: the toolchain runs only where glibc"
				f" is {mine} or later, and package.py refuses it without --allow-newer-glibc (#723)")
		else:
			log(f"build: this machine's glibc is {mine or libc or 'unknown'} (the release's ceiling {ceiling})")
	t = time.monotonic()
	try:
		run(cmd, env=env, cwd=work)
	finally:
		stage("crosstool-ng", t)

	if volume:
		t = time.monotonic()
		clash = collisions(stage_prefix / args.target)
		if clash:
			raise SystemExit("build: names that differ only in case, which a case-insensitive file system can't "
				"hold:\n  " + "\n  ".join(clash))
		if toolchain.exists():
			shutil.rmtree(toolchain)
		prefix.mkdir(parents=True, exist_ok=True)
		# ditto keeps the tree's symbolic and hard links, as crosstool-ng installed them.
		run(["ditto", stage_prefix / args.target, toolchain], cwd=ROOT)
		stage("the copy out of the case-sensitive image", t)
		run(["hdiutil", "detach", volume], cwd=ROOT)
	if MACOS:
		foreign = foreign_dylibs(toolchain)
		if foreign:
			raise SystemExit("build: programs that link libraries a Mac without this machine's packages doesn't "
				"have:\n  " + "\n  ".join(foreign))
		log("build: every Mach-O of the toolchain links macOS's own libraries alone")
		results = macos_floor.scan(toolchain)
		newer = macos_floor.over(results, macos_floor.MACOS_DEPLOYMENT_TARGET)
		if newer:
			raise SystemExit(f"build: programs that ask for a macOS newer than {macos_floor.MACOS_DEPLOYMENT_TARGET}, "
				"which the package runs on:\n  " + "\n  ".join(newer[:12]))
		log(f"build: the toolchain's {len(results)} Mach-O files ask for macOS "
			f"{macos_floor.version_text(macos_floor.newest(results))} at the newest")

	if args.host == "windows":
		windows_after(args.target, work, toolchain, env, config_value(config, "CT_GCC_VERSION"))
	elif args.target == "sh2eb-elf":
		# The Windows toolchain's own is installed where it runs: package.py does it on Windows (its gcc is an .exe).
		t = time.monotonic()
		run(["cmake", f"-DSATURN_TOOLCHAIN={toolchain}", f"-DBUILD_DIR={work_root / 'nosys'}", "-P",
			HERE / "nosys/install.cmake"], env=env, cwd=ROOT)
		stage("nosys.specs", t)
	stage(f"{toolchain}, in all,", started)
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
