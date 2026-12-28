#!/usr/bin/env python3
"""
Name:         player_disc.py
Description:  The player_disc sample with an installed Janus (#1099): its disc maker makes, from the kit and a .zip with the
              ROM, the same image, audio track and cue the Saturn's build makes with the ROM, byte for byte; the kit has
              neither the packed file nor the track, and the packager packs it, and refuses one
              with either, or with a file image.txt doesn't list (#1132); and without the optional
              file, a disc with every other file as the build has it (check_disc.py, the installed one).
              Control: --control level changes a letter of the level in the maker's project alone, and the images must
              differ.
Version:      0.3.0
Created:      27-12-2026
Modified:     28-12-2026 (0.3.0: a file image.txt doesn't list, #1132); 28-12-2026 (0.2.0: a packed file and an audio track of the player's, #1101)
Author:       Sebastian Toyos

    py sdk/tests/player_disc.py --janus PREFIX [--toolchain DIR] [--cmake PATH] [--generator NAME]
                                [--host-generator NAME] [--sdl FOLDER] [--work DIR] [--control level]

--sdl is SDL 3's source: with it the maker is built with its window, as a player's. --work is kept.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAMPLE = ROOT / "sdk/samples/player_disc"
EPOCH = "1766300000"
EXE = ".exe" if os.name == "nt" else ""
failed = 0


def check(good, what, detail=""):
	global failed
	print(f"{'ok  ' if good else 'FAIL'} {what}", flush=True)
	if not good:
		failed += 1
		if detail:
			print(detail[-4000:], flush=True)
	return good


def run(*command):
	return subprocess.run([str(c) for c in command], env={**os.environ, "SOURCE_DATE_EPOCH": EPOCH}, stdin=subprocess.DEVNULL,
		capture_output=True, text=True, encoding="utf-8", errors="replace")


def built(what, *commands):
	for command in commands:
		r = run(*command)
		if r.returncode:
			check(False, what, r.stdout + r.stderr)
			sys.exit(1)
	check(True, what)


def main():
	parser = argparse.ArgumentParser(description="The player_disc sample: the maker's disc is the build's (#1099)")
	parser.add_argument("--janus", required=True, help="the installed Janus")
	parser.add_argument("--toolchain", default=None, help="the toolchain's folder (-DSATURN_TOOLCHAIN)")
	parser.add_argument("--cmake", default=os.environ.get("CMAKE", "cmake"))
	parser.add_argument("--generator", default="Ninja", help="the Saturn build's")
	parser.add_argument("--host-generator", default=None, help="the maker's")
	parser.add_argument("--sdl", default=None, help="SDL 3's source")
	parser.add_argument("--work", default=None, help="a folder of the test's own, kept")
	parser.add_argument("--control", default=None, choices=["level"])
	args = parser.parse_args()
	janus = Path(args.janus).resolve()
	package = janus / "share/janus/cmake"
	work = Path(args.work).resolve() if args.work else Path(tempfile.mkdtemp(prefix="player_disc_"))
	work.mkdir(parents=True, exist_ok=True)

	try:
		sample = work / "sample"
		if sample.exists():
			shutil.rmtree(sample)
		shutil.copytree(SAMPLE, sample)
		built("the made-up ROM", [sys.executable, sample / "make_rom.py", work / "rom"])
		if args.control == "level":
			# (the maker is built from this copy, and the disc from the repository's)
			level = sample / "levels/first.txt"
			level.write_text(level.read_text().replace("*", "=", 1), newline="\n")

		host = [args.cmake, "-S", sample / "maker", "-B", work / "maker", f"-DJanus_DIR={package.as_posix()}",
			"-DCMAKE_BUILD_TYPE=Release"]
		if args.host_generator:
			host += ["-G", args.host_generator]
		if args.sdl:
			host.append(f"-DDISC_MAKER_SDL_SOURCE={Path(args.sdl).resolve().as_posix()}")
		built("the disc maker, with the installed Janus", host,
			[args.cmake, "--build", work / "maker", "--config", "Release", "--parallel", "6"])
		maker = next(p for p in (work / "maker").rglob(f"Tower Saturn{EXE}") if p.is_file())

		saturn = [args.cmake, "-S", SAMPLE, "-B", work / "saturn", "-G", args.generator, "--toolchain", package / "sh2eb-elf.cmake",
			f"-DJanus_DIR={package.as_posix()}", "-DCMAKE_BUILD_TYPE=Release"]
		if args.toolchain:
			saturn.append(f"-DSATURN_TOOLCHAIN={Path(args.toolchain).resolve().as_posix()}")
		none = [*(str(c).replace(str(work / "saturn"), str(work / "kit_only")) for c in saturn)]
		built("the kit, with no ROM and no maker", none, [args.cmake, "--build", work / "kit_only", "--target", "player_disc_kit"])
		given = [f"-DTOWER_ROM={(work / 'rom/tower.rom').as_posix()}", f"-DTOWER_COLOURS={(work / 'rom/tower.pal').as_posix()}",
			f"-DTOWER_MAKER={maker.as_posix()}"]
		built("the whole disc, with them", [*saturn, *given],
			[args.cmake, "--build", work / "saturn", "--target", "player_disc_kit", "player_disc_disc"])

		kit = work / "kit_only/player_disc.kit"
		check(not (kit / "cd/MAP.BIN").exists() and not (kit / "audio/01.raw").exists(),
			"the kit has neither the packed file nor the track")
		(work / "README.txt").write_text("the test's\n")
		for held, told in (("cd/MAP.BIN", "MAP.BIN"), ("audio/01.raw", "THEME.RAW")):
			given_kit = work / "held_kit"
			if given_kit.exists():
				shutil.rmtree(given_kit)
			shutil.copytree(kit, given_kit)
			(given_kit / held).parent.mkdir(exist_ok=True)
			(given_kit / held).write_bytes(b"of the player's")
			r = run(sys.executable, janus / "share/janus/maker/pack_disc_maker.py", "--title", "Tower Saturn", "--kit", given_kit,
				"--readme", work / "README.txt", "--windows", maker, "--out", work / "dist/tower.zip")
			check(r.returncode != 0 and told in r.stderr, f"the packager refuses a kit with {held}, by name", r.stdout + r.stderr)

		def packed(folder):
			return run(sys.executable, janus / "share/janus/maker/pack_disc_maker.py", "--title", "Tower Saturn", "--kit",
				folder, "--readme", work / "README.txt", "--windows", maker, "--out", work / "dist/tower.zip")

		r = packed(kit)
		check(r.returncode == 0, "the packager packs the kit as the build makes it", r.stdout + r.stderr)
		# the ROM under a name of its own, in each place of a kit
		for held in ("cd/SPARE.BIN", "audio/99.raw", "tower.bak"):
			given_kit = work / "held_kit"
			if given_kit.exists():
				shutil.rmtree(given_kit)
			shutil.copytree(kit, given_kit)
			(given_kit / held).parent.mkdir(exist_ok=True)
			shutil.copy2(work / "rom/tower.rom", given_kit / held)
			r = packed(given_kit)
			check(r.returncode != 0 and held in r.stderr, f"the packager refuses a kit with {held}, unlisted, by name",
				r.stdout + r.stderr)

		player = work / "player"
		if player.exists():
			shutil.rmtree(player)
		player.mkdir()
		shutil.copy2(maker, player)
		shutil.copytree(work / "kit_only/player_disc.kit", player / "saturn")
		with zipfile.ZipFile(player / "tower.zip", "w", zipfile.ZIP_DEFLATED) as f:
			f.write(work / "rom/tower.rom", "Tower (World).bin")
		shutil.copy2(work / "rom/tower.pal", player)
		r = run(player / maker.name, "--out", player)
		if check(r.returncode == 0, "the player's disc is made", r.stdout + r.stderr):
			mine, theirs = ((work / "saturn/player_disc.iso").read_bytes(), (player / "Tower/Tower.iso").read_bytes())
			at = next((i for i, (a, b) in enumerate(zip(mine, theirs)) if a != b), min(len(mine), len(theirs)))
			same = mine == theirs
			check(same == (args.control is None), f"the player's image and the build's {'are the same' if args.control is None else 'differ'}",
				f"{len(mine)} and {len(theirs)} bytes; the first difference at {at}")
			cue = (work / "saturn/player_disc.cue").read_text().replace("player_disc", "Tower")
			check(cue == (player / "Tower/Tower.cue").read_text(), "and their cues, but for the names")
			track, mine = work / "saturn/player_disc-01.bin", player / "Tower/Tower-01.bin"
			check(mine.is_file() and track.read_bytes() == mine.read_bytes(), "and the audio tracks are the same",
				f"{track.stat().st_size} bytes the build's")

		if args.control is None:
			(player / "tower.pal").unlink()
			r = run(player / maker.name, "--out", player)
			check(r.returncode == 0 and "without the original's colours" in r.stdout, "without the colours: made, and said",
				r.stdout + r.stderr)
			r = run(sys.executable, janus / "share/janus/disc/check_disc.py", player / "Tower/Tower.cue",
				work / "saturn/player_disc.cd", "--without", "COLOURS.BIN")
			check(r.returncode == 0, "without the colours: every other file as the build has it", r.stdout + r.stderr)
	finally:
		if not args.work:
			shutil.rmtree(work, ignore_errors=True)
	print(f"{failed} failed" if failed else "all right")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
