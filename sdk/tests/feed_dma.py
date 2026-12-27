#!/usr/bin/env python3
"""
Name:         feed_dma.py
Description:  Builds sdk/tests/feed_dma, runs its disc in the native emulator and checks a feed's samples written by the
              SCU's DMA against the CPU's (#1070): the same bytes in the ring, the DMA where it can be and the CPU where
              it can't, and what the master has left of a field with each.
Version:      0.1.1
Created:      26-12-2026
Modified:     26-12-2026
              27-12-2026 (0.1.1: the disc's own page, for a console, must agree)
Author:       Sebastian Toyos

The reference is worked out here: the sound is an LCG's samples, the disc reads the ring's blocks back from sound RAM and
leaves their hash, and this script hashes the samples that belong in them. How many of them the DMA must have written
comes from scsp.h's words on scsp_sound_feed_dma_set(): none with level 0 in use, from an interrupt handler or from work
RAM-L, and otherwise each run of 64 samples or more, within a block, whose memory and place in the ring are both on an
even word or both on an odd one, up to the DMA's table of 8.

The timed cases play the sound at 44.1 kHz, a piece a field, with a VDP1 list of 8 KB by vdp1_sync_cmdt_put() and 8 KB to
VDP2 VRAM by vdp_dma_enqueue() in the same field. The master's time is what an idle loop has fewer rounds of than in the
case that writes nothing. //? The native gives the SCU's DMA the bus with no wait of the master's, and level 0 a cycle a
write; neither is measured on the console, so these times are the native's and not a reason to have the DMA on.

    py sdk/tests/feed_dma.py <repository's build of the sdk> [--control short|always] [the emulator's options,
        framecheck.py's] [--keep <folder>]

    --control short    each of the DMA's transfers ends a longword early: the ring must differ
    --control always   the DMA with no look at the level, at the interrupts or at which word of a longword the samples
                       begin on: those cases must fail. Work RAM-L stays the CPU's: with it by the DMA too the disc
                       went no further than that case on the native
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck

# The disc's program starts by frame 860 and is done, its page too, by frame 4,200 or so.
FRAMES = 5000
BLOCK = 4096
TABLE = 8
RUN_MIN = 64
# An NTSC field's cycles of the SH-2 at 320 dots: 263 lines of 427 dots, 4 cycles a dot (ST-058-R2's clock, 26.8741 MHz).
FIELD_CYCLES = 263 * 427 * 4
CONTROLS = {
	"short": ((re.compile(r"\.len = body \* WORD_SIZE,"), ".len = body * WORD_SIZE - 4,"),),
	"always": ((re.compile(r"(static bool\n_dma_free\(void\)\n\{\n)"), r"\1\treturn true;\n"),
		(re.compile(r"!_dma_started && scu_dma_level_unused_get\(\) == DMA_LEVEL;"), "true;"),
		(re.compile(r"\(\(address \^ from\) & LONG_MASK\) != 0 \|\|"), "")),
}
# The cases each control must fail, by how they write: all with the DMA on.
CONTROL_FAILS = {"short": ("HOW_PLAIN", "HOW_RIGHT_ODD", "HOW_TIMED"),
	"always": ("HOW_BUSY", "HOW_HANDLER", "HOW_ODD")}
FEED_INCLUDE = '#include "scsp-internal.h"'


def read_header(path):
	"""The header's numbers, without their FD_."""
	text = path.read_text(encoding="utf-8")
	return {name: int(value, 0) for name, value in re.findall(r"^#define\s+FD_(\w+)\s+(\w+?)(?:UL)?$", text, re.M)}


def read_cache(cache):
	entries = {}
	for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
		if not line.startswith(("#", "//")) and "=" in line and ":" in line.split("=", 1)[0]:
			name, value = line.split("=", 1)
			entries[name.split(":", 1)[0]] = value
	return entries


def feed_changed(sdk, folder, changes):
	"""scsp_feed.c with a control's changes, each of a text that is there once."""
	source = sdk / "janus" / "libjanus" / "scu" / "bus" / "b" / "scsp" / "scsp_feed.c"
	text = source.read_text(encoding="utf-8")
	for what, change in changes:
		text, count = what.subn(change, text)
		if count != 1:
			raise RuntimeError(f"scsp_feed.c doesn't have {what.pattern!r} once")
	if text.count(FEED_INCLUDE) != 1:
		raise RuntimeError(f"scsp_feed.c doesn't have {FEED_INCLUDE} once")
	text = text.replace(FEED_INCLUDE, f'#include "{(source.parent / "scsp-internal.h").as_posix()}"')
	folder.mkdir(parents=True, exist_ok=True)
	(folder / "scsp_feed.c").write_text(text, encoding="utf-8", newline="\n")
	return folder / "scsp_feed.c"


def sound(h):
	"""Each channel's samples, 16 bits."""
	sides = []
	for seed in (h["SEED_LEFT"], h["SEED_RIGHT"]):
		x, side = seed, []
		for _ in range(h["SOURCE"]):
			x = (x * h["LCG_MUL"] + h["LCG_ADD"]) & 0xFFFFFFFF
			side.append(x >> 16)
		sides.append(side)
	return sides


def ring_hash(h, side, shift, blocks):
	"""The hash of that many blocks of a channel, a longword at a time, played round from its sample shift."""
	size, value = h["SOURCE"], h["FNV_OFFSET"]
	lap = [side[i % size] for i in range(shift, size + shift)]
	longs = [(lap[i] << 16) | lap[i + 1] for i in range(0, size, 2)]
	for n in range(blocks * BLOCK // 2):
		value = ((value ^ longs[n % len(longs)]) * h["FNV_PRIME"]) & 0xFFFFFFFF
	return value


def shifts(h, how):
	"""The sample each channel begins at."""
	return {h["HOW_ODD"]: (1, 1), h["HOW_RIGHT_ODD"]: (0, 1)}.get(how, (0, 0))


def dma_expected(h, channels, dma, piece, how, total):
	"""The first channel's samples the DMA must have written when the ring is filled a piece at a time."""
	if not dma or how in (h["HOW_BUSY"], h["HOW_HANDLER"], h["HOW_LWRAM"]):
		return 0
	shift, at, samples = shifts(h, how), 0, 0
	while at < total:
		end, entries = min(at + piece, total), 0
		while at < end:
			run = min(end - at, BLOCK - at % BLOCK)
			for c in range(channels):
				# The sound's length is even, so its place in memory is as even as its place in the ring, but for the shift.
				if run >= RUN_MIN and shift[c] == 0 and entries < TABLE:
					entries += 1
					samples += run if c == 0 else 0
			at += run
	return samples


def case_name(h, words):
	hows = {v: k[4:].lower().replace("_", " ") for k, v in h.items() if k.startswith("HOW_")}
	return "%s, %s, pieces of %d, %s" % ("stereo" if words[h["C_CHANNELS"]] == 2 else "mono",
		"DMA" if words[h["C_DMA"]] else "CPU", words[h["C_PIECE"]], hows[words[h["C_HOW"]]])


def check_case(h, sides, words):
	"""What is wrong with a case, a list."""
	channels, dma, piece, how = (words[h[w]] for w in ("C_CHANNELS", "C_DMA", "C_PIECE", "C_HOW"))
	fails, ring = [], h["BLOCKS"] * BLOCK
	if words[h["C_FAILED"]]:
		fails.append(f"main.c:{words[h['C_FAILED']]} failed")
	if words[h["C_MISSED"]]:
		fails.append(f"{words[h['C_MISSED']]} blocks were gone before they were read back")
	if how == h["HOW_NONE"]:
		return fails
	written = words[h["C_DMA_SAMPLES"]]
	if how == h["HOW_STOP"]:
		if written != TABLE // channels * BLOCK:
			fails.append(f"the DMA took {written} samples of the ring's {ring}")
		return fails
	seen = words[h["C_SEEN"]]
	if how in (h["HOW_TIMED"], h["HOW_TIMED_AFTER"]):
		if seen < (h["FIELDS"] * h["PIECE"]) // BLOCK:
			fails.append(f"{seen} blocks were read back")
		if words[h["C_UNDERRUNS"]]:
			fails.append(f"{words[h['C_UNDERRUNS']]} underruns")
		# The feed first in the field finds the level free, so all goes by the DMA but the runs too short for it, where a
		# piece crosses a block. After the VDP1's list it depends on how long that one takes.
		sent = (h["AHEAD_PIECES"] + h["FIELDS"]) * piece
		if how == h["HOW_TIMED"] and not (0.97 * sent if dma else 0) <= written <= (sent if dma else 0):
			fails.append(f"the DMA wrote {written} samples of {sent}")
	else:
		if seen != h["BLOCKS"]:
			fails.append(f"{seen} blocks were read back, not {h['BLOCKS']}")
		expected = dma_expected(h, channels, dma, piece, how, ring)
		if written != expected:
			fails.append(f"the DMA wrote {written} samples, not {expected}")
	for c in range(channels):
		want = ring_hash(h, sides[c], shifts(h, how)[c], seen)
		if words[h["C_HASH"] + c] != want:
			fails.append(f"channel {c}: the {seen} blocks hash to {words[h['C_HASH'] + c]:08X}, not {want:08X}")
		# LEA's is the ring's first, the last the writer put there: the sound's first, since the ring is a lap of it.
		first = sides[c][shifts(h, how)[c]]
		if words[h["C_LEA"] + c] != first:
			fails.append(f"channel {c}: {words[h['C_LEA'] + c]:04X} at LEA, not {first:04X}")
	return fails


def times_print(h, cases, bare):
	"""What each timed case takes of the master, from the rounds its idle loop has fewer than with nothing written; a
	round's cycles from a field with nothing else in it."""
	none = next((w for w in cases if w[h["C_HOW"]] == h["HOW_NONE"]), None)
	if none is None or not none[h["C_FIELDS"]]:
		return
	rest = none[h["C_ROUNDS"]] / none[h["C_FIELDS"]]
	cycles = FIELD_CYCLES / bare
	print(f"the idle loop: {bare} rounds in a bare field, {cycles:.2f} cycles each; {rest:.0f} with the uploads, "
		f"{(bare - rest) * cycles:.0f} cycles")
	for words in cases:
		if words[h["C_HOW"]] not in (h["HOW_TIMED"], h["HOW_TIMED_AFTER"]):
			continue
		rounds = words[h["C_ROUNDS"]] / words[h["C_FIELDS"]]
		print(f"  {case_name(h, words)}: {(rest - rounds) * cycles:.0f} cycles of the master a field, "
			f"{100 * (rest - rounds) / bare:.2f}%; {words[h['C_WRITE_US']] / h['FIELDS']:.0f}"
			f" us a call; {words[h['C_DMA_SAMPLES']]} samples a channel by the DMA")


def main():
	parser = argparse.ArgumentParser(description="A feed's samples by the SCU's DMA (#1070) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", choices=sorted(CONTROLS), help="a libjanus with the DMA wrong, which must fail")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"feed_dma: {e}")
		return 2
	print(f"emulator: {run}")

	entries = read_cache(Path(args.build).resolve() / "CMakeCache.txt")
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "feed_dma"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	base = Path(args.keep).resolve() if args.keep else Path(tempfile.mkdtemp(prefix="janus-feed-dma-"))
	base.mkdir(parents=True, exist_ok=True)
	configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
		"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
		"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
	for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
			"SATURN_M68K_TOOLCHAIN"):
		if entries.get(name):
			configure.append(f"-D{name}={entries[name]}")
	if args.control:
		# Its own Janus: janus_args' has no way to say that a source is another one.
		configure.append(f"-DFEED_DMA_FEED={feed_changed(sdk, base / 'feed', CONTROLS[args.control]).as_posix()}")
	else:
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
	for cmd in (configure, [cmake, "--build", str(base / "build"), "--target", "feed_dma_disc"]):
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

	out = base / "run"
	out.mkdir(exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, base / "build" / "feed_dma.cue", FRAMES, out / "frame.png", None,
		out / "dump")
	if code not in (0, 1):
		print("\n".join(lines) + f"\nfeed_dma: the emulator's exit {code}: {stderr[-1000:]}")
		return 1
	h = read_header(project / "feed_dma_test.h")
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()

	def word(n):
		return int.from_bytes(vram[h["RECORD_OFFSET"] + 4 * n:][:4], "big")

	if word(h["W_MAGIC"]) != h["MAGIC"]:
		print(f"FAIL feed_dma: no record in {FRAMES} frames")
		return 1
	cases = [[word(h["W_CASE"] + i * h["CASE_WORDS"] + w) for w in range(h["CASE_WORDS"])] for i in range(word(h["W_CASES"]))]
	bad, failed = 0, set()
	if word(h["W_DONE"]) != h["DONE"]:
		print(f"FAIL feed_dma: not done in {FRAMES} frames, after {len(cases)} cases")
		bad += 1
	sides = sound(h)
	for words in cases:
		fails = check_case(h, sides, words)
		print(f"{'FAIL' if fails else 'ok  '} {case_name(h, words)}: "
			+ ("; ".join(fails) if fails else f"{words[h['C_SEEN']]} blocks, {words[h['C_DMA_SAMPLES']]} samples by the DMA"))
		bad += bool(fails)
		if fails:
			failed.add((words[h["C_HOW"]], words[h["C_PIECE"]]))
	times_print(h, cases, word(h["W_BARE"]))
	# The disc's own judgement, which is all a console shows: the back screen's green or red. The control "always" hangs in
	# the last case and draws none.
	back = int.from_bytes(vram[h["BACK_SCREEN_OFFSET"]:][:2], "big")
	if word(h["W_DONE"]) == h["DONE"] and back != h["BACK_WRONG" if bad else "BACK_RIGHT"]:
		print(f"FAIL the disc's page: its back screen is {back:04X} with {bad} cases wrong here")
		return 1
	if args.control:
		missed = [name for name in CONTROL_FAILS[args.control] if (h[name], h["PIECE"]) not in failed]
		print(f"feed_dma: the control {args.control} " + (f"passed {', '.join(missed)}: FAIL" if missed else
			f"fails in {bad} cases, as it must"))
		return 1 if missed else 0
	print(f"feed_dma: {'FAIL' if bad else 'passed'}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
