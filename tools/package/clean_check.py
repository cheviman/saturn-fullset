#!/usr/bin/env python3
"""
Name:         clean_check.py
Description:  The package's own check (#657, #19): unpacks it, checks every file against its manifest, and runs
              sdk/tests/janus_check.py (janus new, the build, janus check with the packaged headless, #658) with
              nothing of this machine's in reach but a BIOS: the CMake and Ninja are the package's (#20); then runs that disc in the packaged
              chevoz with no window, which must give the headless's frame hashes (#739); then builds the SDK 0.1's
              two demos from the package alone, each A.BIN the repository's build's byte for byte (#664, #666).
Version:      0.5.0
Created:      12-12-2026
Modified:     21-12-2026 (0.5.0: the package's own CMake and Ninja, and --2d's project, #20), 19-12-2026 (0.4.0: the two demos built from the package, their A.BIN the tree's, #664 #666),
              17-12-2026 (0.3.0: the new project's agent skill, also with --no-bios, #52), 13-12-2026 (0.2.0: chevoz, the window, run on the same disc, #739), 12-12-2026
Author:       Sebastian Toyos

    py tools/package/clean_check.py <package archive> --bios-dir <folder> [--bios us|eur|jp]
        [--cmake <cmake>] [--keep <folder>] [--control] [--tree-build <sdk build>]
    py tools/package/clean_check.py <package archive> --no-bios [...]

--no-bios is CI's: a runner has no BIOS (it is Sega's, and no file of it goes in a repository or a runner), so there
the check stops before janus check: the manifest, janus new, the configure and the build to a disc, in the same clean
session. Its output says janus check was not run.

What a clean machine is, as close as one machine can make it: the test runs with a home folder of its own (so
~/.local/x-tools and anything installed in the user's folders is not found), no SATURN_* or JANUS_* variable, and a
PATH that holds only the package's bin/, as getting started (#474) puts it, and the operating system's own folders. A
system folder can have a cmake or a ninja of its own (/usr/bin): each build's CMakeCache.txt must name the package's
two (own_tools). --cmake is for --tree-build's build alone, this tree's. On Windows that leaves out MSYS2, MinGW and devkitPro, whose
DLLs (libwinpthread-1.dll first) would hide one the package forgot. The emulator.ini it writes names the BIOS only:
the headless is the package's bin/chevoz_headless, found by janus beside itself.

It is not a clean machine: the system folders are this one's (a DLL a clean Windows lacks can still be found in
System32), and it is no other version of the operating system. CI's runners are the clean machines (#657).

chevoz, the emulator with a window, can't open one in a check, but its --frame-hashes run is the same core with no
window (emu/src/app/main.cpp): the disc janus_check.py built, for WINDOW_FRAMES frames, must give the same line a frame
as the packaged headless's --frame-hashes. That proves the program starts on a clean session and runs the machine the
headless runs; the window itself (SDL3 and the GPU) is seen only by someone who opens it (janus run --window).

The demos (DEMOS, #664 and #666) are built as a programmer outside the repository would: each sample's folder copied
out of the checkout into the check's folder, beside the presets files janus new writes, and configured and built in
the same clean session. --tree-build names a configured build of this tree's sdk/ (CI gives package.py's, with the
samples off): the samples are turned on there, the demos' discs built, and each A.BIN the package built must be that
build's byte for byte. A.BIN is the same on every host; the .iso is not (its ISO 9660 dates are the build's time).
Without --tree-build the hashes are printed and not compared, and the output says so. The comparison's control was
run once by hand (19-12-2026, Windows, on a package made by package.py's steps): one byte of ember_tide's main.c
changed in its copy ("GAME OVER" to "GAME 0VER") and not in the tree, and the check failed on ember_tide's A.BIN
while demo3d's stayed the tree's.

--control checks the check: the same unpacked package with one byte of a file changed must fail the manifest's
check, with bin/chevoz_headless taken away must fail janus check, with bin/ninja taken away must fail the build, and with bin/chevoz taken away must fail the
window's run. The exit is 0 only when the package passes and every control fails.
"""

import argparse
import hashlib
import json
import os
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
import time
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
JANUS_CHECK = REPO / "sdk/tests/janus_check.py"
sys.path.insert(0, str(REPO / "sdk/tests"))
import skill_check  # noqa: E402  (the agent skill a new project must hold, #52)
HEADLESS = "chevoz_headless"
WINDOW = "chevoz"
# The frames the window's run lasts: the template's check/expected.json's, by which its program has drawn its frame
# (it leaves the BIOS at frame 680, sdk/template/CMakeLists.txt.in, #658), so the hashes cover the program too.
WINDOW_FRAMES = 1200
# The SDK 0.1's two demos (#664, #666), each a folder of sdk/samples and a disc of that name. The package doesn't ship
# the samples (package.py builds Janus with SATURN_BUILD_SAMPLES=OFF): they are built from the checkout's folders.
DEMOS = ("ember_tide", "demo3d")
# The BIOS files [bios] default names in a dir, as janus finds them (tools/janus/janus.c, check_bios_names).
BIOS_FILES = {"us": "Bios Saturn 1.01a (U) [!].bin", "eur": "Sega Saturn BIOS (EUR).bin", "jp": "Bios Saturn 1.00 (J) [!].bin"}

# The operating system's own folders a program may need on PATH: Windows' (its DLLs and cmd), and the POSIX ones
# (where a distribution puts its own cmake and ninja: own_tools says which ones a build used).
WINDOWS_PATH = ("System32", "", "System32/Wbem")
POSIX_PATH = ("/usr/local/bin", "/usr/bin", "/bin")

# The variables a clean session still has: the system's (Windows can't start a program without SystemRoot), the
# temporary folder's, and the locale's; everything else, SATURN_TOOLCHAIN and JANUS_EMULATOR_INI first, is left out.
KEEP_ENV_WINDOWS = ("SystemRoot", "SystemDrive", "windir", "COMSPEC", "PATHEXT", "NUMBER_OF_PROCESSORS",
	"PROCESSOR_ARCHITECTURE", "OS")
KEEP_ENV_POSIX = ("LANG", "LC_ALL", "TERM")


def log(msg):
	print(msg, flush=True)


def sha256(path):
	h = hashlib.sha256()
	with open(path, "rb") as f:
		for block in iter(lambda: f.read(1 << 20), b""):
			h.update(block)
	return h.hexdigest()


def unpack(archive, into):
	"""The archive into <into>; returns the package's folder (the archive's one top folder)."""
	name = archive.name
	if name.endswith(".zip"):
		with zipfile.ZipFile(archive) as z:
			z.extractall(into)
			if os.name != "nt":
				# zipfile drops the mode bits: put back the ones package.py wrote.
				for info in z.infolist():
					mode = (info.external_attr >> 16) & 0o777
					if mode:
						os.chmod(into / info.filename, mode)
	else:
		with tarfile.open(archive) as t:
			t.extractall(into, filter="tar" if hasattr(tarfile, "tar_filter") else None)
	tops = [p for p in into.iterdir()]
	if len(tops) != 1 or not tops[0].is_dir():
		raise SystemExit(f"clean_check: {archive} does not unpack into one folder")
	return tops[0]


def verify_manifest(root):
	"""The errors of the unpacked package against its MANIFEST.json: [] when every file it lists is there with its
	size and SHA-256 and nothing else is."""
	manifest = json.loads((root / "MANIFEST.json").read_text(encoding="utf-8"))
	listed = {f["path"]: f for f in manifest["files"]}
	errors = []
	present = set()
	for folder, dirs, names in os.walk(root):
		for n in names:
			rel = (Path(folder) / n).relative_to(root).as_posix()
			if rel != "MANIFEST.json":
				present.add(rel)
	for rel in sorted(present - set(listed)):
		errors.append(f"{rel} is not in the manifest")
	for rel, f in sorted(listed.items()):
		p = root / rel
		if rel not in present:
			errors.append(f"{rel} is missing")
		elif p.stat().st_size != f["size"] or sha256(p) != f["sha256"]:
			errors.append(f"{rel} is not the file the manifest says")
		elif os.name != "nt" and f.get("executable") and not os.access(p, os.X_OK):
			errors.append(f"{rel} lost its execute bit")
	return manifest, errors


def clean_env(home, root):
	env = {}
	keep = KEEP_ENV_WINDOWS if os.name == "nt" else KEEP_ENV_POSIX
	for k in keep:
		if k in os.environ:
			env[k] = os.environ[k]
	if os.name == "nt":
		windows = os.environ.get("SystemRoot", r"C:\Windows")
		system = [str(Path(windows) / p) if p else windows for p in WINDOWS_PATH]
		env["USERPROFILE"] = str(home)
		env["HOMEDRIVE"], env["HOMEPATH"] = home.drive, str(home)[len(home.drive):]
		env["APPDATA"] = str(home / "AppData/Roaming")
		env["LOCALAPPDATA"] = str(home / "AppData/Local")
	else:
		system = list(POSIX_PATH)
	env["HOME"] = str(home)
	env["TEMP"] = env["TMP"] = env["TMPDIR"] = str(home / "tmp")
	(home / "tmp").mkdir(parents=True, exist_ok=True)
	env["PATH"] = os.pathsep.join([str(root / "bin")] + system)
	env["CMAKE"] = str(root / "bin" / ("cmake.exe" if os.name == "nt" else "cmake"))
	return env


def own_tools(root, build):
	"""What is wrong with the CMake and the Ninja a build folder was made with: [] when both are the package's."""
	cache = build / "CMakeCache.txt"
	if not cache.is_file():
		return [f"no {cache}"]
	values = dict(line.split("=", 1) for line in cache.read_text(encoding="utf-8", errors="replace").splitlines()
		if "=" in line and not line.startswith(("#", "//")))
	errors = []
	for key in ("CMAKE_COMMAND:INTERNAL", "CMAKE_MAKE_PROGRAM:FILEPATH"):
		used = values.get(key)
		if not used or Path(used).resolve().parent != (root / "bin").resolve():
			errors.append(f"{build} was made with {key.split(':')[0]} {used}, not the package's (#20)")
	return errors


def run_janus_check(root, ini, env, keep=None):
	cmd = [sys.executable, "-u", str(JANUS_CHECK), str(root), str(ini)]
	if keep:
		cmd += ["--keep", str(keep)]
	start = time.monotonic()
	r = subprocess.run(cmd, env=env, capture_output=True, text=True)
	return r, time.monotonic() - start


def window_run(root, bios, cue, env, out):
	"""The disc in the packaged chevoz with no window and in the packaged headless, each with --frame-hashes:
	None when every frame's line is the same, or what went wrong."""
	exe = ".exe" if os.name == "nt" else ""
	runs = {"chevoz": [str(root / "bin" / f"{WINDOW}{exe}"), "--bios", str(bios), "--frames", str(WINDOW_FRAMES),
			"--disc", str(cue), "--frame-hashes", str(out / "chevoz.txt")],
		"headless": [str(root / "bin" / f"{HEADLESS}{exe}"), str(cue), str(WINDOW_FRAMES), str(bios),
			"--frame-hashes", str(out / "headless.txt")]}
	lines = {}
	for name, cmd in runs.items():
		start = time.monotonic()
		try:
			r = subprocess.run(cmd, env=env, capture_output=True, text=True)
		except OSError as e:
			return f"{name} did not start: {e}"
		if r.returncode != 0:
			return f"{name} ended with {r.returncode}: {(r.stderr or r.stdout)[-800:]}"
		lines[name] = (out / f"{name}.txt").read_text(encoding="utf-8").splitlines()
		log(f"clean_check: {name} --frame-hashes, {len(lines[name])} frames in {time.monotonic() - start:.1f} s")
	if len(lines["chevoz"]) != WINDOW_FRAMES:
		return f"chevoz wrote {len(lines['chevoz'])} frame hashes, not {WINDOW_FRAMES}"
	for a, b in zip(lines["chevoz"], lines["headless"]):
		if a != b:
			return f"the first frame that differs: chevoz '{a}', headless '{b}'"
	if len(lines["chevoz"]) != len(lines["headless"]):
		return f"chevoz wrote {len(lines['chevoz'])} frames, the headless {len(lines['headless'])}"
	return None


def main(argv):
	ap = argparse.ArgumentParser(description="The package passes janus new + build + janus check on a clean session.")
	ap.add_argument("archive", type=Path)
	ap.add_argument("--bios-dir", type=Path, default=None)
	ap.add_argument("--no-bios", action="store_true", help="no janus check: the manifest, janus new and the build")
	ap.add_argument("--bios", default="us", choices=sorted(BIOS_FILES))
	ap.add_argument("--cmake", default=os.environ.get("CMAKE") or shutil.which("cmake"),
		help="the cmake --tree-build's build runs with")
	ap.add_argument("--keep", type=Path, default=None, help="unpack and build here, and leave it")
	ap.add_argument("--control", action="store_true")
	ap.add_argument("--tree-build", type=Path, default=None,
		help="a configured build of this tree's sdk/ (CI: package.py's work/sdk), whose demos' A.BIN are the reference")
	args = ap.parse_args(argv)
	if bool(args.bios_dir) == args.no_bios:
		raise SystemExit("clean_check: give --bios-dir, or --no-bios")
	if args.tree_build and not args.cmake:
		raise SystemExit("clean_check: --tree-build needs a cmake: give --cmake")

	base = args.keep.resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-clean-"))
	if args.keep and base.exists() and any(base.iterdir()):
		raise SystemExit(f"clean_check: {base} is not empty: --keep takes a new folder (a run unpacks and builds there)")
	base.mkdir(parents=True, exist_ok=True)
	failures = []
	try:
		start = time.monotonic()
		root = unpack(args.archive.resolve(), base / "unpacked")
		log(f"clean_check: unpacked {args.archive.name} in {time.monotonic() - start:.1f} s")
		manifest, errors = verify_manifest(root)
		if errors:
			failures += [f"manifest: {e}" for e in errors[:20]]
		else:
			log(f"clean_check: the {len(manifest['files'])} files are the manifest's, size and SHA-256")

		home = base / "home"
		home.mkdir()
		env = clean_env(home, root)
		if args.no_bios:
			failures += build_only(root, base, env)
			failures += build_only(root, base, env, "newgame2d", ["--2d"])
			failures += demos(args, root, base, env)
			args.control = False
			return finish(failures, base, args.keep, "janus check not run: no BIOS (--no-bios)")
		ini = base / "emulator.ini"
		ini.write_text(f"[bios]\ndefault = {args.bios}\ndir = {args.bios_dir.resolve().as_posix()}\n",
			encoding="utf-8", newline="\n")
		r, took = run_janus_check(root, ini, env, base / "project")
		log(r.stdout.rstrip())
		if r.returncode != 0:
			failures.append(f"janus_check.py ended with {r.returncode}\n{r.stderr}")
		else:
			log(f"clean_check: janus_check.py passed in {took:.1f} s")
			failures += own_tools(root, base / "project/newgame/build/saturn")
			bios = args.bios_dir.resolve() / BIOS_FILES[args.bios]
			cue = base / "project/newgame/build/saturn/newgame.cue"
			hashes = base / "hashes"
			hashes.mkdir()
			problem = window_run(root, bios, cue, env, hashes)
			if problem:
				failures.append(f"chevoz: {problem}")
			else:
				log(f"clean_check: chevoz gives the headless's {WINDOW_FRAMES} frame hashes")
		failures += demos(args, root, base, env)

		if args.control and not failures:
			# The manifest's check must see one changed byte.
			victim = root / "share/janus/template/main.c"
			saved = victim.read_bytes()
			victim.write_bytes(saved[:-1] + bytes([saved[-1] ^ 1]))
			_, errors = verify_manifest(root)
			victim.write_bytes(saved)
			if errors:
				log(f"clean_check: control (one byte of main.c changed): fails as it must: {errors[0]}")
			else:
				failures.append("control: the manifest's check passed a changed file")
			# janus check must need the packaged headless: without it, it fails.
			exe = ".exe" if os.name == "nt" else ""
			headless = root / "bin" / f"{HEADLESS}{exe}"
			hidden = base / f"{HEADLESS}{exe}.hidden"
			headless.rename(hidden)
			try:
				r, _ = run_janus_check(root, ini, env)
			finally:
				hidden.rename(headless)
			if r.returncode != 0:
				first = next((line for line in r.stdout.splitlines() if "FAIL" in line or "headless" in line), "")
				log(f"clean_check: control (no bin/{HEADLESS}{exe}): fails as it must: {first}")
			else:
				failures.append(f"control: janus check passed without the packaged headless")
			# The build must need the package's Ninja (#20): without it there is none, or a system's that own_tools names.
			ninja = root / "bin" / f"ninja{exe}"
			hidden = base / f"ninja{exe}.hidden"
			ninja.rename(hidden)
			try:
				problem = build_only(root, base, env, "noninja")
			finally:
				hidden.rename(ninja)
			if problem:
				log(f"clean_check: control (no bin/ninja{exe}): fails as it must: {problem[0].splitlines()[0][:120]}")
			else:
				failures.append("control: a project was built without the packaged Ninja")
			# The window's run must need the packaged chevoz.
			window = root / "bin" / f"{WINDOW}{exe}"
			hidden = base / f"{WINDOW}{exe}.hidden"
			window.rename(hidden)
			again = base / "hashes-control"
			again.mkdir()
			try:
				problem = window_run(root, bios, cue, env, again)
			finally:
				hidden.rename(window)
			if problem:
				log(f"clean_check: control (no bin/{WINDOW}{exe}): fails as it must: {problem[:120]}")
			else:
				failures.append("control: the window's run passed without the packaged chevoz")
	finally:
		if not args.keep:
			shutil.rmtree(base, ignore_errors=True)
	return finish(failures, base, True, "")


def build_only(root, base, env, name="newgame", options=()):
	"""janus_check.py's first three steps, as it runs them: janus new, the configure, the build; the disc must be
	there."""
	exe = ".exe" if os.name == "nt" else ""
	project = base / "project" / name
	project.parent.mkdir(parents=True, exist_ok=True)
	steps = (([str(root / "bin" / f"janus{exe}"), "new", str(project), *options], project.parent),
		([env["CMAKE"], "--preset", "saturn"], project), ([env["CMAKE"], "--build", "--preset", "saturn"], project))
	start = time.monotonic()
	for cmd, cwd in steps:
		r = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True)
		if r.returncode:
			return [f"{' '.join(cmd)} ended with {r.returncode}\n{r.stdout[-3000:]}{r.stderr[-3000:]}"]
	cue = project / f"build/saturn/{name}.cue"
	if not cue.is_file():
		return [f"no {cue} after the build"]
	errors = own_tools(root, project / "build/saturn")
	if errors:
		return errors
	errors = skill_check.project_errors(project)
	if errors:
		return [f"the project's agent skill (#52): {'; '.join(errors[:5])}"]
	log(f"clean_check: janus new{' --2d' if options else ''}, configure and build to {cue.name} in "
		f"{time.monotonic() - start:.1f} s")
	return []


def step(cmd, cwd, env):
	"""One command of a build: None when it passes, else what failed, with the end of its output."""
	r = subprocess.run([str(c) for c in cmd], cwd=cwd, env=env, capture_output=True, text=True)
	if r.returncode:
		return f"{' '.join(str(c) for c in cmd)} ended with {r.returncode}\n{r.stdout[-3000:]}{r.stderr[-3000:]}"
	return None


def tree_demos(tree_build, cmake):
	"""The demos' A.BIN as the repository's own build makes them, the reference the package's are compared with: the
	samples turned on in that build's cache (package.py builds Janus with them off; a build that has them is left as
	it is) and only the demos' disc targets built, from the same Janus objects the package installed. Run in this
	session's environment: it is the repository's build, not the clean session's. ember_tide's sound driver needs the
	68k toolchain: one the build's cache names, or SATURN_M68K_TOOLCHAIN (ci.py sets it), or ~/.local/x-tools/m68k-elf
	(saturn_m68k.cmake); without one ember_tide_disc is no target."""
	start = time.monotonic()
	problem = (step([cmake, "-DSATURN_BUILD_SAMPLES=ON", tree_build], tree_build, os.environ)
		or step([cmake, "--build", tree_build, "--target", *[f"{d}_disc" for d in DEMOS]], tree_build, os.environ))
	if problem:
		return {}, [f"the tree's build: {problem}"]
	hashes, errors = {}, []
	for d in DEMOS:
		a = tree_build / "samples" / d / f"{d}.cd" / "A.BIN"
		if a.is_file():
			hashes[d] = sha256(a)
		else:
			errors.append(f"no {a} in the tree's build")
	log(f"clean_check: the tree's build of {', '.join(DEMOS)} in {time.monotonic() - start:.1f} s")
	return hashes, errors


def build_demos(root, base, env, reference):
	"""Each demo built as a programmer outside the repository builds it (#664, #666): its sample folder copied out of
	the checkout, the two presets files janus new writes put beside it (CMakeUserPresets.json names this package's
	Janus), and cmake --preset saturn and its build in the clean session, with nothing but the package. Its A.BIN must
	be the tree's byte for byte (reference, from tree_demos): the package's libraries, CMake files, host tools and
	sound driver then make the program the repository makes. A.BIN and not the .iso, whose ISO 9660 dates are the
	time of the build."""
	exe = ".exe" if os.name == "nt" else ""
	demos = base / "demos"
	demos.mkdir(parents=True, exist_ok=True)
	presets = demos / "presets"
	problem = step([root / "bin" / f"janus{exe}", "new", presets], demos, env)
	if problem:
		return [f"demos: {problem}"]
	errors = []
	for d in DEMOS:
		start = time.monotonic()
		project = demos / d
		shutil.copytree(REPO / "sdk/samples" / d, project, ignore=shutil.ignore_patterns("build"))
		for name in ("CMakePresets.json", "CMakeUserPresets.json"):
			shutil.copy2(presets / name, project / name)
		problem = (step([env["CMAKE"], "--preset", "saturn"], project, env)
			or step([env["CMAKE"], "--build", "--preset", "saturn"], project, env))
		if problem:
			errors.append(f"{d}: {problem}")
			continue
		a = project / "build/saturn" / f"{d}.cd" / "A.BIN"
		if not a.is_file():
			errors.append(f"{d}: no {a} after the build")
			continue
		got = sha256(a)
		said = f"{d} built from the package in {time.monotonic() - start:.1f} s, A.BIN {got} ({a.stat().st_size} bytes)"
		if reference is None:
			log(f"clean_check: {said}, not compared (no --tree-build)")
		elif reference.get(d) == got:
			log(f"clean_check: {said}, the tree's the same")
		else:
			errors.append(f"{d}: A.BIN built from the package is {got}, the tree's is {reference.get(d, 'not built')}")
	return errors


def demos(args, root, base, env):
	"""The two demos from the package, and the tree's build of them when --tree-build names one."""
	reference, errors = None, []
	if args.tree_build:
		reference, errors = tree_demos(args.tree_build.resolve(), str(Path(args.cmake).resolve()))
	return errors + build_demos(root, base, env, reference)


def finish(failures, base, keep, note):
	if not keep:
		shutil.rmtree(base, ignore_errors=True)
	for f in failures:
		log(f"FAIL {f}")
	if note:
		log(f"clean_check: {note}")
	log(f"clean_check: {'FAIL' if failures else 'PASS'}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
