#!/usr/bin/env python3
"""
Name:         build.py
Description:  One toolchain built from janus-build-scripts (#19): crosstool-ng with this commit's configuration for a
              target and a host, and, for Windows, the steps after it that sdk/toolchain/README.md lists by hand (the
              LTO plugin with a 64-bit off_t, libwinpthread-1.dll beside the programs, the links copied as files).
Version:      0.1.0
Created:      12-12-2026
Modified:     12-12-2026
Author:       Sebastian Toyos

    python3 sdk/toolchain/build.py --target sh2eb-elf|m68k-elf --host linux|windows|macos --prefix <folder>
        [--work <folder>] [--tarballs <folder>] [--offline] [--build-toolchain <folder>] [--crosstool-ng <folder>]

Runs on Linux (hosts linux and windows: the Windows one is a Canadian build, sdk/toolchain/README.md) and on macOS
(host macos, on that Mac's own architecture; tools/package/lipo_merge.py makes the universal folder of two). The
toolchain's own build needs a POSIX shell and GNU make, as crosstool-ng and GCC's configure are shell scripts: that
is the one step of the SDK that does (sdk/toolchain/README.md); this script only runs it the same way everywhere.

The toolchain goes into <prefix>/<target>, or <prefix>/HOST-x86_64-w64-mingw32/<target> for Windows (the
configuration's CT_PREFIX_DIR, with CT_PREFIX set to <prefix>). The configuration is copied as it is: the package
checks that the toolchain's own copy of it (share/<target>-ct-ng.config.bz2) is this commit's file, so nothing here
edits it. That is also why --tarballs works through HOME: the configuration keeps the upstream tarballs in
${HOME}/src (CT_LOCAL_TARBALLS_DIR, and CT_SAVE_TARBALLS saves the ones it downloads there), so HOME is pointed at a
folder whose src is <tarballs>.

--crosstool-ng is a checkout of crosstool-ng at the submodule's commit, for a tree checked out on Windows and built
in WSL: git's core.autocrlf gives the submodule CRLF line ends (the repository's .gitattributes doesn't reach into a
submodule), and its ./bootstrap then stops on "bash\r" (12-12-2026).

--offline runs crosstool-ng in a network namespace of its own (unshare --net), so it can only build from the
tarballs already there: #659's check that the release's sources alone build the toolchain.
"""

import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
SCRIPTS = HERE / "janus-build-scripts"
CT_NG_SRC = SCRIPTS / "crosstool-ng"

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


def log(msg):
	print(msg, flush=True)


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


def case_sensitive(folder):
	"""crosstool-ng refuses a file system that does not tell a from A (macOS's default; libyaul-build-scripts#8)."""
	probe = folder / ".case-probe"
	probe.write_text("a")
	try:
		return not (folder / ".CASE-PROBE").exists()
	finally:
		probe.unlink()


def crosstool_ng(env, src):
	"""ct-ng built in its own folder (--enable-local), once."""
	ct_ng = src / "ct-ng"
	if ct_ng.is_file():
		return ct_ng
	if not (src / "bootstrap").is_file():
		raise SystemExit(f"build: {src} is empty: git submodule update --init sdk/toolchain/janus-build-scripts/crosstool-ng")
	with open(src / "bootstrap", "rb") as f:
		if b"\r\n" in f.readline():
			raise SystemExit(f"build: {src} has CRLF line ends (a Windows checkout): give --crosstool-ng a clone with LF")
	run(["./bootstrap"], env=env, cwd=src)
	run(["./configure", "--enable-local"], env=env, cwd=src)
	run(["make"], env=env, cwd=src)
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
	ap.add_argument("--prefix", required=True, type=Path)
	ap.add_argument("--work", type=Path, default=Path("build/toolchain"))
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
	prefix = args.prefix.resolve()
	work = (args.work.resolve() / args.host / args.target)
	work.mkdir(parents=True, exist_ok=True)
	if not case_sensitive(work):
		raise SystemExit(f"build: {work} is on a file system that does not tell upper from lower case, which "
			"crosstool-ng refuses: build on a case-sensitive volume (README, macOS)")
	env = dict(os.environ)
	env["CT_PREFIX"] = str(prefix)
	if args.tarballs:
		home = work / "home"
		home.mkdir(exist_ok=True)
		src = home / "src"
		args.tarballs.resolve().mkdir(parents=True, exist_ok=True)
		if src.is_symlink() or src.exists():
			src.unlink()
		src.symlink_to(args.tarballs.resolve(), target_is_directory=True)
		env["HOME"] = str(home)
	ct_ng = crosstool_ng(dict(os.environ), args.crosstool_ng.resolve())

	shutil.copy2(config, work / ".config")
	if (work / "patches").exists():
		shutil.rmtree(work / "patches")
	shutil.copytree(SCRIPTS / "patches", work / "patches")

	if args.host == "windows":
		linux = (args.build_toolchain or prefix / args.target).resolve()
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
	log(f"build: {args.target} for {args.host} from {config.relative_to(HERE.parents[1])} into {toolchain}")
	t = time.monotonic()
	run(cmd, env=env, cwd=work)
	log(f"build: crosstool-ng took {time.monotonic() - t:.0f} s")

	if args.host == "windows":
		windows_after(args.target, work, toolchain, env, config_value(config, "CT_GCC_VERSION"))
	log(f"build: {toolchain} in {time.monotonic() - started:.0f} s")
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
