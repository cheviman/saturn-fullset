#!/usr/bin/env python3
"""
Name:         dma_list.py
Description:  The test of Janus's frame transfer list and libsgl's slTransferEntry (#788), and of Janus's direct copy,
              the list's longest transfer, the queue's refusals and allocators (#795-#797, #800), and of the
              library's callers of a full list and the level scu_dma_level_unused_get gives (#823, #824, #828), and of
              copies started from main code on the levels the V-blank-in uses (#838), and of a level's end request
              taken after its next transfer started (#851): builds sdk/tests/dma_list's
              discs against a reference build of the SDK, runs them on the native emulator and
              reads their debug log.
Version:      0.6.2
Created:      14-12-2026
Modified:     21-12-2026 (0.6.2: dma_stale's pending shown, not judged, #863),
              21-12-2026 (0.6.1: dma_stale's frames for stale.c 0.3.0, #863),
              16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
              15-12-2026 (0.2.1: NATIVE_GAPS gone, the native writes the 2-byte step into work RAM-H as the
              console since #785; 0.2.0: the dma_direct discs, #795-#797, #800)
              15-12-2026 (0.3.0: vdp_dma_enqueue's answer for a list without room, dma_direct_enqueue_old, #809)
              16-12-2026 (0.4.0: the dma_callers, dma_text and dma_level discs, #823, #824, #828)
              17-12-2026 (0.4.1: main's 0.3.1 merged, frames counted from power on, #832)
              16-12-2026 (0.5.0: the dma_race discs, #838; --disc)
              17-12-2026 (0.5.1: 0.4.1 and 0.5.0 joined in round sdk01-r10; dma_race's frames checked against
              #832's boot)
              17-12-2026 (0.6.0: the dma_stale discs, #851)
Author:       Sebastian Toyos

The discs (dma_list/CMakeLists.txt):
    dma_list: the list given room for 20, two frames of 20 copies into VDP2 VRAM and into work RAM-H, counts 1 to 8
    and 12, each copy's write step from its destination, a count of 0 and a 21st call refused (main.c). Every check
    must pass.
    dma_list_stride4, a control: the same copies with the 4-byte step for all of them. The B-bus takes 16 bits a
    write and adds the step after each one (SCU User's Manual, p. 43, Figure 2.10 p. 26), so the copies of more than
    2 bytes into VDP2 VRAM must fail, and only those.
    dma_list_stride2, a control: the 2-byte step for all of them, SGL's (D2AD 0101). On the console the copies of
    more than 4 bytes into work RAM-H don't arrive whole (spec/sgl/system.md, slTransferEntry), nor on the native
    since #785.
    sgl_transfer: libsgl's slTransferEntry, true for 20 calls, false for two counts of 0 and for the 21st call,
    which write nothing, the 20 copies after slSynch, and SGL's 2-byte step, libsgl's SGL exception (sgl.c). With
    that step the copies of more than 4 bytes into work RAM-H fail on the console, and on the native since #785.
    sgl_transfer_control, a control: Janus's list given its own settings back after slInitSystem, room for 21 and
    each copy's step from its destination: "call 21" and "step" must fail, and only they.
    dma_direct: Janus's direct copy, scu_dma_transfer, into VDP2 VRAM and into work RAM-H, counts 1 to 8, 12 and 16
    (#795); one transfer of 7104 bytes through the frame's list, and the same count direct on level 1, which moves
    3008 (#796); a queue's refusals past 100000H (#797) and its allocators (#800); and vdp_dma_enqueue's answer for
    the frame's list full or without room for a split copy's every transfer (#809) (direct.c). Every check must pass.
    dma_direct_stride2, a control: scu_dma_transfer before #795, the 2-byte step for every destination. On the
    console the copies of more than 4 bytes into work RAM-H don't arrive whole, nor on the native since #785.
    dma_direct_stride4, a control: the 4-byte step for every destination: the copies of more than 2 bytes into VDP2
    VRAM must fail, and only those.
    dma_direct_enqueue_old, a control: vdp_dma_enqueue as it was before #809, a refused part dropped and nothing
    returned: the refusals of a full list, of a split copy without room for both of its transfers and of a huge one
    must fail, as must the split copy queued after its own first half is already in the list, and only those.
    dma_callers: a window's line table, the back screen's and line colour's tables and dbgio's text refused by a full
    list are sent by a later call (#823) (callers.c).
    dma_callers_old, a control: window.c and dbgio's vdp2.c as before: "window: sent later" and "dbgio: sent later"
    must fail, and only those.
    dma_text: text_vdp1_load on a list with room for one of its two loads queues neither and keeps nothing; with room
    for both, both (#824) (text_load.c).
    dma_text_old, a control: text.c as before: "text: refused, nothing queued" must fail, and only that.
    dma_level: scu_dma_level_unused_get gives the first level idle in its flag and in DSTA, -1 when none is, and
    libmic3d's gst_put takes the free level while level 0 runs, a long put waiting for level 0 (#828) (level.c).
    dma_level_old, a control: the function as before, a busy level or -1: its checks of an idle or a running level
    and the put that leaves level 0 copying must fail.
    dma_level_held: gst_put's start held over a V-blank-in, which runs the frame's list on level 1: the put arrives.
    dma_level_unmasked, a control: the same without gst_put's interrupt mask: "gst: held put arrives" must fail.
    dma_race: copies started from main code on levels 0, 1 and 2, and through liblayer2d's send on level 1, each
    start held over a V-blank-in that sets levels 1 and 2 up for the frame's list and VDP2's registers, 600 fields a
    level; and a long copy on levels 1 and 2 the V-blank-in finds running and waits for (#838) (race.c). Every copy
    and every field's frame list copy must arrive.
    dma_race_old, a control: scu_dma_transfer and liblayer2d's send as they were at e5ddb5f8, started unmasked
    (old_scu_dma_race.c, old_draw_list_work_bus.c): "race level 1", "race level 2" and "draw_list level 1" must
    fail, and only those.
    dma_stale: on each level, 200 passes of a short copy whose end request stands behind SR's mask while a 2 KB copy
    starts on the same level; let in, the wait for the level must return at the long copy's end and its callback
    run once, after it (#851) (stale.c). Every check must pass.
    dma_stale_old, a control: the level handlers as they were at da3bd122 (old_scu_dma_stale.c), which take the
    short copy's end as the long one's: "stale level 0", "stale level 1" and "stale level 2" must fail, and only
    those. Whether IST showed the first end is shown ("info ... pending"), not judged: the console never shows it (#863).

Each disc writes "start <disc>", then "ok <check>" or "bad <check> <field>=<value>..." for each check, then
"end <bad lines>".

    py sdk/tests/dma_list.py <reference> [--keep FOLDER] [--disc DISC]... [emulator options]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "dma_list"

# The frames each disc runs: the SDK's discs reach main near frame 855 (sgl_system.py)
FRAMES = 1380
# The disc names, in the order the discs are run
DISCS = ("dma_list", "dma_list_stride4", "dma_list_stride2", "sgl_transfer", "sgl_transfer_control",
	"dma_direct", "dma_direct_stride4", "dma_direct_stride2", "dma_direct_enqueue_old", "dma_callers",
	"dma_callers_old", "dma_text", "dma_text_old", "dma_level", "dma_level_old", "dma_level_held",
	"dma_level_unmasked", "dma_race", "dma_race_old", "dma_stale", "dma_stale_old")
# The discs that run longer than FRAMES: race.c's two waits of 60 fields and four races of 600 took 3002 fields after
# its main started, near frame 900 on the ODE's boot (its "info" lines, sdk01-r10, 16-12-2026); #832's console drive
# starts the discs 180 frames later, so they end near frame 4080
# stale.c's 600 passes take two fields each since 0.3.0 (the callback read again a field later, #863) and its 60
# control passes one: its main starts near frame 1035 with #832's boot, so it ends near 2300
FRAMES_OF = {"dma_race": 4400, "dma_race_old": 4400, "dma_stale": 3200, "dma_stale_old": 3200}
COUNTS = (1, 2, 3, 4, 5, 6, 7, 8, 12)
# direct.c's counts, each copied once into VDP2 VRAM ("v2 <count>") and once into work RAM-H ("wh <count>")
DIRECT_COUNTS = (1, 2, 3, 4, 5, 6, 7, 8, 12, 16)
FRAMES_CHECKED = (1, 2)
# sgl.c's 20 copies: copy n (from 1) goes into work RAM-H when n is even, with COUNTS[(n - 1) % 9] bytes
SGL_COPIES = 20
# The copies of more than 4 bytes into work RAM-H, with SGL's 2-byte step: on the console the bytes past the fourth
# land over the first four (spec/sgl/system.md, slTransferEntry, "Counts and addresses are not checked")
SGL_WH_STEP2 = frozenset(f"copy {n}" for n in range(1, SGL_COPIES + 1)
	if n % 2 == 0 and COUNTS[(n - 1) % len(COUNTS)] > 4)
# The checks each disc must report bad: an empty set is a disc that must pass every check
EXPECTED_BAD = {
	"dma_list": frozenset(),
	# The 4-byte step on the B-bus: a word written, the address on 4 bytes, so a copy of 3 bytes or more leaves a
	# hole; the two fill copies are 4 bytes into VDP2 VRAM too
	"dma_list_stride4": frozenset([f"frame{f} v2 {c}" for f in FRAMES_CHECKED for c in COUNTS if c > 2]
		+ [f"frame{f} fill {n}" for f in FRAMES_CHECKED for n in (1, 2)]),
	# The 2-byte step into work RAM-H, on the console: the bytes past the fourth land over the first four
	# (spec/sgl/system.md, slTransferEntry, "Counts and addresses are not checked")
	"dma_list_stride2": frozenset(f"frame{f} wh {c}" for f in FRAMES_CHECKED for c in COUNTS if c > 4),
	"sgl_transfer": SGL_WH_STEP2,
	# The control: with room for 21 the 21st call is taken, and the step is Janus's own, so the copies arrive whole
	"sgl_transfer_control": frozenset({"call 21", "step"}),
	"dma_direct": frozenset(),
	# The 4-byte step on the B-bus, as dma_list_stride4's: a copy of 3 bytes or more into VDP2 VRAM leaves a hole
	"dma_direct_stride4": frozenset(f"v2 {c}" for c in DIRECT_COUNTS if c > 2),
	# The 2-byte step into work RAM-H, on the console: the bytes past the fourth land over the first four
	"dma_direct_stride2": frozenset(f"wh {c}" for c in DIRECT_COUNTS if c > 4),
	# vdp_dma_enqueue before #809: it drops what it can't queue and returns nothing. The split copy refused in part
	# leaves its first transfer in the list, so the "queued" one after it adds one request, not two
	"dma_direct_enqueue_old": frozenset({"full: refused", "split: refused", "split: queued", "huge: refused"}),
	"dma_callers": frozenset(),
	# The answer of the queue taken as yes: the window's table and dbgio's text are forgotten
	"dma_callers_old": frozenset({"window: sent later", "dbgio: sent later"}),
	"dma_text": frozenset(),
	# No room asked for two loads: the glyphs' copy stays queued when the palette's is refused
	"dma_text_old": frozenset({"text: refused, nothing queued"}),
	"dma_level": frozenset(),
	# scu_dma_level_unused_get as before: -1 for idle levels, a busy level for one DSTA alone knows
	"dma_level_old": frozenset({"level: all idle", "level: 0 running, takes 1", "level: 0 ended, takes 0",
		"level: 0 past the library, takes 1", "level: all stopped, takes 0", "gst: put leaves level 0 copying"}),
	"dma_level_held": frozenset(),
	# The V-blank-in's frame list replaces the registers of a put started unmasked, which then doesn't arrive
	"dma_level_unmasked": frozenset({"gst: held put arrives"}),
	"dma_race": frozenset(),
	# A V-blank-in between the registers and the start sets the level up for its own transfer, which the start
	# starts again: the copy on level 1 or 2 doesn't arrive. Level 0 isn't the V-blank-in's
	"dma_race_old": frozenset({"race level 1", "race level 2", "draw_list level 1"}),
	"dma_stale": frozenset(),
	# The short copy's end request, let in while the long copy runs, sets the level idle and calls the long copy's
	# callback: the wait returns before its end
	"dma_stale_old": frozenset({"stale level 0", "stale level 1", "stale level 2"}),
}


def read_log(path):
	"""The debug log's lines."""
	return path.read_bytes().decode("ascii", errors="replace").splitlines()


def parse(lines):
	"""The log's lines: (started, oks, bads, end). Lines that match none of the forms are ignored."""
	started = False
	oks = set()
	bads = {}
	end = None
	for line in lines:
		words = line.split()
		if not words:
			continue
		if words[0] == "start":
			started = True
		elif words[0] == "ok":
			oks.add(line[len("ok "):].strip())
		elif words[0] == "bad":
			rest = words[1:]
			i = 0
			while i < len(rest) and "=" not in rest[i]:
				i += 1
			name = " ".join(rest[:i])
			detail = " ".join(rest[i:])
			bads[name] = detail
		elif words[0] == "end":
			try:
				end = int(words[1])
			except (IndexError, ValueError):
				pass
	return started, oks, bads, end


def check_disc(run, base, disc):
	"""Runs a disc. Returns the list of problems, empty when the disc says what it must."""
	folder = base / ("run-" + disc)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)
	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"{disc}.cue", FRAMES_OF.get(disc, FRAMES),
		folder / "frame.png", extra_args=["--mednafen-debug", str(log)])
	if code != 0:
		return [f"emulator exit {code}: {lines[-1] if lines else 'no frame'}"]
	if not log.is_file():
		return ["no debug log"]
	started, oks, bads, end = parse(read_log(log))
	if not started:
		return ["the program never started"]
	if end is None:
		return ["no end line: the program stopped before its checks' end"]
	expected = EXPECTED_BAD[disc]
	problems = []
	for name in bads:
		if name not in expected:
			problems.append(f"{name}: {bads[name]}")
	for name in expected:
		if name not in bads:
			problems.append(f"{name}: ok, where the control must fail")
	if end != len(bads):
		problems.append(f"end says {end} bad, the log has {len(bads)}")
	if expected and not problems:
		print(f"control {disc}: fails as it must ({len(bads)} checks)")
	return problems


def main():
	parser = argparse.ArgumentParser(description="The test of the frame transfer list and slTransferEntry (#788).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--disc", action="append", choices=DISCS, metavar="DISC",
		help="run only this disc (repeatable): a join runs the discs its round changed")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"dma_list: {e}")
		return 2
	if run.kind != "native":
		print("dma_list: the native emulator is required (--mednafen-debug)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"]).resolve()
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-dma-list-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []

	try:
		configure = [cmake, "-S", PROJECT, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (--sdk does, #622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", base / "build"]):
			r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {buildlog.command_failure([str(c) for c in cmd], r)}")
				return 1

		for disc in (args.disc or DISCS):
			problems = check_disc(run, base, disc)
			failures.extend(f"{disc}: {p}" for p in problems)
			if not problems:
				print(f"ok   {disc}")
	except (RuntimeError, OSError, ValueError, buildtree.JanusError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f"FAIL: {f}")
	print("ok" if not failures else f"FAIL {len(failures)}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
