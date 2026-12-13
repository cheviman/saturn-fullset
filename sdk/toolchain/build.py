#!/usr/bin/env python3
"""
Name:         build.py
Description:  Builds one of janus-build-scripts' toolchains with the crosstool-ng submodule, the steps
              sdk/toolchain/README.md gives by hand, on Linux and on macOS (#19): crosstool-ng built in its
              submodule if it isn't, the configuration and the local patches copied into a folder of its own,
              ct-ng build, and for sh2eb-elf nosys.specs (install.cmake). On macOS the build and the install go
              to a case-sensitive disk image (crosstool-ng refuses any other file system) and the toolchain is
              copied out of it to the prefix asked for. CI (.github/workflows/sdk.yml) builds with it, and so
              will the packages of #657.
Version:      0.1.0
Created:      13-12-2026
Modified:     13-12-2026
Author:       Sebastian Toyos

    python3 sdk/toolchain/build.py <target>/<configuration> [--prefix DIR] [--work DIR]

    python3 sdk/toolchain/build.py sh2eb-elf/native-linux
    python3 sdk/toolchain/build.py sh2eb-elf/native-macos --prefix ~/.local/x-tools

The configuration is a file of janus-build-scripts/configs without .config. The toolchain lands in
<prefix>/<target> (crosstool-ng's CT_PREFIX; by default ~/.local/x-tools, where sdk/cmake/sh2eb-elf.cmake looks).
The work folder is build/toolchain/<target>-<configuration> under the repository's root, or --work. Each stage
prints how long it took. The Windows-hosted toolchains are Canadian builds on Linux with steps of their own after
ct-ng (README.md, "Windows"): this script doesn't do them.

macOS needs Homebrew's packages (README.md, "macOS"): the GNU tools go first on the PATH this script gives
crosstool-ng, from each package's gnubin folder, and binutils last, as crosstool-ng's own CI does, so that Apple's
ar and ranlib stay the ones that build the host's programs.
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS = ROOT / "sdk/toolchain/janus-build-scripts"
CTNG = SCRIPTS / "crosstool-ng"
MACOS = platform.system() == "Darwin"
# The disk image's size is a ceiling, not what it takes: a sparse image grows as it is written. The sh2eb-elf
# build with both multilibs left about 6 GB in .build on Linux (05-12-2026), and the install is 0.3 GB.
IMAGE_SIZE = "20g"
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


def stage(name, start):
	print(f"build.py: {name} took {time.monotonic() - start:.0f} s", flush=True)


def run(cmd, cwd, env):
	print("+ " + " ".join(str(c) for c in cmd), flush=True)
	subprocess.run([str(c) for c in cmd], cwd=cwd, env=env, check=True)


def brew_prefix(package=None):
	cmd = ["brew", "--prefix"] + ([package] if package else [])
	return Path(subprocess.run(cmd, capture_output=True, text=True, check=True).stdout.strip())


def environment():
	"""The environment crosstool-ng is built and run in: on macOS, the GNU tools first and binutils last."""
	env = dict(os.environ)
	if not MACOS:
		return env
	first = [brew_prefix(p) / "libexec/gnubin" for p in GNUBIN]
	first += [brew_prefix(p) / "bin" for p in KEG_BIN]
	missing = [str(p) for p in first if not p.is_dir()]
	if missing:
		sys.exit("build.py: missing Homebrew packages' folders (brew install " + " ".join(BREW) + "):\n  " +
			"\n  ".join(missing))
	brew = brew_prefix()
	env["PATH"] = os.pathsep.join([str(p) for p in first] + [str(brew / "bin"), env["PATH"],
		str(brew_prefix("binutils") / "bin")])
	# crosstool-ng's own configure links kconfig against ncurses and gettext's libintl, both keg-only.
	inc = " ".join(f"-I{brew_prefix(p)}/include" for p in ("ncurses", "gettext"))
	lib = " ".join(f"-L{brew_prefix(p)}/lib" for p in ("ncurses", "gettext"))
	env["CPPFLAGS"] = (env.get("CPPFLAGS", "") + " " + inc).strip()
	env["LDFLAGS"] = (env.get("LDFLAGS", "") + " " + lib).strip()
	return env


def build_ctng(env):
	"""crosstool-ng in its submodule (--enable-local), once: README.md's step 2."""
	if (CTNG / "ct-ng").is_file():
		return
	if not (CTNG / "bootstrap").is_file():
		sys.exit("build.py: the crosstool-ng submodule is empty: git submodule update --init "
			"sdk/toolchain/janus-build-scripts/crosstool-ng")
	start = time.monotonic()
	run(["./bootstrap"], CTNG, env)
	run(["./configure", "--enable-local"], CTNG, env)
	run(["make"], CTNG, env)
	stage("crosstool-ng", start)


def case_sensitive(folder):
	folder.mkdir(parents=True, exist_ok=True)
	probe = folder / "case-probe-A"
	probe.write_text("")
	try:
		return not (folder / "case-probe-a").exists()
	finally:
		probe.unlink()


def attach_image(folder):
	"""A case-sensitive sparse disk image mounted at folder (made the first time): crosstool-ng checks both its work
	folder and its prefix (crosstool-NG.sh, "is *not* case-sensitive!")."""
	image = folder.with_suffix(".sparseimage")
	if not image.exists():
		run(["hdiutil", "create", image, "-type", "SPARSE", "-size", IMAGE_SIZE, "-fs", "Case-sensitive APFS",
			"-volname", folder.name], ROOT, None)
	folder.mkdir(parents=True, exist_ok=True)
	if not os.path.ismount(folder):
		run(["hdiutil", "attach", image, "-mountpoint", folder, "-nobrowse"], ROOT, None)
	return image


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


def main():
	parser = argparse.ArgumentParser(description="Builds a janus-build-scripts toolchain (#19).")
	parser.add_argument("config", help="<target>/<configuration>, e.g. sh2eb-elf/native-linux")
	parser.add_argument("--prefix", type=Path, default=Path.home() / ".local/x-tools",
		help="the toolchain goes to PREFIX/<target> (default ~/.local/x-tools)")
	parser.add_argument("--work", type=Path, help="the work folder (default build/toolchain/<target>-<configuration>)")
	args = parser.parse_args()

	config = SCRIPTS / "configs" / (args.config + ".config")
	if not config.is_file():
		sys.exit(f"build.py: no configuration {config}")
	target = Path(args.config).parent.name
	name = args.config.replace("/", "-")
	work = (args.work or ROOT / "build/toolchain" / name).resolve()
	prefix = args.prefix.expanduser().resolve()
	start_all = time.monotonic()
	print(f"build.py: {args.config} for {target}, work {work}, toolchain {prefix / target}", flush=True)

	env = environment()
	build_ctng(env)

	image = None
	stage_prefix = prefix
	if MACOS and not case_sensitive(work.parent):
		volume = work.parent / (name + "-cs")
		image = attach_image(volume)
		work = volume / "work"
		stage_prefix = volume / "x-tools"
	work.mkdir(parents=True, exist_ok=True)
	shutil.copyfile(config, work / ".config")
	if (work / "patches").exists():
		shutil.rmtree(work / "patches")
	shutil.copytree(SCRIPTS / "patches", work / "patches")

	env["CT_PREFIX"] = str(stage_prefix)
	start = time.monotonic()
	try:
		run([CTNG / "ct-ng", "build"], work, env)
	finally:
		stage("ct-ng build", start)

	if stage_prefix != prefix:
		start = time.monotonic()
		clash = collisions(stage_prefix / target)
		if clash:
			sys.exit("build.py: names that differ only in case, which a case-insensitive file system can't hold:\n  " +
				"\n  ".join(clash))
		if (prefix / target).exists():
			shutil.rmtree(prefix / target)
		prefix.mkdir(parents=True, exist_ok=True)
		# ditto keeps the tree's symbolic and hard links, as crosstool-ng installed them.
		run(["ditto", stage_prefix / target, prefix / target], ROOT, None)
		stage("copy out of the case-sensitive image", start)
		run(["hdiutil", "detach", work.parent], ROOT, None)

	if target == "sh2eb-elf":
		start = time.monotonic()
		run(["cmake", f"-DSATURN_TOOLCHAIN={prefix / target}", f"-DBUILD_DIR={ROOT / 'build/toolchain/nosys'}",
			"-P", ROOT / "sdk/toolchain/nosys/install.cmake"], ROOT, env)
		stage("nosys.specs", start)
	stage("everything", start_all)
	return 0


if __name__ == "__main__":
	sys.exit(main())
