#!/usr/bin/env python3
"""
Name:         mic3d_sprites.py
Description:  render_sprites_xform's script (#1176): runs sdk/tests/mic3d_sprites's discs on an emulator and checks what
              each says by the SCI:
              - the sprites leave the same boxes, pictures and colours, in the same order among the ground's faces, as a
                mesh with a face the size of each, with the camera at eight places;
              - posted to the slave in a list with the ground they leave the same list word for word as the master's;
              - render_cmdts_depths_take gives the list that a render_cmdts_take for each table gives;
              - render_points_xform gives every point where render_point_xform does, with both cameras;
              - a sprite past the VDP1's coordinates is held at their ends, -1024 and 1023;
              - the sprites take the master less than the mesh and than the points and tables; all the points together and
                all the tables together take less than one by one.
              The two controls, a side of a sprite a unit further and a sprite less in the posted list, must differ in
              what they change. The times are the emulator's: a console's are still to be measured.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_sprites.py build/sdk/tests/mic3d_sprites [--out FOLDER] [emulator options]
"""

import argparse
import re
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import framecheck

# The program starts near frame 855 (#832), and its 80 frames take some 200 fields.
FRAMES = 1500
# main.c's ways
WAYS = ("faces", "sprites", "posted", "take each", "take all")
FACES, SPRITES, POSTED, EACH, ALL = range(5)
DISC = "mic3d_sprites"
WAY = re.compile(r"^way (\d+) us (\d+) commands (\d+) boxes ([0-9A-F]{8}) drawn ([0-9A-F]{8})$", re.M)
POINTS = re.compile(r"^points apart (\d+) all (\d+) each (\d+)$", re.M)
ORTHO = re.compile(r"^ortho apart (\d+)$", re.M)
HUGE = re.compile(r"^huge (-?\d+) (-?\d+) (-?\d+) (-?\d+)$", re.M)
# The VDP1's coordinates' ends (VDP1 User's Manual ST-013-R3, 6.7): the top left corner and the bottom right one
HELD = (-1024, -1024, 1023, 1023)


def run_text(run, cue, out):
	out.mkdir(parents=True, exist_ok=True)
	sci = out / "sci.txt"
	code, lines, err = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png",
		extra_args=["--sci-out", str(sci), "--sci-until", "done"])
	if code != 0:
		sys.exit("%s: exit %d\n%s\n%s" % (cue.name, code, "\n".join(lines[-5:]), err[-2000:]))
	text = bytes(int(l.split()[3], 16) for l in sci.read_text().splitlines() if l).decode("ascii", "replace")
	return text.replace("\r", "")


def run_disc(run, cue, out):
	text = run_text(run, cue, out)
	ways = {int(m[1]): dict(us=int(m[2]), commands=int(m[3]), boxes=m[4], drawn=m[5]) for m in WAY.finditer(text)}
	if len(ways) != len(WAYS) or "done" not in text:
		sys.exit("%s: no whole report in %d frames:\n%s" % (cue.name, FRAMES, text[-1000:]))
	print(cue.stem)
	for k, way in enumerate(WAYS):
		print("  %-9s %5d us  %4d commands  boxes %s  drawn %s" % (way, ways[k]["us"], ways[k]["commands"],
			ways[k]["boxes"], ways[k]["drawn"]))
	return ways, text


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=Path, help="the folder with the discs")
	parser.add_argument("--out", type=Path, help="where the frames go (default: a new temporary folder)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	out = args.out or Path(tempfile.mkdtemp(prefix="mic3d_sprites_"))
	failures = []

	ways, text = run_disc(run, args.build / (DISC + ".cue"), out / DISC)
	apart, together, single = (int(v) for v in POINTS.search(text).groups())
	ortho = int(ORTHO.search(text)[1])
	held = tuple(int(v) for v in HUGE.search(text).groups())
	print("  points: %d apart, %d with the orthographic camera; %d us together, %d one by one" % (apart, ortho, together,
		single))
	print("  a sprite past the VDP1's coordinates: %d,%d to %d,%d" % held)

	for way in (SPRITES, POSTED):
		if ways[way]["commands"] != ways[FACES]["commands"] or ways[way]["boxes"] != ways[FACES]["boxes"]:
			failures.append("%s: not the boxes of the mesh's faces" % WAYS[way])
	if ways[POSTED]["drawn"] != ways[SPRITES]["drawn"]:
		failures.append("posted: not the master's list")
	if ways[ALL]["drawn"] != ways[EACH]["drawn"]:
		failures.append("the tables taken together: not the list of the tables taken one by one")
	if apart or ortho:
		failures.append("render_points_xform: %d points apart from render_point_xform's, %d with the orthographic camera" %
			(apart, ortho))
	if held != HELD:
		failures.append("a sprite past the VDP1's coordinates goes to %s, not %s" % (held, HELD))
	for less, more in ((SPRITES, FACES), (SPRITES, EACH), (ALL, EACH)):
		if ways[less]["us"] >= ways[more]["us"]:
			failures.append("%s takes %d us, %s %d" % (WAYS[less], ways[less]["us"], WAYS[more], ways[more]["us"]))
	if together >= single:
		failures.append("the points together take %d us, one by one %d" % (together, single))

	# What each control changes, and what must stay
	wrong, _ = run_disc(run, args.build / (DISC + "_side.cue"), out / "side")
	if wrong[SPRITES]["boxes"] == wrong[FACES]["boxes"]:
		failures.append("the control of a side: the check can't see it")
	if wrong[FACES]["boxes"] != ways[FACES]["boxes"]:
		failures.append("the control of a side: it changes the mesh too")
	wrong, _ = run_disc(run, args.build / (DISC + "_less.cue"), out / "less")
	if wrong[POSTED]["drawn"] == wrong[SPRITES]["drawn"]:
		failures.append("the control of a sprite less: the check can't see it")
	if wrong[SPRITES]["drawn"] != ways[SPRITES]["drawn"]:
		failures.append("the control of a sprite less: it changes the master's too")

	print("frames in %s" % out)
	for f in failures:
		print("FAIL " + f)
	print("FAILED: %d" % len(failures) if failures else "OK")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
