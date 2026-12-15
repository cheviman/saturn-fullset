"""
Name:         stage_headers.py
Description:  The stage's include/ holds the headers the build-files.mk list and nothing else, also in a build folder
              that is configured again (#801). libjanus.cmake copies each INSTALL_HEADER_FILES entry into the stage at
              configure, and the install takes the stage's whole folder: a header taken out of a build-files.mk stayed
              in the stage, and an install of the reused folder held it (#783: mm/pagep.h).
              The check configures the sdk with a copy of sdk/janus, adds three entries to the copy's libjanus
              build-files.mk (a header of its own folder, one in a folder two levels down, and one in a folder that
              other headers share), configures the same folder again, takes the three out and configures it once more.
              The stage after that last configure must be the stage of the first (the same files, the same dates: the
              headers that stay aren't copied again, which would build every program that includes them), and an
              install of it must hold none of the three.
Version:      0.1.0
Created:      15-12-2026
Modified:     15-12-2026
Author:       Sebastian Toyos

    py sdk/tests/stage_headers.py reference [--sdk FOLDER] [--keep FOLDER]

The reference is a build of the sdk (its CMakeCache.txt: the toolchain, the host tools and the generator, which must be
Ninja). Nothing is compiled: the headers are staged by the configure, and the install needs only the VS Code
extension's package (janus_vsix) built. The expected stage is not a list of this check's own: it is the stage the same
folder had before the entries were added.
Control: --sdk a tree before #801 (07204196's sdk/, from git archive): the three headers stay in the stage after the
entries are gone, and an install holds them; it must fail.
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

# The entries added to libjanus's build-files.mk, as the file writes its own ("source folder:file:destination folder").
# janus.h is a header of that list's own: each entry copies it to another place, which is all a probe needs.
PROBES = {
	"stage_probe/janus.h": "./stage_probe/",
	"stage_probe/deep/janus.h": "./stage_probe/deep/",
	"janus/janus.h": "./janus/",
}
# After the first entry of the list, where the file puts its INSTALL_HEADER_FILES.
ANCHOR = "INSTALL_HEADER_FILES:= \\\n\t./:janus.h:./\n"
ENTRY = "\nINSTALL_HEADER_FILES+= \\\n\t./:janus.h:{destination}\n"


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
	parser = argparse.ArgumentParser(description="The stage holds the headers the build-files.mk list (#801).")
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
		original = build_files.read_bytes()
		text = original.decode("utf-8")
		if not check(text.count(ANCHOR) == 1, "libjanus's build-files.mk has the entry the probes go after"):
			return 1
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

		stage = build / "janus" / "include"
		# The stage of a folder no entry was ever added to: what it must be again once they are gone.
		if not configure("configures with the build-files.mk as it is", first):
			return 1
		clean_files, clean_folders = snapshot(stage)
		check(bool(clean_files) and not any(p in clean_files for p in PROBES),
			f"  the stage holds {len(clean_files)} headers and none of the probes")

		# The three entries, and the same folder configured again: the headers are staged and an install has them.
		added = text.replace(ANCHOR, ANCHOR + "".join(ENTRY.format(destination=d) for d in PROBES.values()))
		build_files.write_bytes(added.encode("utf-8"))
		if not configure("configures again with three entries added", [cmake, "-S", sdk, "-B", build]):
			return 1
		with_files, _ = snapshot(stage)
		check(all(p in with_files for p in PROBES), "  the three headers are in the stage")
		check(set(clean_files) <= set(with_files), "  and the headers it had are still there")

		def installed(name):
			prefix = base / name
			r = run([cmake, "--build", build, "--target", "janus_vsix"], env)
			if r.returncode:
				check(False, f"{name}: janus_vsix builds", buildlog.command_failure([cmake, "--build", build], r))
				return None
			cmd = [cmake, "--install", build, "--prefix", prefix]
			r = run(cmd, env)
			if not check(r.returncode == 0, f"{name}: cmake --install", buildlog.command_failure(cmd, r)):
				return None
			return snapshot(prefix / "sh2eb-elf" / "include")[0]

		# Without this the install below would hold none of them for any reason.
		with_install = installed("install-with")
		if with_install is not None:
			check(all(p in with_install for p in PROBES), "  the install holds the three headers")

		# They leave the list. Configure again, as a build does after build-files.mk changes.
		build_files.write_bytes(original)
		if not configure("configures again with the entries taken out", [cmake, "-S", sdk, "-B", build]):
			return 1
		gone_files, gone_folders = snapshot(stage)
		left = sorted(p for p in PROBES if p in gone_files)
		check(not left, "  the three headers are out of the stage", "  still in the stage: " + ", ".join(left))
		check("stage_probe" not in gone_folders and "stage_probe/deep" not in gone_folders,
			"  and so are the folders they were alone in", "  still there: "
			+ ", ".join(sorted(f for f in gone_folders if f.startswith("stage_probe"))))
		check("janus" in gone_folders, "  and the folder other headers share stays")
		check(set(gone_files) == set(clean_files) and gone_folders == clean_folders,
			"  the stage holds what it held before the entries were added",
			"  gone: " + ", ".join(sorted(set(clean_files) - set(gone_files)))
			+ "\n  extra: " + ", ".join(sorted(set(gone_files) - set(clean_files))))
		moved = sorted(p for p in clean_files if p in gone_files and clean_files[p] != gone_files[p])
		check(not moved, f"  no header that stays was copied again ({len(clean_files) - len(moved)} of {len(clean_files)} "
			"keep their date)", "  copied again: " + ", ".join(moved[:10]))

		after_install = installed("install-without")
		if after_install is not None:
			stray = sorted(p for p in PROBES if p in after_install)
			check(not stray, "  the install holds none of the three", "  installed: " + ", ".join(stray))
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	print(f"{'PASS' if not check.failed else 'FAIL'}: stage_headers, {check.failed} failed")
	return 1 if check.failed else 0


if __name__ == "__main__":
	sys.exit(main())
