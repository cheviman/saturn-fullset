#!/usr/bin/env python3
"""
Name:         disc_kit.py
Description:  The disc kit's two halves (#918): saturn_add_disc builds the kit without the player's files and the disc
              with them, and the maker, built from the installed satdisc sources, makes the image, tracks and cue from
              the kit with the player's files in it. The maker's output is compared byte for byte with the build's.
              DISC_ORDER's files follow the program in the image, in that order (#912).
              Control: --control missing drops player_long_name.dat from the maker's kit; --control changed XORs a
              byte of PLAYER.BIN. Either must make the test fail.
Version:      0.2.0
Created:      21-12-2026
Modified:     24-12-2026 (0.2.0: DISC_ORDER, #912), 22-12-2026 (0.1.1: a relative --janus), 21-12-2026
Author:       Sebastian Toyos

    py sdk/tests/disc_kit.py --janus PREFIX [--toolchain DIR] [--cmake PATH] [--generator NAME]
                             [--host-generator NAME] [--work DIR] [--control missing|changed]

The reference is external to the rule under test: the build's own satdisc, run by saturn_add_disc on the full disc, is
what the maker must equal, and the controls prove the comparison sees a missing file and one changed byte. The first
draft of this script was the local worker's, reviewed.
"""

import argparse
import os
import random
import shutil
import subprocess
import sys
import zlib
import tempfile
import time
from pathlib import Path

import buildlog

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "tests"))
import satdisc_test  # noqa: E402

EPOCH = "1766300000"
NAME = "disc_kit"
PARALLEL = "4"
EXE = ".exe" if os.name == "nt" else ""


def env():
	e = os.environ.copy()
	e["SOURCE_DATE_EPOCH"] = EPOCH
	e["VSCMD_SKIP_SENDTELEMETRY"] = "1"
	return e


def run(cmd, **kwargs):
	return subprocess.run(cmd, env=env(), **kwargs)


class Check:
	def __init__(self):
		self.failed = 0

	def __call__(self, good, what, detail=""):
		print(f"{'ok  ' if good else 'FAIL'} {what}", flush=True)
		if not good:
			self.failed += 1
			if detail:
				print(detail, flush=True)
		return good


def diff_detail(a, b):
	if a is None or b is None:
		sa = len(a) if a is not None else "missing"
		sb = len(b) if b is not None else "missing"
		return f"sizes: {sa} vs {sb}"
	if len(a) != len(b):
		return f"sizes: {len(a)} vs {len(b)}"
	for i in range(len(a)):
		if a[i] != b[i]:
			return f"first difference at offset {i}: {a[i]:02x} vs {b[i]:02x}"
	return "unknown"


def read(path):
	if path.is_file():
		return path.read_bytes()
	return None


def main():
	parser = argparse.ArgumentParser(description="Test the disc kit (#918)")
	parser.add_argument("--janus", required=True, help="Installed Janus folder")
	parser.add_argument("--toolchain", default=None, help="Toolchain folder (-DSATURN_TOOLCHAIN)")
	parser.add_argument("--cmake", default=os.environ.get("CMAKE", "cmake"), help="Path to cmake")
	parser.add_argument("--generator", default="Ninja", help="Saturn build generator")
	parser.add_argument("--host-generator", default=None, help="Maker build generator")
	parser.add_argument("--work", default=None, help="Work folder (kept)")
	parser.add_argument("--control", default=None, choices=["missing", "changed"], help="Control to run")
	args = parser.parse_args()

	janus = Path(args.janus).resolve()		# CMake reads a relative path from the build folder, not from here
	janus_dir = janus / "share" / "janus" / "cmake"
	toolchain_file = janus_dir / "sh2eb-elf.cmake"
	cmake = args.cmake

	# Work folder
	if args.work:
		work = Path(args.work)
		work.mkdir(parents=True, exist_ok=True)
	else:
		work = Path(tempfile.mkdtemp(prefix="disc_kit_"))

	check = Check()
	t_start = time.time()

	try:
		# 1. The data
		print("1. data", flush=True)
		t0 = time.time()
		rnd = random.Random(918)

		data = work / "data"
		kit_dir = data / "kit"
		levels_dir = kit_dir / "levels"
		sub_dir = levels_dir / "sub"
		player_dir = data / "player"

		kit_dir.mkdir(parents=True, exist_ok=True)
		levels_dir.mkdir(parents=True, exist_ok=True)
		sub_dir.mkdir(parents=True, exist_ok=True)
		player_dir.mkdir(parents=True, exist_ok=True)

		game_dat = bytes(rnd.getrandbits(8) for _ in range(5000))
		stage1 = bytes(rnd.getrandbits(8) for _ in range(3000))
		stage2 = bytes(rnd.getrandbits(8) for _ in range(2100))
		packed = b"janus disc kit " * 400
		one_raw = bytes(rnd.getrandbits(8) for _ in range(2352 * 3 + 100))
		two_raw = bytes(rnd.getrandbits(8) for _ in range(2352 * 2))

		# Player files kept in memory (not written to data/player yet)
		player_bin = bytes(rnd.getrandbits(8) for _ in range(7000))
		player_long_name = bytes(rnd.getrandbits(8) for _ in range(100))

		(kit_dir / "GAME.DAT").write_bytes(game_dat)
		(levels_dir / "stage1.bin").write_bytes(stage1)
		(sub_dir / "stage2.bin").write_bytes(stage2)
		(kit_dir / "PACKED.DAT").write_bytes(packed)
		(kit_dir / "one.raw").write_bytes(one_raw)
		(kit_dir / "two.raw").write_bytes(two_raw)

		print(f"  {time.time() - t0:.1f}s", flush=True)

		# 2. Configure the Saturn project
		print("2. configure saturn", flush=True)
		t0 = time.time()
		saturn_build = work / "saturn"
		cmd = [
			cmake, "-S", (ROOT / "sdk" / "tests" / "disc_kit").as_posix(),
			"-B", saturn_build.as_posix(),
			"-G", args.generator,
			"--toolchain", toolchain_file.as_posix(),
			f"-DJanus_DIR={janus_dir.as_posix()}",
			f"-DDISC_KIT_DATA={data.as_posix()}",
			"-DCMAKE_BUILD_TYPE=Release",
		]
		if args.toolchain:
			cmd.append(f"-DSATURN_TOOLCHAIN={args.toolchain}")
		r = run(cmd, capture_output=True, text=True)
		if not check(r.returncode == 0, "the Saturn project configures", buildlog.command_failure(cmd, r)):
			return 1
		print(f"  {time.time() - t0:.1f}s", flush=True)

		# 3. Build the kit without the player's files
		print("3. build kit (no player files)", flush=True)
		t0 = time.time()
		cmd = [cmake, "--build", saturn_build.as_posix(), "--target", "disc_kit_kit", "--parallel", PARALLEL]
		r = run(cmd, capture_output=True, text=True)
		if not check(r.returncode == 0, "kit builds", buildlog.command_failure(cmd, r)):
			return 1

		kit = saturn_build / "disc_kit.kit"
		image_txt = kit / "image.txt"
		cd_dir = kit / "cd"
		audio_dir = kit / "audio"

		# the list of the kit's files (#1103), worked out here from the folder itself, and the line that sums it all
		listed = sorted((p.relative_to(kit).as_posix().encode(), p.read_bytes())
			for folder in (cd_dir, audio_dir) for p in folder.rglob("*") if p.is_file())
		expected_image = (
			b"satdisc-kit 2\nnames full\norder levels/sub/stage2.bin\norder PLAYER.BIN\norder PACKED.DAT\n"
			b"player PLAYER.BIN\n"
			b"player player_long_name.dat\ntrack 01.raw\ntrack 02.raw\n"
		) + b"".join(b"file %d %08x %s\n" % (len(data), zlib.crc32(data), name) for name, data in listed)
		expected_image += b"end %08x\n" % zlib.crc32(expected_image)
		check(image_txt.is_file() and image_txt.read_bytes() == expected_image,
			  "kit/image.txt matches")

		# kit/cd holds IP.BIN, A.BIN, GAME.DAT, PACKED.DAT, ABS.TXT, BIB.TXT, CPY.TXT,
		# levels/stage1.bin, levels/sub/stage2.bin
		cd_expected = {"IP.BIN", "A.BIN", "GAME.DAT", "PACKED.DAT", "ABS.TXT", "BIB.TXT", "CPY.TXT"}
		cd_actual = set()
		for f in cd_dir.rglob("*"):
			if f.is_file():
				cd_actual.add(f.relative_to(cd_dir).as_posix())
		check(cd_expected.issubset(cd_actual), "kit/cd has the expected files",
			  f"missing: {cd_expected - cd_actual}")
		check("PLAYER.BIN" not in cd_actual and "player_long_name.dat" not in cd_actual,
			  "kit/cd has no player files")

		check(read(audio_dir / "01.raw") == one_raw, "kit/audio/01.raw matches one.raw")
		check(read(audio_dir / "02.raw") == two_raw, "kit/audio/02.raw matches two.raw")

		check(read(cd_dir / "GAME.DAT") == game_dat, "kit GAME.DAT matches")
		check(read(cd_dir / "levels" / "stage1.bin") == stage1, "kit levels/stage1.bin matches")
		check(read(cd_dir / "levels" / "sub" / "stage2.bin") == stage2, "kit levels/sub/stage2.bin matches")

		print(f"  {time.time() - t0:.1f}s", flush=True)

		# 4. Write player files and build the disc
		print("4. build disc (with player files)", flush=True)
		t0 = time.time()
		(player_dir / "PLAYER.BIN").write_bytes(player_bin)
		(player_dir / "player_long_name.dat").write_bytes(player_long_name)
		# The tracks of a build before with more of them, and the folder they were in before #1116: the disc's build
		# takes them away, and no other file.
		saturn_build.joinpath("disc_kit.audio").mkdir()
		for stale in ("disc_kit.audio/01.bin", "disc_kit-07.bin", "disc_kit-98.bin"):
			(saturn_build / stale).write_bytes(b"of a build before")
		(saturn_build / "disc_kit-7.bin").write_bytes(b"not a track's name")

		cmd = [cmake, "--build", saturn_build.as_posix(), "--target", "disc_kit_disc", "--parallel", PARALLEL]
		r = run(cmd, capture_output=True, text=True)
		if not check(r.returncode == 0, "disc builds", buildlog.command_failure(cmd, r)):
			return 1

		check((saturn_build / "disc_kit.iso").is_file(), "disc_kit.iso exists")
		check((saturn_build / "disc_kit.cue").is_file(), "disc_kit.cue exists")
		# The files DISC_ORDER names, one after another after the program; in any other order of the three they aren't.
		extents = {}
		satdisc_test.read_tree((saturn_build / "disc_kit.iso").read_bytes(), True, extents)

		def chained(files):
			return all(extents[a + ";1"][0] + extents[a + ";1"][1] == extents[b + ";1"][0] for a, b in zip(files, files[1:]))

		want = ["A.BIN", "levels/sub/stage2.bin", "PLAYER.BIN", "PACKED.DAT"]
		check(chained(want), "DISC_ORDER's files follow the program in the image", str(extents))
		check(not chained(["A.BIN", *sorted(want[1:])]), "the control: they don't in their names' order")
		check((saturn_build / "disc_kit-01.bin").is_file(), "disc_kit-01.bin exists")
		check((saturn_build / "disc_kit-02.bin").is_file(), "disc_kit-02.bin exists")
		# Mednafen takes no path with a folder in it with its settings as they come (#1116).
		cue = read(saturn_build / "disc_kit.cue") or b""
		named = [line.split(b'"')[1] for line in cue.splitlines() if line.startswith(b"FILE ")]
		check(named == [b"disc_kit.iso", b"disc_kit-01.bin", b"disc_kit-02.bin"], "the cue names its files with no folder",
			  repr(named))
		left = [p.name for p in saturn_build.glob("disc_kit*") if p.name in ("disc_kit.audio", "disc_kit-07.bin", "disc_kit-98.bin")]
		check(not left and (saturn_build / "disc_kit-7.bin").is_file(), "the tracks of a build before are gone, and only those",
			  repr(left))

		print(f"  {time.time() - t0:.1f}s", flush=True)

		# 5. Configure and build the maker
		print("5. build maker", flush=True)
		t0 = time.time()
		maker_build = work / "maker"
		cmd = [
			cmake, "-S", (ROOT / "sdk" / "tests" / "disc_kit" / "maker").as_posix(),
			"-B", maker_build.as_posix(),
			f"-DJanus_DIR={janus_dir.as_posix()}",
		]
		if args.host_generator:
			cmd.extend(["-G", args.host_generator])
		r = run(cmd, capture_output=True, text=True)
		if not check(r.returncode == 0, "maker configures", buildlog.command_failure(cmd, r)):
			return 1

		check((janus / "share" / "janus" / "disc" / "satdisc_iso.c").is_file(),
			  "installed satdisc_iso.c exists")

		cmd = [cmake, "--build", maker_build.as_posix(), "--config", "Release", "--parallel", PARALLEL]
		r = run(cmd, capture_output=True, text=True)
		if not check(r.returncode == 0, "maker builds (warnings are errors)", buildlog.command_failure(cmd, r)):
			return 1

		maker_exe = None
		for candidate in [
			maker_build / f"disc_kit_maker{EXE}",
			maker_build / "Release" / f"disc_kit_maker{EXE}",
		]:
			if candidate.is_file():
				maker_exe = candidate
				break
		if not check(maker_exe is not None, "maker executable found"):
			return 1

		print(f"  {time.time() - t0:.1f}s", flush=True)

		# 6. The maker's kit
		print("6. maker kit", flush=True)
		t0 = time.time()
		maker_kit = work / "maker_kit"
		shutil.copytree(kit, maker_kit)

		# Write player files into the maker's kit cd folder
		maker_cd = maker_kit / "cd"
		(maker_cd / "PLAYER.BIN").write_bytes(player_bin)
		(maker_cd / "player_long_name.dat").write_bytes(player_long_name)

		# Apply control
		if args.control == "missing":
			print("control missing: removed player_long_name.dat from the maker's kit", flush=True)
			(maker_cd / "player_long_name.dat").unlink()
		elif args.control == "changed":
			print("control changed: XORed a byte of PLAYER.BIN in the maker's kit", flush=True)
			bin_data = bytearray(player_bin)
			mid = len(bin_data) // 2
			bin_data[mid] ^= 0xFF
			(maker_cd / "PLAYER.BIN").write_bytes(bytes(bin_data))

		out_dir = work / "out"
		if out_dir.exists():
			shutil.rmtree(out_dir)
		out_dir.mkdir(parents=True)

		r = run([str(maker_exe), maker_kit.as_posix(), out_dir.as_posix(), NAME],
				capture_output=True, text=True)
		check(r.returncode == 0, "maker exits 0",
			  r.stderr if r.stderr else "")

		print(f"  {time.time() - t0:.1f}s", flush=True)

		# 7. Compare byte for byte
		print("7. compare", flush=True)
		t0 = time.time()

		comparisons = [
			("disc_kit.iso", out_dir / "disc_kit.iso", saturn_build / "disc_kit.iso"),
			("disc_kit.cue", out_dir / "disc_kit.cue", saturn_build / "disc_kit.cue"),
			("disc_kit-01.bin", out_dir / "disc_kit-01.bin", saturn_build / "disc_kit-01.bin"),
			("disc_kit-02.bin", out_dir / "disc_kit-02.bin", saturn_build / "disc_kit-02.bin"),
		]

		for label, maker_path, build_path in comparisons:
			a = read(maker_path)
			b = read(build_path)
			if a is None and b is None:
				check(False, f"{label}: both missing")
			elif a is None or b is None:
				check(False, f"{label}", diff_detail(a, b))
			else:
				check(a == b, f"{label} matches", diff_detail(a, b) if a != b else "")

		print(f"  {time.time() - t0:.1f}s", flush=True)

		# 8. The end
		print(flush=True)
		if check.failed > 0:
			print(f"FAIL: {check.failed} checks ({time.time() - t_start:.1f}s)", flush=True)
			return 1
		print("ok: the kit built without the player's files, and the maker's image, tracks and cue "
			  f"from the installed sources are the build's byte for byte ({time.time() - t_start:.1f}s)", flush=True)
		return 0

	finally:
		if not args.work:
			shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
