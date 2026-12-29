# Name:         fade_mix.py
# Description:  The test of the fade by mix (#1161, liblayer2d's fade.h). main.c's scene is written out again here and
#               every picture is computed from the mix's arithmetic, (colour * (32 - amount) + target * amount) / 32 a
#               channel: the frames the emulator composes (--frame-hashes) must be those pictures and no other, in
#               order, each at least once, from the first one on. So the back screen changes in the same frame as the
#               planes and the sprites, and to the bit. The controls: offset fades by colour offset and must not give
#               them; taken has a mix on NBG1 already, and the fade's assert naming it must be on the screen.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck

# main.c's numbers.
COLOUR = (4, 17, 29)
STRIP = 64
WIDTH = 320
LINES = 224
STEPS = 32
WHOLE = 32
HOLD = 2
PREAMBLE = 8
# main.c's two fades: the target, then each group's from and to.
FADES = (
	((255, 255, 255), (0, WHOLE), (0, WHOLE // 2)),
	((83, 5, 163), (WHOLE, 0), (WHOLE, WHOLE // 4)),
)
# SDK discs leave the BIOS at about frame 855; a fade's frame takes two fields.
FRAMES = 1500
TAKEN_ASSERT = "fade_mix: NBG1 already has a mix"
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193


def _trunc(a, b):
	"""C99's division, toward 0: fade.c's steps."""
	q = abs(a) // abs(b)
	return q if (a >= 0) == (b >= 0) else -q


def _mix(colour, target, amount):
	return tuple((c * (WHOLE - amount) + t * amount) // WHOLE for c, t in zip(colour, target))


def _picture(strips):
	line = bytearray()
	for colour in strips:
		line += bytes((*colour, 255)) * STRIP
	return bytes(line) * LINES


def pictures(variant):
	"""Every picture in order, as (name, RGBA), one that equals the one before it left out."""
	colour = tuple(c << 3 for c in COLOUR)
	mask = 0xFF if variant == "rgb888" else 0xF8
	out = []

	def put(name, strips):
		rgba = _picture(strips)
		if not out or out[-1][1] != rgba:
			out.append((name, rgba))

	put("before", [colour] * 5)
	for f, (target, first, second) in enumerate(FADES):
		target = tuple(t & mask for t in target)
		for step in range(STEPS + 1):
			a = first[0] + _trunc((first[1] - first[0]) * step, STEPS)
			b = second[0] + _trunc((second[1] - second[0]) * step, STEPS)
			# NBG0, NBG1, sprite 0, sprite 1, back. A sprite in a frame that mixes the other takes ratio 0: 1 of 32.
			sprites = (a, b) if (a == 0 and b == 0) else (max(a, 1), max(b, 1))
			put("fade %d step %d" % (f, step), [_mix(colour, target, k) for k in (a, b, sprites[0], sprites[1], a)])
		if f == 0:
			# fade_stop between the two, and the frames main.c shows then.
			put("stopped", [colour] * 5)
	return out


def fnv1a(data):
	h = FNV_OFFSET
	for byte in data:
		h = ((h ^ byte) * FNV_PRIME) & 0xFFFFFFFF
	return h


def main(argv):
	parser = argparse.ArgumentParser(description="The fade by mix (#1161).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/fade_mix)")
	parser.add_argument("--control", choices=["offset", "taken"], default=None, help="run that control disc only")
	parser.add_argument("--variant", choices=["rgb888"], default=None, help="run that disc instead")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/fade_mix_out)")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	run = framecheck.resolve_run(args)
	print("emulator: %s" % run)
	build = pathlib.Path(args.build)
	name = "fade_mix"
	if args.control:
		name = "fade_mix_control_" + args.control
	elif args.variant:
		name = "fade_mix_" + args.variant
	out = (pathlib.Path(args.out) if args.out else build / "fade_mix_out") / name
	out.mkdir(parents=True, exist_ok=True)
	png, hashes = out / "frame.png", out / "hashes.txt"
	hashes.unlink(missing_ok=True)
	code, fail_lines, stderr = framecheck.run_emulator(run, str(build / (name + ".cue")), FRAMES, str(png), None,
		str(out / "dump"), ["--frame-hashes", hashes])
	if code != 0:
		sys.stderr.write(stderr)
		raise SystemExit("fade_mix: the emulator ended with %d %s" % (code, fail_lines))

	if args.control == "taken":
		vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
		screen = " ".join(line.strip() for line in chipcheck.dbgio_text(vram) if line.strip())
		# dbgio wraps the assert's line, so blanks are left out.
		if "".join(TAKEN_ASSERT.split()) in "".join(screen.split()):
			print("control taken: failed as it must: %s" % screen)
			return 0
		print("control taken: no assert naming NBG1 on the screen: %r" % screen)
		return 1

	expected = pictures(args.variant)
	want = [n for n, _ in expected]
	names = {}
	for n, rgba in expected:
		# Two steps can give the same picture apart in time: the order is judged by the picture's first name.
		names.setdefault(fnv1a(rgba), n)
	want = [names[fnv1a(rgba)] for _, rgba in expected]
	frames = [(int(f[0]), int(f[1], 16)) for f in (line.split() for line in hashes.read_text().splitlines()) if f]
	start = next((i for i, (_, h) in enumerate(frames) if h == fnv1a(expected[0][1])), None)
	if start is None:
		print("FAIL no frame is the first picture")
		return 1
	seen, strange = [], []
	for number, h in frames[start:]:
		if h not in names:
			strange.append(number)
		elif not seen or seen[-1] != names[h]:
			seen.append(names[h])
	print("frames %d to %d: %d pictures of %d seen, %d frames of none" % (frames[start][0], frames[-1][0],
		len(seen), len(want), len(strange)))
	failed = False
	if strange:
		print("FAIL %d frames are none of the pictures: %s" % (len(strange), strange[:12]))
		failed = True
	if seen != want:
		at = next((i for i, (a, b) in enumerate(zip(seen, want)) if a != b), min(len(seen), len(want)))
		print("FAIL the pictures seen are not the expected ones in order; at %d: %s, expected %s" % (
			at, seen[at:at + 3], want[at:at + 3]))
		failed = True
	w, h, rgba = framecheck.read_rgba(str(png))
	if (w, h) != (WIDTH, LINES):
		print("FAIL the frame is %dx%d" % (w, h))
		return 1
	dots = [tuple(rgba[(100 * WIDTH + x * STRIP + STRIP // 2) * 4:][:3]) for x in range(5)]
	print("last frame, NBG0 NBG1 sprite0 sprite1 back: %s" % dots)
	if args.control == "offset":
		if failed:
			print("control offset: failed as it must")
			return 0
		print("control offset: the offset gave the mix's pictures")
		return 1
	print("fade_mix: %s" % ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
