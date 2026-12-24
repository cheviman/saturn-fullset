#!/usr/bin/env python3
"""
Name:         update_check.py
Description:  janus update on a whole package (#43): the package updated to a next release made here of its own files, a
              project built before, after and migrated, and back. tools/tests/update/update_test.py tries every cut
              and every wrong package on small ones; this one is what they can't tell, the real toolchain, CMake and
              names under the updater.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py tools/package/update_check.py <archive> [--keep <empty folder>]

The session is clean_check.py's: a home of its own, no SATURN_ or JANUS_ variable, and the system's folders alone on the
PATH, with the package's bin/ first and then janus-current/bin. The next release is served from a folder (file://):
nothing is downloaded or published. The disc's program must come out byte for byte the same from the version it was made
with, from the launchers once another one is current, migrated, and gone back. The control: the next release's package
with one byte changed is refused, and what was installed is as it was.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import clean_check
import package
import release_info

EXE = ".exe" if os.name == "nt" else ""


def log(msg):
	print(msg, flush=True)


def run(cmd, cwd, env, ok=0):
	"""A command's output; SystemExit with it when it doesn't end with <ok>."""
	start = time.monotonic()
	r = subprocess.run([str(c) for c in cmd], cwd=cwd, env=env, capture_output=True, text=True, encoding="utf-8",
		errors="replace")
	line = " ".join(Path(str(c)).name if i == 0 else str(c) for i, c in enumerate(cmd))
	if r.returncode != ok:
		raise SystemExit(f"update_check: FAIL: {line} ended with {r.returncode}\n{r.stdout[-3000:]}{r.stderr[-3000:]}")
	log(f"update_check: {line}: {time.monotonic() - start:.1f} s")
	return r.stdout + r.stderr


def must(ok, what):
	if not ok:
		raise SystemExit(f"update_check: FAIL: {what}")


def next_release(root, version, work):
	"""The package's files as the release after it: another version in MANIFEST.json and CHANGELOG.md, nothing more."""
	name = root.name.replace(f"janus-{version}-", f"janus-{NEXT}-")
	stage = work / name
	shutil.copytree(root, stage, symlinks=True)
	log_file = stage / "share/janus/CHANGELOG.md"
	text = log_file.read_text(encoding="utf-8")
	log_file.write_text(text.replace("\n## ", f"\n## {NEXT} (a test)\n\n### Changed\n\n- **update_check.py's release.**\n\n## ", 1),
		encoding="utf-8", newline="\n")
	manifest = json.loads((stage / "MANIFEST.json").read_text(encoding="utf-8"))
	manifest["package"], manifest["version"] = name, NEXT
	for f in manifest["files"]:
		if f["path"] == "share/janus/CHANGELOG.md":
			f["size"], f["sha256"] = log_file.stat().st_size, package.sha256(log_file)
	(stage / "MANIFEST.json").write_text(json.dumps(manifest, indent="\t"), encoding="utf-8", newline="\n")
	return stage, log_file


def build(project, env, *configure):
	run([env["CMAKE"], *configure, "--preset", "saturn"], project, env)
	run([env["CMAKE"], "--build", "--preset", "saturn"], project, env)
	found = sorted(project.rglob("A.BIN"))
	must(len(found) == 1, f"{len(found)} A.BIN in {project}")
	return found[0].read_bytes()


def current(janus, base, env):
	"""The version janus versions marks as the current one."""
	marked = [line.split()[1] for line in run([janus, "versions"], base, env).splitlines() if line.startswith("*")]
	return marked[0] if len(marked) == 1 else None


def intact(root):
	_, errors = clean_check.verify_manifest(root)
	must(not errors, f"{root.name}: {errors[:4]}")


def check(archive, base):
	global NEXT
	home = base / "janus"
	home.mkdir(parents=True)
	start = time.monotonic()
	old = clean_check.unpack(archive, home)
	version = json.loads((old / "MANIFEST.json").read_text(encoding="utf-8"))["version"]
	major, minor, patch = (int(n) for n in version.split("."))
	NEXT = f"{major}.{minor}.{patch + 1}"
	log(f"update_check: unpacked {archive.name} in {time.monotonic() - start:.1f} s")

	start = time.monotonic()
	site, plat = base / "site", package.host_platform_name()
	stage, changelog = next_release(old, version, base / "next")
	folder = site / "download" / f"v{NEXT}"
	folder.mkdir(parents=True)
	name = f"{stage.name}.{package.PLATFORMS[plat]['archive']}"
	package.make_archive(stage, folder / name, package.PLATFORMS[plat]["archive"], int(time.time()))
	must(release_info.main([str(folder), "--tag", f"v{NEXT}", "--changelog", str(changelog)]) == 0, "release_info.py")
	latest = site / "latest/download"
	latest.mkdir(parents=True)
	shutil.copyfile(folder / "janus-release.json", latest / "janus-release.json")
	log(f"update_check: made release {NEXT} in {time.monotonic() - start:.1f} s, {(folder / name).stat().st_size >> 20} MB")

	user = base / "home"
	user.mkdir()
	env = clean_check.clean_env(user, old)
	game = base / "game"
	run([old / f"bin/janus{EXE}", "new", game], base, env)
	program = build(game, env)
	intact(old)	# what a build writes isn't in Janus's folder

	update = [old / f"bin/janus{EXE}", "update", "--url", site.as_uri()]
	data = (folder / name).read_bytes()
	(folder / name).write_bytes(data[:len(data) // 2] + bytes([data[len(data) // 2] ^ 1]) + data[len(data) // 2 + 1:])
	said = run(update, base, env, ok=1)
	must("isn't the package its release names" in said and not (home / stage.name).exists()
		and not (home / "janus-current/current.txt").exists(), f"control, one byte changed: {said}")
	(folder / name).write_bytes(data)

	run([*update, "--check"], base, env)
	run(update, base, env)
	new = home / stage.name
	intact(old)
	intact(new)

	# From here on the PATH has the launchers alone.
	env = clean_check.clean_env(user, home / "janus-current")
	janus = home / f"janus-current/bin/janus{EXE}"
	# Not janus --version: the next release's janus.exe is this one's, with its number.
	must(current(janus, base, env) == NEXT, "the new version isn't the current one")
	must(build(game, env, "--fresh") == program, "the project's program changed with the new version current")
	cache = (game / "build/saturn/CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
	must(f"{old.name}/share/janus" in cache and stage.name + "/share/janus" not in cache, "the project isn't on its own version")
	other = base / "other"
	run([janus, "new", other], base, env)
	must(build(other, env) != b"", "no program")
	must(not (errors := clean_check.own_tools(new, other / "build/saturn")), f"{errors}")
	run([janus, "migrate"], game, env)
	must((game / "janus-version.txt").read_text() == NEXT + "\n", "migrate didn't write the version")
	must(build(game, env, "--fresh") == program, "the migrated project's program changed")

	run([janus, "rollback"], base, env)
	must(current(janus, base, env) == version, "rollback")
	run([janus, "pin", version, game], base, env)
	must(build(game, env, "--fresh") == program, "the project's program changed after the rollback")
	intact(old)
	intact(new)
	log(f"update_check: PASS, {version} to {NEXT} and back, A.BIN {len(program)} bytes the same in the four builds")


def main(argv):
	ap = argparse.ArgumentParser(description="janus update from a real package to a next release made of it (#43).")
	ap.add_argument("archive", type=Path)
	ap.add_argument("--keep", type=Path, default=None, help="work here, in a new folder, and leave it")
	args = ap.parse_args(argv)
	archive = args.archive.resolve()
	if args.keep:
		must(not args.keep.exists() or not any(args.keep.iterdir()), f"{args.keep} is not empty")
		check(archive, args.keep.resolve())
	else:
		with tempfile.TemporaryDirectory(prefix="janus-update-", ignore_cleanup_errors=True) as tmp:
			check(archive, Path(tmp).resolve())
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
