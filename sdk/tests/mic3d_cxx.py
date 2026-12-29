#!/usr/bin/env python3
"""
Name:         mic3d_cxx.py
Description:  libmic3d from C++ (#1151, mic3d_cxx/scene.h): the C++ disc leaves in VDP1 VRAM the C disc's bytes, the
              mesh with the depth cue and the program's own command. The control, the C disc with fewer depth cue
              levels, must leave others, so the comparison sees a change.

    py sdk/tests/mic3d_cxx.py BUILD_DIR [--out DIR] [framecheck's emulator options]
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos
"""

import argparse
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import framecheck

# The program starts about frame 855 (#832) and draws the same frame from then on.
FRAMES = 1300
DISCS = ("mic3d_cxx_c", "mic3d_cxx_cpp", "mic3d_cxx_control")


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=Path, help="the folder with the discs")
	parser.add_argument("--out", type=Path, help="where the frames go (default: a new temporary folder)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	out = args.out or Path(tempfile.mkdtemp(prefix="mic3d_cxx_"))
	vram = {}

	for name in DISCS:
		folder = out / name
		folder.mkdir(parents=True, exist_ok=True)
		code, lines, err = framecheck.run_emulator(run, args.build / (name + ".cue"), FRAMES, folder / "frame.png",
			dump_dir=folder / "dump")
		if code != 0:
			sys.exit("%s: exit %d\n%s\n%s" % (name, code, "\n".join(lines[-5:]), err[-2000:]))
		vram[name] = (folder / "dump" / "vdp1-vram.bin").read_bytes()

	c, cpp, control = (vram[name] for name in DISCS)
	failures = []
	differ = [k for k in range(len(c)) if c[k] != cpp[k]] if len(c) == len(cpp) else None

	if differ is None or differ:
		failures.append("the C++ disc's VDP1 VRAM is not the C disc's%s" %
			("" if differ is None else ": %d bytes, the first at H'%X" % (len(differ), differ[0])))
	if control == c:
		failures.append("the control leaves the same VDP1 VRAM: the comparison can't see a change")

	print("VDP1 VRAM: %d bytes, %d not zero; frames in %s" % (len(c), sum(1 for b in c if b), out))
	for f in failures:
		print("FAIL " + f)
	print("FAILED: %d" % len(failures) if failures else "OK")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
