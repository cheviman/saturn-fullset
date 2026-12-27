#!/usr/bin/env python3
"""
Name:         notices.py
Description:  The test of the screens every game needs (#1095): sdk/samples/notices's two discs, Janus's own look and a game's,
              with each thing gone wrong for real on the native emulator, and each screen against its expected picture.
Version:      0.1.0
Created:      27-12-2026
Author:       Sebastian Toyos

What goes wrong, and what is damaged for it:

    right        nothing: only the game's picture, and none of the screens in any frame
    cartridge    the slot is empty
    disc         LEVEL.BIN has another name in a copy of the disc
    error        a cell of the level has a colour that isn't one, in a copy of the disc: the game's own check finds it
    full         a backup memory whose one file takes all of it (SAVE_NO_SPACE)
    unformatted  a backup memory nobody has formatted (SAVE_UNFORMATTED)
    size         a backup memory with a file of the game's name and another size (any other error)

The last three wait for A, which is held since before the program starts: the screen has to stay until A is let go, pressed again and let
go again, and then the game's picture, VDP2 VRAM and colour RAM are, byte for byte, what they are with nothing wrong. The
first three never end, A or not. The backup images are made again before each run: the emulator writes them back, and one
that a run repaired would show nothing.

The background moves each field, so the expected picture, sdk/samples/notices/expected/<disc>_<case>.png, has to be one of
the frames of its screen and not the one of a number: a program that starts a frame later passes. Every frame is known by
the hash --frame-hashes gives. The cycle patterns must give each screen its VRAM reads (--vdp2-reads).

--control runs each case with the damage left out and wants it to fail; then the case full with A never let go.
--accept writes the expected pictures, to be looked at.

    python3 sdk/tests/notices.py <build of the sdk> [--case NAME]... [--disc notices|notices_styled] [--jobs N]
        [--out DIR] [--accept | --control] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
"""

import argparse
import json
import shutil
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck

HERE = Path(__file__).resolve().parent
EXPECTED = HERE.parent / "samples" / "notices" / "expected"
DISCS = ("notices", "notices_styled")
WAITING = ("full", "unformatted", "size")
CASES = ("right", "cartridge", "disc", "error") + WAITING

# The frames: the program starts near 855. A is held from before that (one held from the power-on is the BIOS's, which goes
# to its CD player), let go, pressed and let go.
HELD_FROM = 780
HELD_UNTIL = 1260
PRESSED = 1300
RELEASED = 1330
FRAMES = 1380
# When a screen that waits is surely up, and when the game's picture is surely back.
UP_FROM = 1200
BACK_FROM = RELEASED + 20

# The pad's first byte, active low: A is bit 2 (--input, as save.py's).
PAD_A = 0xFF & ~0x04

# What of the dump has to be the same once the screen is given back.
GIVEN_BACK = ("vdp2-vram.bin", "cram.bin", "vdp2-regs.bin")

LEVEL_NAME = b"LEVEL.BIN;1"
LEVEL_MARK = b"LVL1"
GAME_COLOURS = 8

# The console's own memory: 512 blocks of 64 bytes, the first two the format's; a file's blocks have 4 bytes of their own,
# and only the odd bytes of the bus carry it (save_image.py's sources).
BLOCK = 64
BLOCKS = 512
SAVE_NAME = b"NOTICES"


def backup(name, size):
	"""A formatted memory with one file of size bytes, from block 2 on. The file's own list of blocks is in them: 2 bytes each."""
	head, room = 30, BLOCK - 4
	blocks = next(n for n in range(1, BLOCKS - 1) if head + 2 * n + size <= n * room)
	numbers = b"".join(b.to_bytes(2, "big") for b in range(3, 2 + blocks)) + b"\0\0"
	stream = name.ljust(11, b"\0") + b"\1" + b"FILE".ljust(10) + bytes(4) + size.to_bytes(4, "big") + numbers + bytes(size)
	stream = stream.ljust(blocks * room, b"\0")
	image = b"BackUpRam Format" * 4 + bytes(BLOCK)
	for i in range(blocks):
		image += (0x80000000 if i == 0 else 0).to_bytes(4, "big") + stream[i * room:(i + 1) * room]
	image = image.ljust(BLOCKS * BLOCK, b"\0")
	wide = bytearray(2 * len(image))
	wide[1::2] = image
	return bytes(wide)


def full_backup():
	blocks = BLOCKS - 2
	return backup(b"FILLER", blocks * (BLOCK - 4) - 30 - 2 * blocks)


def frame_hash(path):
	"""--frame-hashes's number of a PNG: FNV-1a 32 of its RGBA."""
	_, _, rgba = framecheck.read_rgba(str(path))
	value = 0x811C9DC5
	for byte in bytes(rgba):
		value = ((value ^ byte) * 0x01000193) & 0xFFFFFFFF
	return "%08x" % value


def damaged(cue, folder, case):
	"""A copy of the disc with its level's name or its level changed."""
	folder.mkdir(parents=True)
	data = bytearray(cue.with_suffix(".iso").read_bytes())
	if case == "disc":
		wanted, there, new = LEVEL_NAME, 0, b"XEVEL.BIN;1"
	else:
		wanted, there, new = LEVEL_MARK, len(LEVEL_MARK) + 100, bytes([GAME_COLOURS])
	at = data.find(wanted)
	if at < 0:
		raise SystemExit(f"{cue}: {wanted} isn't in the image")
	while at >= 0:
		data[at + there:at + there + len(new)] = new
		at = data.find(wanted, at + 1)
	(folder / cue.with_suffix(".iso").name).write_bytes(data)
	shutil.copy(cue, folder / cue.name)
	return folder / cue.name


def prepare(build, disc, case, folder, undamaged=False, held=False, until=FRAMES):
	"""The disc, the memory and the pad of a case, made again: the disc's .cue, the pad's file and the emulator's options."""
	shutil.rmtree(folder, ignore_errors=True)
	folder.mkdir(parents=True)
	cue = build / "samples" / "notices" / f"{disc}.cue"
	wrong = "right" if undamaged else case
	if wrong in ("disc", "error"):
		cue = damaged(cue, folder / "disc", wrong)
	extra = ["--cart", "none" if wrong == "cartridge" else "ram-4m"]
	if wrong == "unformatted":
		extra += ["--unformatted"]
	elif wrong in ("full", "size"):
		image = folder / "backup.bup"
		image.write_bytes(full_backup() if wrong == "full" else backup(SAVE_NAME, 1000))
		extra += ["--backup", image]
	presses = [(HELD_FROM, PAD_A)] + ([] if held else [(HELD_UNTIL, 0xFF), (PRESSED, PAD_A), (RELEASED, 0xFF)])
	steps = [{"frame": frame, "set": {"peripheral1": "pad", "pad1a": value, "pad1b": 0xFF}} for frame, value in presses if frame < until]
	(folder / "input.json").write_text(json.dumps(steps), encoding="utf-8")
	return cue, folder / "input.json", extra


def emulate(run, name, cue, frames, png, pad, dump, extra):
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, pad, dump, extra)
	if code != 0:
		raise SystemExit(f"{name}: the emulator ended with {code}\n" + "\n".join(lines[-5:]) + stderr[-800:])


def run_case(run, build, disc, case, out, **options):
	"""Runs it; the frames' hashes, what the reads' check left out, and the case's folder."""
	folder = out / f"{disc}_{case}"
	cue, pad, extra = prepare(build, disc, case, folder, **options)
	hashes, reads = folder / "hashes.txt", folder / "reads.txt"
	emulate(run, f"{disc} {case}", cue, FRAMES, folder / "frame.png", pad, folder / "dump",
		extra + ["--frame-hashes", hashes, "--vdp2-reads", reads])
	frames = {int(f[0]): f[1].lower() for f in (line.split() for line in hashes.read_text().splitlines()) if len(f) >= 2}
	left = [line for line in reads.read_text().splitlines() if "left-out" in line and int(line.split()[0]) >= UP_FROM]
	return frames, left, folder


def accept(run, build, disc, case, out):
	"""The picture of a case once its screen is up, as the expected one."""
	cue, pad, extra = prepare(build, disc, case, out / f"{disc}_{case}", until=UP_FROM)
	emulate(run, f"{disc} {case}", cue, UP_FROM + 10, EXPECTED / f"{disc}_{case}.png", pad, None, extra)


def judge(disc, case, frames, left, folder, right, expected):
	"""What isn't as it must be. right: the frames and the folder of the run with nothing wrong; expected: every screen's hash."""
	bad = []
	game = right[0][FRAMES - 1]
	last = max(frames)
	if left:
		bad.append(f"{len(left)} reads left out, as {left[0]}")
	if case == "right":
		if any(value in expected.values() for value in frames.values()):
			bad.append("a notice was shown")
		if any(frames[f] != game for f in range(UP_FROM, last + 1)):
			bad.append("the game's picture changed by itself")
		return bad
	until = RELEASED if case in WAITING else last + 1
	if expected[case] not in [frames[f] for f in range(UP_FROM, until)]:
		bad.append("the expected picture is in none of its frames")
	gone = [f for f in range(UP_FROM, until) if frames[f] == game]
	if gone:
		bad.append(f"the game is there at frame {gone[0]}, before A was pressed and let go")
	if case in WAITING:
		late = [f for f in range(BACK_FROM, last + 1) if frames[f] != game]
		if late:
			bad.append(f"the game's picture isn't back: {len(late)} frames, from {late[0]}")
		for name in GIVEN_BACK:
			if (folder / "dump" / name).read_bytes() != (right[1] / "dump" / name).read_bytes():
				bad.append(f"{name} isn't as with nothing wrong")
	return bad


def main():
	parser = argparse.ArgumentParser(description="The screens every game needs, each provoked for real (#1095).")
	parser.add_argument("build", type=Path)
	parser.add_argument("--case", action="append", choices=CASES)
	parser.add_argument("--disc", choices=DISCS)
	parser.add_argument("--jobs", type=int, default=2)
	parser.add_argument("--out", type=Path)
	parser.add_argument("--accept", action="store_true")
	parser.add_argument("--control", action="store_true")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	if run.kind != "native":
		print("notices: --cart and --backup are the native emulator's: skipped")
		return 0
	discs = [args.disc] if args.disc else DISCS
	cases = ["right"] + [c for c in (args.case or CASES) if c != "right"]
	out = args.out or Path(tempfile.mkdtemp(prefix="notices-"))
	build = args.build.resolve()
	if args.accept:
		EXPECTED.mkdir(exist_ok=True)
		with ThreadPoolExecutor(args.jobs) as pool:
			list(pool.map(lambda j: accept(run, build, *j, out / "accept"), [(d, c) for d in discs for c in cases if c != "right"]))
		print("notices: written in", EXPECTED, "- look at them")
		return 0

	jobs = [(d, c, {"undamaged": args.control}) for d in discs for c in cases]
	if args.control:
		jobs += [(d, "full", {"held": True}) for d in discs]
	with ThreadPoolExecutor(args.jobs) as pool:
		done = list(pool.map(lambda j: run_case(run, build, j[0], j[1], out / ("held" if j[2].get("held") else "all"), **j[2]), jobs))

	failed = 0
	for disc in discs:
		expected = {c: frame_hash(EXPECTED / f"{disc}_{c}.png") for c in CASES if c != "right"}
		mine = [(j, r) for j, r in zip(jobs, done) if j[0] == disc]
		right = next((r[0], r[2]) for j, r in mine if j[1] == "right")
		for (_, case, options), (frames, left, folder) in mine:
			bad = judge(disc, case, frames, left, folder, right, expected)
			must_fail = args.control and case != "right"
			failed += (not bad) if must_fail else bool(bad)
			name = f"{disc} {case}" + (" with A never let go" if options.get("held") else " with nothing damaged" if must_fail else "")
			print("%s %s%s" % ("ok  " if bool(bad) == must_fail else "FAIL", name, ": " + "; ".join(bad) if bad else ""))
	print("notices: %s" % (f"FAILED, {failed}" if failed else "the controls fail, as they must" if args.control else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
