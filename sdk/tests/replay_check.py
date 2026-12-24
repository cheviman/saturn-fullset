#!/usr/bin/env python3
"""
Name:         replay_check.py
Description:  A project's test from a recording (chevoz #261): the disc run with the recording's input
              (chevoz_headless --replay) and its frames' hashes compared at the frames the project chose.
Version:      0.2.0
Created:      21-12-2026
Modified:     24-12-2026 (0.2.0: the frames' pictures and --report, #1002), 21-12-2026
Author:       Sebastian Toyos

The expected hashes are the project's own reference: frames the project looked at and judged right, written
down once and checked against every later run. The recording also carries what the SMPC handed the program,
which the emulator checks itself every frame: a replay whose bytes differ is a FAIL of its own.
Beside the hashes, --write leaves each frame's picture, <expected> without its suffix and _frames/<frame>.png, and a
hash is its picture's: a picture that isn't its line's is a FAIL before the disc is run (chevoz_headless --frame-hashes
is the FNV-1a of the pixels --png writes). With them, --report leaves for the first frame that differs what
framecheck.py --report leaves of a sample's (#690, #1002): check.json, the expected, obtained and diff pictures and
report.json, how many dots differ and where. The first only: a replay's later frames follow from it. The disc runs once
more, to that frame, for its picture. --control-dot is the report's control: one dot of that frame's expected picture
is moved, and its hash with it, in a copy; the report must give one dot, at that place, of that frame. A project that doesn't keep the pictures still has the hashes, and no report.
read_recording() gives a recording's lines to a test that judges the run by another reference (game2d/pong.py
--replay: the buttons its model of the match plays with).

    py sdk/tests/replay_check.py <disc.cue> <recording> <expected> [--frames N] [--out DIR]
        [--write F1,F2,...] [--report DIR] [--report-name NAME] [--expect-fail TEXT]... [--control-dot FRAME,X,Y]
        [framecheck.py's emulator options]
"""

import argparse
import json
import pathlib
import re
import shutil
import subprocess
import sys

_HERE = pathlib.Path(__file__).resolve().parent
if str(_HERE) not in sys.path:
	sys.path.insert(0, str(_HERE))

import framecheck

_HASH_RE = re.compile(r"^[0-9a-f]{8}$")
# FNV-1a of 32 bits, what the native's --frame-hashes gives of a frame's RGBA bytes: its offset basis and its prime.
_FNV_BASIS = 0x811C9DC5
_FNV_PRIME = 0x01000193
# One step of the 5 bits a colour has, as a widened byte shows it: --control-dot's change.
_COLOUR_STEP = 8


def read_recording(path):
	"""A chevoz input recording (chevoz's src/headless/replay.h has the format): (header, steps, end), steps the
	(frame, set) of each line that sets fields, as --input's steps, and end the frame it was recorded to, None when
	the run didn't finish. Raises ValueError "<file>: line N: ..." when a line is not JSON or the first is not a
	recording's header."""
	header, steps, end = None, [], None
	for number, line in enumerate(pathlib.Path(path).read_text(encoding="utf-8").splitlines(), 1):
		if not line.strip():
			continue
		try:
			value = json.loads(line)
		except ValueError as e:
			raise ValueError("%s: line %d: %s" % (path, number, e))
		if header is None:
			if not isinstance(value, dict) or value.get("recording") != "chevoz input":
				raise ValueError("%s: line %d: not a chevoz input recording" % (path, number))
			header = value
		elif "end" in value:
			end = value["end"]
		elif "set" in value:
			steps.append((value["frame"], value["set"]))
	if header is None:
		raise ValueError("%s: empty" % path)
	return header, steps, end


def parse_expected(path):
	"""The expected hashes from path: [(frame, hash)], in the order the lines come. Raises ValueError with
	"<file>: line N: ..." for a bad line, as the usage message says."""
	expected = []
	text = path.read_text(encoding="utf-8")
	for number, line in enumerate(text.splitlines(), 1):
		line = line.strip()
		if not line or line.startswith("#"):
			continue
		fields = line.split()
		if len(fields) < 2:
			raise ValueError("%s: line %d: expected \"<frame> <hash>\"" % (path, number))
		try:
			frame = int(fields[0])
		except ValueError:
			raise ValueError("%s: line %d: %s is not a frame number" % (path, number, fields[0]))
		if not _HASH_RE.match(fields[1]):
			raise ValueError("%s: line %d: %s is not an 8-digit lowercase hex hash" % (path, number, fields[1]))
		expected.append((frame, fields[1]))
	if not expected:
		raise ValueError("%s: no expected frame" % path)
	return expected


def read_hashes(path):
	"""The run's hashes from path: {frame: hash}, the first two columns of each line."""
	hashes = {}
	if not path.is_file():
		return hashes
	for line in path.read_text(encoding="utf-8").splitlines():
		fields = line.split()
		if len(fields) < 2:
			continue
		try:
			hashes[int(fields[0])] = fields[1]
		except ValueError:
			continue
	return hashes


def picture_hash(path):
	"""A picture's --frame-hashes hash: FNV-1a 32 over its RGBA bytes, row by row."""
	_w, _h, rgba = framecheck.read_rgba(path)
	value = _FNV_BASIS
	for byte in rgba:
		value = ((value ^ byte) * _FNV_PRIME) & 0xFFFFFFFF
	return "%08x" % value


def control_dot(expected_path, expected, folder, frame, x, y):
	"""A copy in folder of the expected hashes and pictures with one dot of the frame's a step of green away, and the
	hash of that picture: the copy's path. Raises ValueError when the frame has no picture or no such dot."""
	picture = pictures_folder(expected_path) / ("%d.png" % frame)
	if frame not in dict(expected) or not picture.is_file():
		raise ValueError("--control-dot: frame %d has no hash or no picture" % frame)
	shutil.rmtree(folder, ignore_errors=True)
	copy = folder / expected_path.name
	shutil.copytree(pictures_folder(expected_path), pictures_folder(copy))
	w, h, rgba = framecheck.read_rgba(picture)
	if not (0 <= x < w and 0 <= y < h):
		raise ValueError("--control-dot: the frame is %dx%d" % (w, h))
	rgba = bytearray(rgba)
	at = (y * w + x) * 4 + 1
	rgba[at] += _COLOUR_STEP if rgba[at] < 0x80 else -_COLOUR_STEP
	moved = pictures_folder(copy) / picture.name
	framecheck.write_rgba_png(str(moved), w, h, bytes(rgba))
	copy.write_text("".join("%d %s\n" % (f, picture_hash(moved) if f == frame else want) for f, want in expected),
		encoding="utf-8")
	return copy


def pictures_folder(expected_path):
	return expected_path.with_name(expected_path.stem + "_frames")


def check_pictures(expected_path, expected):
	"""The FAIL lines of the pictures that aren't their line's hash; a frame with no picture has none to be wrong."""
	failures = []
	for frame, want in expected:
		picture = pictures_folder(expected_path) / ("%d.png" % frame)
		if picture.is_file():
			got = picture_hash(picture)
			if got != want:
				failures.append("FAIL replay: frame %d: its picture %s is %s, expected %s: --write writes both" %
					(frame, picture.name, got, want))
	return failures


def write_picture(run, cue, recording, frame, path):
	"""The replay's frame in path, by a run that ends there. Raises ValueError with what the emulator said."""
	code, lines, stderr = framecheck.run_emulator(run, cue, frame, path, None, None, ["--replay", str(recording)])
	if code != 0:
		raise ValueError("frame %d: %s" % (frame, " ".join(lines + [stderr]).strip()))


def write_report(run, cue, recording, expected_path, frame, out, report, name):
	"""framecheck.py --report's folder for this frame of the replay, in report: the picture the project kept against
	the one of a run that ends there, both judged by janus framecheck. Raises ValueError with the reason when there is
	no report to give."""
	picture = pictures_folder(expected_path) / ("%d.png" % frame)
	if not picture.is_file():
		raise ValueError("frame %d has no picture in %s: --write leaves them" % (frame, picture.parent))
	obtained = out / ("%d.png" % frame)
	write_picture(run, cue, recording, frame, obtained)
	judge = out / "expected.json"
	judge.write_text(json.dumps({"frames": frame, "png": picture.resolve().as_posix()}) + "\n", encoding="utf-8")
	janus = getattr(run, "janus", None) or framecheck.find_janus(getattr(run, "config", None))
	folder = framecheck.report_open(report, name, judge, expected_path)
	r = subprocess.run([str(janus), "framecheck", str(judge), str(obtained), "--report", str(folder)],
		stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
	if r.returncode != 1:
		shutil.rmtree(folder, ignore_errors=True)
		raise ValueError("frame %d: %s" % (frame, r.stderr.strip() or
			"the run that ends there gives the expected picture"))
	return json.loads((folder / "report.json").read_text(encoding="utf-8"))


def main(argv):
	parser = argparse.ArgumentParser(
		description="A project's test from a recording (chevoz #261): the disc run with the recording's input and "
		"its frames' hashes compared at the frames the project chose.")
	parser.add_argument("cue", metavar="disc.cue", help="the disc")
	parser.add_argument("recording", metavar="recording", help="the input recording the native replays")
	parser.add_argument("expected", metavar="expected", help="the expected hashes, one \"<frame> <hash>\" line per "
		"chosen frame; blank lines and lines starting with '#' ignored")
	parser.add_argument("--frames", type=int, metavar="N", help="how many frames to run (default: the largest "
		"expected frame; required with --write)")
	parser.add_argument("--out", metavar="DIR", help="where the run's files go (default: <disc folder>/"
		"<disc stem>.replay)")
	parser.add_argument("--write", metavar="F1,F2,...", help="instead of comparing, writes <expected> with the "
		"run's hash at each of those frames, and their pictures beside it")
	parser.add_argument("--report", metavar="DIR", help="when a frame's hash differs, leave there the first one's "
		"expected, obtained and diff pictures and what differs, as framecheck.py --report (#1002)")
	parser.add_argument("--report-name", metavar="NAME", help="the check's name in the report (default the "
		"recording's)")
	parser.add_argument("--expect-fail", action="append", metavar="TEXT", default=[], help="a control: the check "
		"must fail and every TEXT must be in some FAIL line")
	parser.add_argument("--control-dot", metavar="FRAME,X,Y", help="the report's control: that dot of that frame's "
		"expected picture moved, and nothing else, must be the one the report gives")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	cue = pathlib.Path(args.cue)
	recording = pathlib.Path(args.recording)
	expected_path = pathlib.Path(args.expected)
	if args.report:
		shutil.rmtree(args.report, ignore_errors=True)

	write_frames = None
	if args.write:
		try:
			write_frames = [int(f) for f in args.write.split(",")]
		except ValueError:
			print("replay_check: --write: %s is not a frame number" % args.write, file=sys.stderr)
			return 2
		if args.frames is None:
			print("replay_check: --write needs --frames", file=sys.stderr)
			return 2

	if write_frames is None:
		try:
			expected = parse_expected(expected_path)
		except ValueError as e:
			print("replay_check: %s" % e, file=sys.stderr)
			return 2
		if args.frames is not None:
			frames = args.frames
		else:
			frames = max(frame for frame, _ in expected)
	else:
		frames = args.frames

	if write_frames is None:
		stale = check_pictures(expected_path, expected)
		if stale:
			return verdict(stale, args.expect_fail, recording, 0)

	if frames < 1:
		print("replay_check: --frames: %d, must be >= 1" % frames, file=sys.stderr)
		return 2

	if not recording.is_file():
		print("replay_check: %s: no such recording" % recording, file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print("replay_check: %s" % e, file=sys.stderr)
		return 2

	if run.kind != "native":
		print("replay_check: --replay is the native's", file=sys.stderr)
		return 2

	if args.out:
		out = pathlib.Path(args.out)
	else:
		out = cue.parent / (cue.stem + ".replay")
	out.mkdir(parents=True, exist_ok=True)
	frame_png = out / "frame.png"
	hashes_file = out / "hashes"
	frame_png.unlink(missing_ok=True)
	hashes_file.unlink(missing_ok=True)
	if args.control_dot and write_frames is None:
		try:
			frame, x, y = (int(v) for v in args.control_dot.split(","))
			expected_path = control_dot(expected_path, expected, out / "control", frame, x, y)
			expected = parse_expected(expected_path)
		except ValueError as e:
			print("replay_check: %s" % e, file=sys.stderr)
			return 2
		args.report = args.report or str(out / "control-report")
		args.expect_fail = ["frame %d: 1 dots differ in (%d, %d) to (%d, %d)" % (frame, x, y, x, y)]

	code, lines, stderr = framecheck.run_emulator(
		run, cue, frames, frame_png, None, None,
		["--replay", str(recording), "--frame-hashes", str(hashes_file)])
	# The emulator checks the SMPC's bytes against the recording's every frame and stops with a FAIL line when they
	# differ: that is the test failing, not the run.
	replay_fails = [line for line in lines if line.startswith("FAIL replay:")]
	if code == 1 and replay_fails and write_frames is None:
		return verdict(replay_fails, args.expect_fail, recording, 0)
	if code != 0:
		for line in lines:
			print(line, file=sys.stderr)
		if stderr:
			print(stderr, end="", file=sys.stderr)
		return 2

	hashes = read_hashes(hashes_file)

	if write_frames is not None:
		missing = [f for f in write_frames if f not in hashes]
		if missing:
			print("replay_check: frame %d: the run has no hash" % missing[0], file=sys.stderr)
			return 2
		pictures = pictures_folder(expected_path)
		shutil.rmtree(pictures, ignore_errors=True)
		pictures.mkdir(parents=True)
		try:
			for frame in write_frames:
				write_picture(run, cue, recording, frame, frame_png)
				# Written again: the native's PNG isn't compressed, 280 KB a frame of 320x224
				framecheck.write_rgba_png(str(pictures / ("%d.png" % frame)), *framecheck.read_rgba(frame_png))
		except ValueError as e:
			print("replay_check: %s" % e, file=sys.stderr)
			return 2
		# What the file said of its frames stays
		said = []
		if expected_path.is_file():
			said = [line for line in expected_path.read_text(encoding="utf-8").splitlines() if line.startswith("#")]
		if not said:
			said = ["# %s: frame hashes chosen by the project (sdk/tests/replay_check.py, chevoz #261)" % recording.name]
		with open(expected_path, "w", encoding="utf-8", newline="\n") as f:
			f.write("\n".join(said) + "\n")
			for frame in write_frames:
				f.write("%d %s\n" % (frame, hashes[frame]))
		print("replay_check: wrote %d frames to %s" % (len(write_frames), expected_path))
		return 0

	failures, changed = [], []
	for frame, want in expected:
		if frame not in hashes:
			failures.append("FAIL replay: frame %d: the run has no hash" % frame)
		elif hashes[frame] != want:
			failures.append("FAIL replay: frame %d: %s, expected %s" % (frame, hashes[frame], want))
			changed.append(frame)
	if changed and args.report:
		first = min(changed)
		try:
			what = write_report(run, cue, recording, expected_path, first, out, args.report,
				args.report_name or recording.stem)
			at = " in (%d, %d) to (%d, %d)" % tuple(what["box"]) if "box" in what else ""
			failures.append("FAIL replay: frame %d: %d dots differ%s, pictures in %s" % (first, what["pixels"], at,
				args.report))
		except (OSError, ValueError) as e:
			print("replay_check: no report: %s" % e)
	return verdict(failures, args.expect_fail, recording, len(expected))


def verdict(failures, expect_fail, recording, compared):
	"""Prints the FAIL lines and the verdict, a control's when expect_fail has texts; returns the exit code."""
	for line in failures:
		print(line)
	if expect_fail:
		if not failures:
			print("control: it passed")
			return 1
		missing = [text for text in expect_fail if not any(text in line for line in failures)]
		if missing:
			print("control: no FAIL line has %s" % ", ".join(missing))
			return 1
		print("control: failed as it must")
		return 0
	if failures:
		print("replay_check: failed")
		return 1
	print("ok   replay: %d frames of %s as expected" % (compared, recording.name))
	print("replay_check: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
