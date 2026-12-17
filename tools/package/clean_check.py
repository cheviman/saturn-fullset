#!/usr/bin/env python3
"""
Name:         clean_check.py
Description:  The package's own check (#657, #19): unpacks it, checks every file against its manifest, and runs
              sdk/tests/janus_check.py (janus new, the build, janus check with the packaged headless, #658) with
              nothing of this machine's in reach but CMake, Ninja and a BIOS; then runs that disc in the packaged
              chevoz with no window, which must give the headless's frame hashes (#739).
Version:      0.3.0
Created:      12-12-2026
Modified:     17-12-2026 (0.3.0: the new project's agent skill, also with --no-bios, #52), 13-12-2026 (0.2.0: chevoz, the window, run on the same disc, #739), 12-12-2026
Author:       Sebastian Toyos

    py tools/package/clean_check.py <package archive> --bios-dir <folder> [--bios us|eur|jp]
        [--cmake <cmake>] [--ninja <ninja>] [--keep <folder>] [--control]
    py tools/package/clean_check.py <package archive> --no-bios [...]

--no-bios is CI's: a runner has no BIOS (it is Sega's, and no file of it goes in a repository or a runner), so there
the check stops before janus check: the manifest, janus new, the configure and the build to a disc, in the same clean
session. Its output says janus check was not run.

What a clean machine is, as close as one machine can make it: the test runs with a home folder of its own (so
~/.local/x-tools and anything installed in the user's folders is not found), no SATURN_* or JANUS_* variable, and a
PATH that holds only the operating system's own folders, CMake's bin/ and a folder with Ninja copied alone, which is
what getting started (#474) asks a user to install. On Windows that leaves out MSYS2, MinGW and devkitPro, whose
DLLs (libwinpthread-1.dll first) would hide one the package forgot. The emulator.ini it writes names the BIOS only:
the headless is the package's bin/chevoz_headless, found by janus beside itself.

It is not a clean machine: the system folders are this one's (a DLL a clean Windows lacks can still be found in
System32), and it is no other version of the operating system. CI's runners are the clean machines (#657).

chevoz, the emulator with a window, can't open one in a check, but its --frame-hashes run is the same core with no
window (emu/src/app/main.cpp): the disc janus_check.py built, for WINDOW_FRAMES frames, must give the same line a frame
as the packaged headless's --frame-hashes. That proves the program starts on a clean session and runs the machine the
headless runs; the window itself (SDL3 and the GPU) is seen only by someone who opens it (janus run --window).

--control checks the check: the same unpacked package with one byte of a file changed must fail the manifest's
check, with bin/chevoz_headless taken away must fail janus check, and with bin/chevoz taken away must fail the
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
# The BIOS files [bios] default names in a dir, as janus finds them (tools/janus/janus.c, check_bios_names).
BIOS_FILES = {"us": "Bios Saturn 1.01a (U) [!].bin", "eur": "Sega Saturn BIOS (EUR).bin", "jp": "Bios Saturn 1.00 (J) [!].bin"}

# The operating system's own folders a program may need on PATH: Windows' (its DLLs and cmd), and the POSIX ones
# where a distribution's packages put cmake and ninja (a user installs them with the package manager).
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


def clean_env(home, tools_dir, cmake):
	env = {}
	keep = KEEP_ENV_WINDOWS if os.name == "nt" else KEEP_ENV_POSIX
	for k in keep:
		if k in os.environ:
			env[k] = os.environ[k]
	if os.name == "nt":
		root = os.environ.get("SystemRoot", r"C:\Windows")
		system = [str(Path(root) / p) if p else root for p in WINDOWS_PATH]
		env["USERPROFILE"] = str(home)
		env["HOMEDRIVE"], env["HOMEPATH"] = home.drive, str(home)[len(home.drive):]
		env["APPDATA"] = str(home / "AppData/Roaming")
		env["LOCALAPPDATA"] = str(home / "AppData/Local")
	else:
		system = list(POSIX_PATH)
	env["HOME"] = str(home)
	env["TEMP"] = env["TMP"] = env["TMPDIR"] = str(home / "tmp")
	(home / "tmp").mkdir(parents=True, exist_ok=True)
	env["PATH"] = os.pathsep.join([str(Path(cmake).parent), str(tools_dir)] + system)
	env["CMAKE"] = str(cmake)
	return env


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
	ap.add_argument("--cmake", default=os.environ.get("CMAKE") or shutil.which("cmake"))
	ap.add_argument("--ninja", default=shutil.which("ninja"))
	ap.add_argument("--keep", type=Path, default=None, help="unpack and build here, and leave it")
	ap.add_argument("--control", action="store_true")
	args = ap.parse_args(argv)
	if bool(args.bios_dir) == args.no_bios:
		raise SystemExit("clean_check: give --bios-dir, or --no-bios")
	if not args.cmake or not args.ninja:
		raise SystemExit("clean_check: CMake and Ninja are what a user installs: give --cmake and --ninja")
	cmake = Path(args.cmake).resolve()
	ninja = Path(args.ninja).resolve()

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

		tools_dir = base / "user-tools"
		tools_dir.mkdir()
		shutil.copy2(ninja, tools_dir / ninja.name)
		home = base / "home"
		home.mkdir()
		env = clean_env(home, tools_dir, cmake)
		if args.no_bios:
			failures += build_only(root, base, env)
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
			bios = args.bios_dir.resolve() / BIOS_FILES[args.bios]
			cue = base / "project/newgame/build/saturn/newgame.cue"
			hashes = base / "hashes"
			hashes.mkdir()
			problem = window_run(root, bios, cue, env, hashes)
			if problem:
				failures.append(f"chevoz: {problem}")
			else:
				log(f"clean_check: chevoz gives the headless's {WINDOW_FRAMES} frame hashes")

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


def build_only(root, base, env):
	"""janus_check.py's first three steps, as it runs them: janus new, the configure, the build; the disc must be
	there."""
	exe = ".exe" if os.name == "nt" else ""
	project = base / "project" / "newgame"
	project.parent.mkdir(parents=True, exist_ok=True)
	steps = (([str(root / "bin" / f"janus{exe}"), "new", str(project)], project.parent),
		([env["CMAKE"], "--preset", "saturn"], project), ([env["CMAKE"], "--build", "--preset", "saturn"], project))
	start = time.monotonic()
	for cmd, cwd in steps:
		r = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True)
		if r.returncode:
			return [f"{' '.join(cmd)} ended with {r.returncode}\n{r.stdout[-3000:]}{r.stderr[-3000:]}"]
	cue = project / "build/saturn/newgame.cue"
	if not cue.is_file():
		return [f"no {cue} after the build"]
	errors = skill_check.project_errors(project)
	if errors:
		return [f"the project's agent skill (#52): {'; '.join(errors[:5])}"]
	log(f"clean_check: janus new, configure and build to {cue.name} in {time.monotonic() - start:.1f} s")
	return []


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
