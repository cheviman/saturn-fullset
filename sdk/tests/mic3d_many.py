#!/usr/bin/env python3
"""
Name:         mic3d_many.py
Description:  Runs mic3d_many's discs (mic3d_many/main.c, render_meshes_xform, #1125, and render_meshes_post, #1140) one
              at a time and checks them.
              Every mode of a disc must draw the same list: byte for byte in VDP1 VRAM and by what the VDP1 takes of it,
              but with render_guard_set's limit, where the bytes of a cut face's quads depend on who cut them (#1124)
              and only what is drawn is compared. In the timed disc whole meshes to the slave must take the master less
              time than the master alone and than the best split of a mesh from any number of points on, in every camera
              place, with the master alone timed twice as the control. The two controls, a batch.c with a line changed,
              must draw another list. A posted list must leave the same bytes as the master alone in every scene (but the guard's, where
              the master alone run twice already leaves others), and so must the modes where the master takes meshes at the wait
              (#1158),
              and a call of libmic3d's while one is posted must stop on the assert that names it. The times are the
              emulator's: a console's are still to be measured.
Version:      0.3.0
Created:      28-12-2026
Modified:     29-12-2026 (0.3.0: the meshes taken at the wait, #1158);
              29-12-2026 (0.2.0: the posted list, #1140)
Author:       Sebastian Toyos

    py sdk/tests/mic3d_many.py BUILD_DIR [--out DIR] [framecheck's emulator options]

BUILD_DIR holds the mic3d_many*.cue discs.
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import framecheck

# A disc's figures come about frame 1400 from power on: the program starts about 855 (#832).
FRAMES = 4500
# main.c's modes
MODES = ("alone", "split 0", "split 15", "split 25", "split 35", "whole", "alone 2", "posted", "take 0", "take 10", "take 40")
ALONE, WHOLE, AGAIN, POSTED, TAKE = 0, 5, 6, 7, 8
# The modes that post the list: the first waits for a slave that has ended, the others take meshes
POSTS = range(POSTED, len(MODES))
SPLITS = range(1, 5)
CHECKS = ("mic3d_many", "mic3d_many_light", "mic3d_many_cue", "mic3d_many_guard", "mic3d_many_pieces")
BYTES_APART = ("mic3d_many_guard",)
# Each control's line changes one mode's list
CONTROLS = {"mic3d_many_short": WHOLE, "mic3d_many_noredo": WHOLE, "mic3d_many_postshort": POSTED, "mic3d_many_takeshort": TAKE}
# The disc that calls libmic3d while a list is posted, and what its report must say
CALL = "mic3d_many_call"
CALL_WORDS = ("libmic3d is not called between render_meshes_post", "function: render_cull_set")
MODE = re.compile(r"^mode (\d+) master (\d+) slave (\d+) commands (\d+) bytes ([0-9A-F]{8}) drawn ([0-9A-F]{8})$")
PLACE = re.compile(r"^place (\d+) ([0-9 ]+)$")


def run_text(run, cue, out):
	out.mkdir(parents=True, exist_ok=True)
	sci = out / "sci.txt"
	code, lines, err = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png",
		extra_args=["--sci-out", str(sci), "--sci-until", "done"])
	if code != 0:
		sys.exit("%s: exit %d\n%s\n%s" % (cue.name, code, "\n".join(lines[-5:]), err[-2000:]))
	return bytes(int(l.split()[3], 16) for l in sci.read_text().splitlines() if l).decode("ascii", "replace")


def run_disc(run, cue, out):
	text = run_text(run, cue, out)
	modes, places, parts = {}, [], {}
	for line in text.splitlines():
		m = MODE.match(line)
		if m:
			modes[int(m[1])] = dict(master=int(m[2]), slave=int(m[3]), commands=int(m[4]), bytes=m[5], drawn=m[6])
		p = PLACE.match(line)
		if p:
			places.append([int(v) for v in p[2].split()])
		if line.startswith("parts "):
			values = [int(v) for v in line.split()[1:]]
			parts[values[0]] = values[1:]
	if len(modes) != len(MODES) or not places or "done" not in text:
		sys.exit("%s: no whole pass in %d frames:\n%s" % (cue.name, FRAMES, text[-1000:]))
	return modes, places, parts


def apart(modes, key):
	return sorted({m[key] for m in modes.values()})


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=Path, help="the folder with the discs")
	parser.add_argument("--out", type=Path, help="where the frames go (default: a new temporary folder)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	out = args.out or Path(tempfile.mkdtemp(prefix="mic3d_many_"))
	failures = []

	for name in CHECKS + tuple(CONTROLS):
		modes, places, parts = run_disc(run, args.build / (name + ".cue"), out / name)
		print("%s, the emulator's microseconds of the master (slave in ticks):" % name)
		for k, mode in enumerate(MODES):
			m = modes[k]
			print("  %-8s %6d %6d  %4d commands  bytes %s  drawn %s" % (mode, m["master"], m["slave"], m["commands"],
				m["bytes"], m["drawn"]))

		for k in POSTS:
			print("  %-8s post %d us, work %d, wait %d, render_end %d" % ((MODES[k],) + tuple(parts[k])))

		if name in CONTROLS:
			if modes[CONTROLS[name]]["drawn"] == modes[ALONE]["drawn"]:
				failures.append("%s: the control draws the master's list: the check can't see the change" % name)
			continue

		for k in POSTS:
			if modes[k]["commands"] != modes[ALONE]["commands"]:
				failures.append("%s: %s doesn't have the master's commands" % (name, MODES[k]))
			if name not in BYTES_APART and modes[k]["bytes"] != modes[ALONE]["bytes"]:
				failures.append("%s: %s doesn't leave the master's bytes" % (name, MODES[k]))
		# Waited for at once, the list is shared: the wait is well under the slave's time of the posted mode
		if name == "mic3d_many" and parts[TAKE][2] >= (parts[POSTED][1] * 3) // 4:
			failures.append("%s: waited for at once it takes %d us, the slave alone %d" % (name, parts[TAKE][2],
				parts[POSTED][1]))
		if len(apart(modes, "drawn")) != 1:
			failures.append("%s: the modes don't draw the same list" % name)
		if name not in BYTES_APART and len(apart(modes, "bytes")) != 1:
			failures.append("%s: the modes don't leave the same bytes in VDP1 VRAM" % name)

		if name != "mic3d_many":
			continue

		best = min(modes[k]["master"] for k in SPLITS)
		whole, alone, again = (modes[k]["master"] for k in (WHOLE, ALONE, AGAIN))
		print("  whole %d us against alone %d (%+.1f%%), best split %d (%+.1f%%), alone again %d (%+.1f%%)" % (whole,
			alone, 100 * (whole - alone) / alone, best, 100 * (whole - best) / best, again,
			100 * (again - alone) / alone))
		for p, us in enumerate(places):
			worst = min(us[ALONE], *(us[k] for k in SPLITS))
			if us[WHOLE] >= worst:
				failures.append("place %d: whole meshes take %d us, another way %d" % (p, us[WHOLE], worst))

	text = run_text(run, args.build / (CALL + ".cue"), out / CALL)
	if all(w in text for w in CALL_WORDS) and "done" not in text:
		print("%s stopped: %s" % (CALL, " ".join(text[text.index("Assertion"):].split())[:300]))
	else:
		failures.append("%s: no assert naming the call:\n%s" % (CALL, text[-600:]))

	print("frames in %s" % out)
	for f in failures:
		print("FAIL " + f)
	print("FAILED: %d" % len(failures) if failures else "OK")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
