# Name:         editors.py
# Description:  Checks the editors sample's discs (#691) from the hashes of a run's frames (the native's --frame-hashes).
#               --same <disc>: every frame of the program is the other disc's, whose pictures came from PNGs.
#               The animations: the frames to expect are worked out here from hero.aseprite's own tags and milliseconds, at
#               60 Hz, and the hash must change when they do and only then: the same picture of the hero, the same hash; two
#               pictures, two hashes. --shift <n> is that check's control: it lies about the first frame's length by n
#               milliseconds.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos
#
#     py sdk/samples/editors/editors.py build/sdk/samples/editors/editors.cue --same .../editors_png.cue
#     py sdk/samples/editors/editors.py build/sdk/samples/editors/editors.cue --same .../editors_moved.cue   (fails)
#     py sdk/samples/editors/editors.py build/sdk/samples/editors/editors.cue --shift 17                     (fails)

import argparse
import pathlib
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "tests"))
import chipcheck
import framecheck

# main.c's: change one, change the other.
SCENE_FRAMES = 360
# In the cave the hero jumps as many times as the tag repeats, then idles, as far into it as the scene is.
SCENES = (("village", ("idle", "walk")), ("cave", ("jump then idle", "walk")))
# The BIOS and the disc's boot take the first (855 on the native), and the loads after them.
BOOT_FRAMES = 960
HZ = 60


def read_sprite(path):
	"""([milliseconds of each frame], {tag: (from, to, direction, repeat)}) of an .aseprite file."""
	data = path.read_bytes()
	frames, tags, at = [], {}, 128
	for _ in range(struct.unpack_from("<H", data, 6)[0]):
		size, _, _, ms, chunks = struct.unpack_from("<IHHH2xI", data, at)
		frames.append(ms)
		chunk = at + 16
		for _ in range(chunks):
			length, kind = struct.unpack_from("<IH", data, chunk)
			if kind == 0x2018:
				tag = chunk + 6 + 10
				for _ in range(struct.unpack_from("<H", data, chunk + 6)[0]):
					first, last, direction, repeat = struct.unpack_from("<HHBH", data, tag)
					name = struct.unpack_from("<H", data, tag + 17)[0]
					tags[data[tag + 19:tag + 19 + name].decode()] = (first, last, direction, repeat)
					tag += 19 + name
			chunk += length
		at += size
	return frames, tags


def timeline(ms, tag, length):
	"""The sprite's frame a tag shows at each of length frames of the game; None once its repeats are over."""
	first, last, direction, repeat = tag
	order = list(range(first, last + 1))
	assert direction in (0, 2), "the sample's tags go forward or ping-pong"
	if direction == 2:
		assert repeat == 0
		order += order[-2:0:-1]
	shown = []
	elapsed = 0
	passes = 0
	while len(shown) < length:
		if repeat and passes == repeat:
			shown.append(None)
			continue
		start = 0 if repeat else elapsed
		if repeat:
			order_ms = [ms[f] for f in order] * repeat
			frames = order * repeat
			passes = repeat
		else:
			order_ms, frames = [ms[f] for f in order], order
		total = 0
		for frame, lasts in zip(frames, order_ms):
			total += lasts
			end = start + int(total * HZ / 1000 + 0.5)
			shown += [frame] * (end - len(shown))
		elapsed = len(shown)
	return shown[:length]


def hashes_of(cue, args, run, frames):
	out = cue.parent / (cue.stem + ".check")
	out.mkdir(exist_ok=True)
	file = out / "frames.txt"
	file.unlink(missing_ok=True)
	code, _, stderr = framecheck.run_emulator(run, cue, frames, out / "frame.png", None, None, ["--frame-hashes", str(file)])
	if code != 0:
		sys.exit(stderr)
	return [line.split()[1] for line in file.read_text().splitlines()]


def best_start(hashes, states):
	"""The start with the fewest frames whose hash isn't their state's: (wrong, start, names of what is wrong)."""
	best = None
	for start in range(600, len(hashes) - len(states) + 1):
		of_state, of_hash, wrong = {}, {}, []
		for n, state in enumerate(states):
			value = hashes[start + n]
			if of_state.setdefault(state, value) != value or of_hash.setdefault(value, state) != state:
				wrong.append(n)
		if best is None or len(wrong) < len(best[1]):
			best = (start, wrong)
	return best


def main():
	parser = argparse.ArgumentParser(description="Check the editors sample's disc.")
	parser.add_argument("cue", type=pathlib.Path)
	parser.add_argument("--same", type=pathlib.Path, help="the disc that must draw the same frames")
	parser.add_argument("--shift", type=int, default=0, help="milliseconds added to the first frame's, for the control")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	fails = 0

	ms, tags = read_sprite(HERE / "hero.aseprite")
	ms[0] += args.shift
	states = []
	for scene, names in SCENES:
		lines = []
		for name in names:
			line = [None] * SCENE_FRAMES
			for part in name.split(" then "):
				line = [a if a is not None else b for a, b in zip(line, timeline(ms, tags[part], SCENE_FRAMES))]
			lines.append(line)
		states += [(scene,) + state for state in zip(*lines)]
	frames = BOOT_FRAMES + len(states)
	hashes = hashes_of(args.cue, args, run, frames)
	start, wrong = best_start(hashes, states)
	changes = sum(a != b for a, b in zip(states, states[1:]))
	if wrong:
		fails += 1
		print("FAIL animations: %d of %d frames aren't what the file's milliseconds say, the first %d of %s" % (
			len(wrong), len(states), wrong[0] % SCENE_FRAMES, SCENES[wrong[0] // SCENE_FRAMES][0]))
	else:
		print("ok   animations: %d frames from %d, %d pictures, %d changes, each at the file's milliseconds" % (
			len(states), start, len(set(states)), changes))
	if args.same:
		other = hashes_of(args.same, args, run, frames)
		there, _ = best_start(other, states)
		bad = [n for n in range(len(states)) if hashes[start + n] != other[there + n]]
		if bad:
			fails += 1
			print("FAIL same: %d of %d frames differ from %s's, the first %d" % (len(bad), len(states), args.same.stem, bad[0]))
		else:
			print("ok   same: %d frames are %s's, dot for dot" % (len(states), args.same.stem))
	print("editors: " + ("%d FAIL" % fails if fails else "all checks pass"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
