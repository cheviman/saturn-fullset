"""
Name:         save_game.py
Description:  Checks that a game on libgame2d saves as game2d.h says (#858): runs game2d_save three times on one backup
              memory of the native's, which starts formatted and empty. Each run must read what the one before wrote and
              write 1250 more, and save_image.py, which reads the image with none of our code nor the BIOS's, must find
              the file with that number. The controls: a memory nobody formatted, where the game must go on with no
              score, its write refused; and a run on a fresh memory, which must read nothing. The program's lines come out
              over the SCI on both sides of save_init (#967).
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    py -3.14t sdk/tests/game2d/save_game.py <build of the sdk>/tests/game2d [--out DIR] [the emulator's options]
"""

import argparse
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import framecheck
import save_image
from sci_out import parse_sci_out

FRAMES = 1580  # SDK discs leave the BIOS near frame 855.
MORE = 1250  # save.c's SCORE_MORE
SAVE_OK = 0
# save.c's line before save_init must come out whole too (#967); the BIOS's own characters go out between them.
EXPECTED = re.compile(r"save start\n.*save init (\d+) read (\d+) high (\d+)\s+save write (\d+) high (\d+)", re.S)


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", type=pathlib.Path, help="the sdk's build of tests/game2d")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the frames go")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	run = framecheck.resolve_run(args)
	if run.kind != "native":
		print("save_game.py: --backup is the native emulator's (#150)")
		return 2
	out_dir = args.out if args.out is not None else args.build / "save.check"
	out_dir.mkdir(parents=True, exist_ok=True)
	failed = 0

	def play(name, image, extra=()):
		"""One run on a backup memory: what the program printed, as numbers, or None."""
		sci = out_dir / (name + ".sci.txt")
		code, _lines, stderr = framecheck.run_emulator(run, args.build / "game2d_save.cue", FRAMES,
			out_dir / (name + ".png"), extra_args=["--backup", str(image), "--sci-out", str(sci), *extra])
		if code != 0:
			print("FAIL %s: the emulator ended with %d: %s" % (name, code, stderr[-300:]))
			return None
		text = bytes(b for _f, cpu, _c, b in parse_sci_out(sci) if cpu == "master").decode("ascii", "replace")
		m = EXPECTED.search(text)
		if not m:
			print("FAIL %s: printed %a" % (name, text[-300:]))
			return None
		return tuple(int(v) for v in m.groups())

	def judge(good, name, what):
		nonlocal failed
		print("%s %s: %s" % ("ok" if good else "FAIL", name, what))
		failed += not good

	image = out_dir / "backup.bin"
	image.unlink(missing_ok=True)
	for n in range(3):
		name = "run %d" % (n + 1)
		got = play("run%d" % (n + 1), image)
		if got is None:
			failed += 1
			continue
		init, read, high, wrote, new = got
		judge(init == SAVE_OK and (read == SAVE_OK) == (n > 0) and high == n * MORE, name,
			"read %d (status %d), the run before's" % (high, read))
		judge(wrote == SAVE_OK and new == (n + 1) * MORE, name, "wrote %d (status %d)" % (new, wrote))
		files = {f["name"]: f for f in save_image.read_image(image.read_bytes(), save_image.INTERNAL_BLOCK)["files"]}
		data = files.get("MYGAME_HI", {}).get("data")
		judge(data == ((n + 1) * MORE).to_bytes(4, "big"), name, "the image holds it: %s" % (data.hex() if data else data))

	bare = out_dir / "unformatted.bin"
	bare.unlink(missing_ok=True)
	got = play("unformatted", bare, ["--unformatted"])
	judge(got is not None and got[1] != SAVE_OK and got[2] == 0 and got[3] != SAVE_OK, "control, unformatted",
		"no score read and the write refused: %s" % (got,))

	print("PASS" if not failed else "FAIL %d" % failed)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
