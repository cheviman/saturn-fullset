# Name:         model_editor.py
# Description:  The model editor's picture against the native emulator's, dot by dot (#1049): the disc draws each scene of
#               scenes.h with libmic3d, satmodel is asked for the same model, frame and view, and the two pictures must be
#               the same in every dot. --control turns satmodel's view by 2.8 degrees, which must change the picture of
#               every scene.
# Version:      0.1.0
# Created:      26-12-2026
# Author:       Sebastian Toyos
#
#   py sdk/tests/model_editor/model_editor.py --build build/sdk --satmodel build/editor/satmodel [--scenes 0,6] [--control]
#
#               The disc's models are converted by satasset in the build, and satmodel converts them itself with the same
#               options (CMakeLists.txt's), so a conversion that differs shows here too.

import argparse
import json
import pathlib
import shutil
import subprocess
import sys

_HERE = pathlib.Path(__file__).resolve().parent
_SDK = _HERE.parent.parent
sys.path.insert(0, str(_SDK / "tests"))
sys.path.insert(0, str(_SDK / "samples" / "viewer"))

import chipcheck
import framecheck
import viewer

_WALK = _SDK / "samples" / "walker"
_MIC3D = _SDK / "tests" / "mic3d"
# scenes.h's models, in its order: CMakeLists.txt's files and options.
MODELS = [
	[_SDK / "samples" / "viewer" / "model.obj"],
	[_MIC3D / "texture_colors.obj", "--colors", "16", "--colors-material", "window", "256"],
	[_MIC3D / "baked_lamps.obj", "--lamps", _MIC3D / "baked_lamps.txt"],
	[_WALK / "walk_0.dae"] + [a for n in range(1, 8) for a in ("--frame", _WALK / ("walk_%d.dae" % n))],
]
# 2.8 degrees: more than a dot of some corner in every scene.
CONTROL_TURN = 0x200


# When the pad is plugged in, as viewer.py's: the program reads it by then. A scene stays SCENE_FRAMES, enough for its
# characters to be written and its list to be drawn and shown many times over.
INPUT_FRAME = viewer.INPUT_FRAME
SCENE_FRAMES = 40


def scene_frame(n):
	"""How many frames have been run when scene n has been up for a while: the next press goes in after them."""
	return INPUT_FRAME + (n + 1) * SCENE_FRAMES


def input_steps(last):
	"""The emulator's --input list: a press of Right after each scene before the last."""
	def pad(held):
		return {"peripheral1": "pad", "pad1a": 0xFF & ~(held >> 8), "pad1b": 0xFF & ~held}
	steps = [{"frame": INPUT_FRAME, "set": pad(0)}]
	for n in range(last):
		steps.append({"frame": scene_frame(n), "set": pad(viewer.INPUT_RIGHT)})
		steps.append({"frame": scene_frame(n) + viewer.PRESS_FRAMES, "set": pad(0)})
	return steps


def fnv1a(data):
	"""The headless's --frame-hashes hash (chevoz's machine.h): FNV-1a of 32 bits over the picture's RGBA."""
	h = 0x811C9DC5
	for byte in data:
		h = (h ^ byte) * 0x01000193 & 0xFFFFFFFF
	return "%08x" % h


def pictures_compare(ours, theirs):
	"""How many dots differ, and the first of them."""
	if ours[:2] != theirs[:2]:
		return "%dx%d against %dx%d" % (ours[0], ours[1], theirs[0], theirs[1])
	width, height, a = ours
	b = theirs[2]
	wrong = [i for i in range(width * height) if a[4 * i:4 * i + 3] != b[4 * i:4 * i + 3]]
	if not wrong:
		return "the same by itself, and another hash in the run through every scene"
	i = wrong[0]
	return "%d dots differ, the first at %d,%d: %s, and the emulator's %s" % (len(wrong), i % width, i // width,
		tuple(a[4 * i:4 * i + 3]), tuple(b[4 * i:4 * i + 3]))


def main():
	parser = argparse.ArgumentParser(description="satmodel's pictures against the emulator's, dot by dot")
	parser.add_argument("--build", required=True, help="the SDK's build folder, with model_editor_disc built")
	parser.add_argument("--satmodel", required=True, help="the model editor")
	parser.add_argument("--scenes", help="which scenes, by number; all of them")
	parser.add_argument("--control", action="store_true", help="satmodel's view turned: every scene must differ")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args()

	scene = chipcheck.read_scene(str(_HERE / "scenes.h"))
	rows, row = scene["rows"], scene["ROW"]
	chosen = [int(n) for n in args.scenes.split(",")] if args.scenes else list(range(scene["COUNT"]))
	build = pathlib.Path(args.build).resolve() / "tests" / "model_editor"
	out = build / "check"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("model_editor: %s\n" % e)
		return 2
	print("emulator: %s" % run)
	satmodel = pathlib.Path(shutil.which(args.satmodel) or args.satmodel).resolve()

	def emulate(last, png):
		"""The disc up to scene last, whose picture png is. The hash of each frame shown, by its number."""
		(out / "input.json").write_text(json.dumps(input_steps(last)))
		hashes = out / "hashes.txt"
		hashes.unlink(missing_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, str(build / "model_editor.cue"), scene_frame(last), str(png),
			str(out / "input.json"), extra_args=["--frame-hashes", hashes])
		if code != 0:
			sys.stderr.write("\n".join(lines) + "\n" + stderr)
			sys.exit(2)
		return {int(n): h for n, h, size in (line.split() for line in hashes.read_text().splitlines())}

	# One run through every scene: each one's picture is known by its hash, and a scene whose hash differs is run again to
	# say which dots.
	theirs = out / "emulator.png"
	shown = emulate(max(chosen), theirs)
	failed = 0
	for n in chosen:
		model, frame, yaw, pitch, x, y, z, scale = rows[n * row:(n + 1) * row]
		ours = out / ("scene_%d.png" % n)
		ours.unlink(missing_ok=True)
		command = [satmodel, "--draw", ours, "--frames", frame, "--camera", yaw + (CONTROL_TURN if args.control else 0), pitch,
			x, y, z, "--scale", scale, "--fov", scene["FOV_ANGLE"], "--near", scene["NEAR_LEVEL"], "--far", scene["FAR_LEVEL"],
			"--lists", scene["SORT_LIST_COUNT"], "--back", scene["BACK_R"], scene["BACK_G"], scene["BACK_B"]] + MODELS[model]
		done = subprocess.run([str(a) for a in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
		if done.returncode != 0 or not ours.is_file():
			print("FAIL scene %d: satmodel ended with %d: %s" % (n, done.returncode, done.stdout.strip()))
			failed += 1
			continue
		drawn = [line for line in done.stdout.splitlines() if line.startswith("frame ")][0]
		picture = framecheck.read_rgba(str(ours))
		if fnv1a(picture[2]) == shown.get(scene_frame(n) - 1):
			print("ok scene %d: the same in every dot (%s)" % (n, drawn))
			continue
		failed += 1
		if args.control:
			print("control scene %d: differs" % n)
			continue
		theirs = out / ("scene_%d_emulator.png" % n)
		emulate(n, theirs)
		print("FAIL scene %d: %s (%s)" % (n, pictures_compare(picture, framecheck.read_rgba(str(theirs))), drawn))

	total = len(chosen)
	if args.control:
		print("control: %d of %d scenes differ" % (failed, total))
		return 0 if failed == total else 1
	print("model_editor: %d of %d scenes are the emulator's dot by dot" % (total - failed, total))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
