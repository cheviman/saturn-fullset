"""
Name:         stage_headers.py
Description:  The stage holds the headers, linker scripts and specs files the build-files.mk list and no others,
              also in a build folder that is configured again (#801, #815), and an install before the build says what
              to build (#816). libjanus.cmake copies each INSTALL_HEADER_FILES, LDSCRIPTS and SPECS entry into the
              stage at configure, and the install takes the stage's whole folder: a header taken out of a
              build-files.mk stayed in the stage, and an install of the reused folder held it (#783: mm/pagep.h), as
              did a linker script or a specs file.
              The check configures the sdk with a copy of sdk/janus and installs it before anything is built, which
              must fail naming the build. It then adds entries to the copy's lists (three headers of libjanus's, one
              in its own folder, one two folders down, one in a folder other headers share; a linker script and a specs
              file of libjanus's; a specs file and a linker script of libsgl's), configures the same folder again,
              takes them out and configures it once more. The stage after that last configure must be the stage of the
              first (the same files, the same dates: the files that stay aren't copied again, which would build every
              program that reads them), with the archives and objects in lib/ untouched, and an install of it must
              hold none of the entries.
              An install of a configuration that wasn't built must fail too (#829): after janus_vsix alone, and with
              several configurations for one that wasn't built or a mistyped name.
Version:      0.3.0
Created:      15-12-2026
Modified:     16-12-2026 (0.3.0: an install of a configuration that wasn't built fails, #829),
              15-12-2026 (0.2.0: the stage's linker scripts and specs files, #815; the install before the build, #816)
Author:       Sebastian Toyos

    py sdk/tests/stage_headers.py reference [--sdk FOLDER] [--keep FOLDER]

The reference is a build of the sdk (its CMakeCache.txt: the toolchain, the host tools and the generator, which must be
Ninja). Nothing is compiled: the files are staged by the configure, and the install needs only the VS Code
extension's package (janus_vsix) built and a stand-in for the start object it looks for. The expected stage is not a
list of this check's own: it is the stage the same folder had before the entries were added.
Controls, each of which must fail: --sdk dfdfeefc's sdk/ (from git archive), where the linker scripts and specs files
stay in the stage and in the install, and the install before the build stops at CMake's own message; --sdk
cbd0d756's sdk/, where the installs of what wasn't built exit 0 without the libraries.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
from sci_out import read_cache

# The header entries added to libjanus's build-files.mk, as the file writes its own ("source folder:file:destination
# folder"). janus.h is a header of that list's own: each entry copies it to another place, which is all a probe needs.
PROBES = {
	"include/stage_probe/janus.h": "./stage_probe/",
	"include/stage_probe/deep/janus.h": "./stage_probe/deep/",
	"include/janus/janus.h": "./janus/",
}
# The linker scripts and specs files (#815), where the stage puts them: libjanus's LDSCRIPTS under lib/ldscripts/, and
# libjanus's and libsgl's SPECS under lib/, libsgl's naming a linker script too (sgl.x). Each is a copy of a file of
# the same folder of Janus's tree, under the probe's name: (folder, file copied).
LIB_PROBES = {
	"lib/ldscripts/stage_probe.x": ("libjanus/common/ldscripts", "janus.x"),
	"lib/stage_probe.specs": ("libjanus/common/specs", "ip.specs"),
	"lib/stage_probe_sgl.specs": ("libsgl/specs", "sgl-main.specs"),
	"lib/stage_probe_sgl.x": ("libsgl/ldscripts", "sgl.x"),
}
# After the first entry of the list, where the file puts its INSTALL_HEADER_FILES.
ANCHOR = "INSTALL_HEADER_FILES:= \\\n\t./:janus.h:./\n"
ENTRY = "\nINSTALL_HEADER_FILES+= \\\n\t./:janus.h:{destination}\n"
# The LDSCRIPTS and SPECS entries of the two lists, appended at the end of each build-files.mk.
LIB_ENTRIES = {
	"libjanus": "\nLDSCRIPTS+= \\\n\tcommon/ldscripts/stage_probe.x\n\nSPECS+= \\\n\tcommon/specs/stage_probe.specs\n",
	"libsgl": "\nSPECS+= \\\n\tspecs/stage_probe_sgl.specs \\\n\tldscripts/stage_probe_sgl.x\n",
}
# Stand-ins for what the build makes in the stage's lib/: the last configure must not touch them.
BUILT = {"stage_probe_built.a": b"built archive\n", "stage_probe_built.o": b"built object\n"}
# What the install looks for in the stage's library folder to tell a configuration was built (#829). The check writes
# a stand-in, as it compiles nothing.
START_OBJECT = "janus-crt0.o"


class Check:
	def __init__(self):
		self.failed = 0

	def __call__(self, good, what, detail=""):
		print(f"{'ok  ' if good else 'FAIL'} {what}")
		if not good:
			self.failed += 1
			if detail:
				print(detail)
		return good


def run(cmd, env):
	return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, env=env)


def snapshot(folder):
	"""Every file under a folder with its date, and its folders: what the stage or an install holds."""
	files = {}
	folders = set()
	for path in sorted(folder.rglob("*")):
		rel = path.relative_to(folder).as_posix()
		if path.is_dir():
			folders.add(rel)
		else:
			files[rel] = path.stat().st_mtime_ns
	return files, folders


def main():
	parser = argparse.ArgumentParser(description="The stage holds what the build-files.mk list (#801, #815).")
	parser.add_argument("reference", help="a build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="FOLDER", help="the sdk to test in place of the reference's (the control)")
	parser.add_argument("--keep", metavar="FOLDER", help="work in this folder and keep it")
	args = parser.parse_args()

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_MAKE_PROGRAM", "SATURN_HOST_TOOLS"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(args.sdk).resolve() if args.sdk else Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	print(f"sdk: {sdk}")

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-stage_headers-"))
	check = Check()
	env = dict(os.environ)
	try:
		shutil.rmtree(base, ignore_errors=True)
		base.mkdir(parents=True)
		# Janus's tree is copied: the entries are added to its build-files.mk and taken out again, and the repository's
		# own is never written.
		janus = base / "janus"
		shutil.copytree(sdk / "janus", janus)
		build_files = janus / "libjanus" / "build-files.mk"
		sgl_build_files = janus / "libsgl" / "build-files.mk"
		original = build_files.read_bytes()
		sgl_original = sgl_build_files.read_bytes()
		text = original.decode("utf-8")
		if not check(text.count(ANCHOR) == 1, "libjanus's build-files.mk has the entry the probes go after"):
			return 1
		for staged, (folder, source) in LIB_PROBES.items():
			if not check((janus / folder / source).is_file(), f"{folder} has {source} to copy"):
				return 1
			shutil.copyfile(janus / folder / source, janus / folder / Path(staged).name)
		build = base / "build"
		options = [f"-DCMAKE_MAKE_PROGRAM={entries['CMAKE_MAKE_PROGRAM']}", f"-DLIBJANUS_DIR={janus.as_posix()}",
			f"-DSATURN_HOST_TOOLS={Path(entries['SATURN_HOST_TOOLS']).as_posix()}", "-DCMAKE_BUILD_TYPE=Release",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for entry in ("SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(entry):
				options.append(f"-D{entry}={entries[entry]}")
		first = [cmake, "-S", sdk, "-B", build, "-G", "Ninja", "--toolchain", entries["CMAKE_TOOLCHAIN_FILE"]] + options

		def configure(what, cmd):
			r = run(cmd, env)
			return check(r.returncode == 0, what, buildlog.command_failure(cmd, r))

		stage = build / "janus"
		# The stage of a folder no entry was ever added to: what it must be again once they are gone.
		if not configure("configures with the build-files.mk as it is", first):
			return 1
		clean_files, clean_folders = snapshot(stage)
		check(bool(clean_files) and not any(p in clean_files for p in [*PROBES, *LIB_PROBES]),
			f"  the stage holds {len(clean_files)} files and none of the probes")

		# #816: nothing was built yet, so the install must fail, say what to run and install nothing.
		prefix = base / "install-unbuilt"
		cmd = [cmake, "--install", build, "--prefix", prefix]
		r = run(cmd, env)
		check(r.returncode != 0, "  cmake --install of an unbuilt build fails", buildlog.command_failure(cmd, r))
		check("cmake --build" in r.stdout + r.stderr, "  and its output names the build step", r.stdout + r.stderr)
		check(not (prefix / "sh2eb-elf").exists(), "  and it installs nothing")

		# #829: the same with janus.vsix built and no library: it exited 0 and installed everything but the libraries.
		cmd = [cmake, "--build", build, "--target", "janus_vsix"]
		r = run(cmd, env)
		check(r.returncode == 0, "  janus_vsix builds", buildlog.command_failure(cmd, r))
		prefix_vsix = base / "install-vsix"
		cmd = [cmake, "--install", build, "--prefix", prefix_vsix]
		r = run(cmd, env)
		check(r.returncode != 0, "  cmake --install after janus_vsix alone fails (#829)", buildlog.command_failure(cmd, r))
		check("cmake --build" in r.stdout + r.stderr, "  and its output names the build step", r.stdout + r.stderr)
		check(not (prefix_vsix / "sh2eb-elf").exists(), "  and it installs nothing")

		# The three header entries and the four lib entries, and the same folder configured again: the files are staged
		# and an install has them.
		added = text.replace(ANCHOR, ANCHOR + "".join(ENTRY.format(destination=d) for d in PROBES.values()))
		build_files.write_bytes(added.encode("utf-8") + LIB_ENTRIES["libjanus"].encode("utf-8"))
		sgl_build_files.write_bytes(sgl_original + LIB_ENTRIES["libsgl"].encode("utf-8"))
		if not configure("configures again with the entries added", [cmake, "-S", sdk, "-B", build]):
			return 1
		with_files, _ = snapshot(stage)
		check(all(p in with_files for p in PROBES), "  the three headers are in the stage")
		check(all(p in with_files for p in LIB_PROBES), "  and the four linker scripts and specs files are in the stage")
		check(set(clean_files) <= set(with_files), "  and the files the stage had are still there")

		def installed(name):
			prefix = base / name
			r = run([cmake, "--build", build, "--target", "janus_vsix"], env)
			if r.returncode:
				check(False, f"{name}: janus_vsix builds", buildlog.command_failure([cmake, "--build", build], r))
				return None
			# The install asks for the libraries (#829).
			start_obj = stage / "lib" / START_OBJECT
			start_obj.parent.mkdir(parents=True, exist_ok=True)
			start_obj.write_bytes(b"stand-in start object\n")
			cmd = [cmake, "--install", build, "--prefix", prefix]
			r = run(cmd, env)
			start_obj.unlink(missing_ok=True)
			if not check(r.returncode == 0, f"{name}: cmake --install", buildlog.command_failure(cmd, r)):
				return None
			return snapshot(prefix / "sh2eb-elf")[0]

		# Without this the install below would hold none of them for any reason.
		with_install = installed("install-with")
		if with_install is not None:
			check(all(p in with_install for p in PROBES), "  the install holds the three headers")
			check(all(p in with_install for p in LIB_PROBES), "  and the four linker scripts and specs files")

		# They leave the list. Configure again, as a build does after build-files.mk changes.
		build_files.write_bytes(original)
		sgl_build_files.write_bytes(sgl_original)
		# Files the build makes in the stage's lib/: the configure below must not touch them.
		lib = stage / "lib"
		lib.mkdir(parents=True, exist_ok=True)
		for name, data in BUILT.items():
			(lib / name).write_bytes(data)
		if not configure("configures again with the entries taken out", [cmake, "-S", sdk, "-B", build]):
			return 1
		changed = [name for name, data in BUILT.items() if not (lib / name).is_file() or (lib / name).read_bytes() != data]
		check(not changed, "  the archive and the object in lib/ are untouched", "  changed: " + ", ".join(changed))
		for name in BUILT:
			(lib / name).unlink(missing_ok=True)
		gone_files, gone_folders = snapshot(stage)
		left = sorted(p for p in PROBES if p in gone_files)
		check(not left, "  the three headers are out of the stage", "  still in the stage: " + ", ".join(left))
		left = sorted(p for p in LIB_PROBES if p in gone_files)
		check(not left, "  and the four linker scripts and specs files are out of the stage",
			"  still in the stage: " + ", ".join(left))
		check("include/stage_probe" not in gone_folders and "include/stage_probe/deep" not in gone_folders,
			"  and so are the folders the headers were alone in", "  still there: "
			+ ", ".join(sorted(f for f in gone_folders if f.startswith("include/stage_probe"))))
		check("include/janus" in gone_folders, "  and the folder the headers share stays")
		check(set(gone_files) == set(clean_files) and gone_folders == clean_folders,
			"  the stage holds what it held before the entries were added",
			"  gone: " + ", ".join(sorted(set(clean_files) - set(gone_files)))
			+ "\n  extra: " + ", ".join(sorted(set(gone_files) - set(clean_files))))
		moved = sorted(p for p in clean_files if p in gone_files and clean_files[p] != gone_files[p])
		check(not moved, f"  no file that stays was copied again ({len(clean_files) - len(moved)} of {len(clean_files)} "
			"keep their date)", "  copied again: " + ", ".join(moved[:10]))

		after_install = installed("install-without")
		if after_install is not None:
			stray = sorted(p for p in PROBES if p in after_install)
			check(not stray, "  the install holds none of the three", "  installed: " + ", ".join(stray))
			stray = sorted(p for p in LIB_PROBES if p in after_install)
			check(not stray, "  and none of the four linker scripts and specs files", "  installed: " + ", ".join(stray))

		# #829: several configurations. Release is the one "built" (janus.vsix and the stand-in); Debug is not, and
		# Realease is a mistyped name, which matches no per-configuration rule of the install.
		build_multi = base / "build-multi"
		multi_cmd = [cmake, "-S", sdk, "-B", build_multi, "-G", "Ninja Multi-Config", "--toolchain",
			entries["CMAKE_TOOLCHAIN_FILE"]] + [o for o in options if not o.startswith("-DCMAKE_BUILD_TYPE=")]
		if not configure("configures with Ninja Multi-Config", multi_cmd):
			return 1
		cmd = [cmake, "--build", build_multi, "--target", "janus_vsix", "--config", "Release"]
		r = run(cmd, env)
		check(r.returncode == 0, "  janus_vsix builds for Release", buildlog.command_failure(cmd, r))
		multi_start = build_multi / "janus" / "lib" / "Release" / START_OBJECT
		multi_start.parent.mkdir(parents=True, exist_ok=True)
		multi_start.write_bytes(b"stand-in start object\n")
		# a. --config Release succeeds.
		prefix_release = base / "install-multi-release"
		cmd = [cmake, "--install", build_multi, "--prefix", prefix_release, "--config", "Release"]
		r = run(cmd, env)
		check(r.returncode == 0, "  cmake --install --config Release succeeds (#829)", buildlog.command_failure(cmd, r))
		# b. --config Debug, which wasn't built, fails, names the build step and installs nothing.
		prefix_debug = base / "install-multi-debug"
		cmd = [cmake, "--install", build_multi, "--prefix", prefix_debug, "--config", "Debug"]
		r = run(cmd, env)
		check(r.returncode != 0, "  cmake --install --config Debug fails (#829)", buildlog.command_failure(cmd, r))
		check("cmake --build" in r.stdout + r.stderr, "  and its output names the build step for Debug", r.stdout + r.stderr)
		check(not (prefix_debug / "sh2eb-elf").exists(), "  and it installs nothing for Debug")
		# c. --config Realease, a mistyped name, fails and installs nothing.
		prefix_realease = base / "install-multi-realease"
		cmd = [cmake, "--install", build_multi, "--prefix", prefix_realease, "--config", "Realease"]
		r = run(cmd, env)
		check(r.returncode != 0, "  cmake --install --config Realease fails (#829)", buildlog.command_failure(cmd, r))
		check("cmake --build" in r.stdout + r.stderr, "  and its output names the build step for Realease", r.stdout + r.stderr)
		check(not (prefix_realease / "sh2eb-elf").exists(), "  and it installs nothing for Realease")
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	print(f"{'PASS' if not check.failed else 'FAIL'}: stage_headers, {check.failed} failed")
	return 1 if check.failed else 0


if __name__ == "__main__":
	sys.exit(main())
