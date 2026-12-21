#!/usr/bin/env python3
"""
Name:         replay_check.py
Description:  A project's test from a recording (chevoz #261): the disc run with the recording's input
              (chevoz_headless --replay) and its frames' hashes compared at the frames the project chose.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

The expected hashes are the project's own reference: frames the project looked at and judged right, written
down once and checked against every later run. The recording also carries what the SMPC handed the program,
which the emulator checks itself every frame: a replay whose bytes differ is a FAIL of its own.
read_recording() gives a recording's lines to a test that judges the run by another reference (game2d/pong.py
--replay: the buttons its model of the match plays with).

    py sdk/tests/replay_check.py <disc.cue> <recording> <expected> [--frames N] [--out DIR]
        [--write F1,F2,...] [--expect-fail TEXT]... [framecheck.py's emulator options]
"""

import argparse
import json
import pathlib
import re
import sys

_HERE = pathlib.Path(__file__).resolve().parent
if str(_HERE) not in sys.path:
	sys.path.insert(0, str(_HERE))

import framecheck

_HASH_RE = re.compile(r"^[0-9a-f]{8}$")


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
		"run's hash at each of those frames")
	parser.add_argument("--expect-fail", action="append", metavar="TEXT", default=[], help="a control: the check "
		"must fail and every TEXT must be in some FAIL line")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	cue = pathlib.Path(args.cue)
	recording = pathlib.Path(args.recording)
	expected_path = pathlib.Path(args.expected)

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
		with open(expected_path, "w", encoding="utf-8") as f:
			f.write("# %s: frame hashes chosen by the project (sdk/tests/replay_check.py, chevoz #261)\n" % recording.name)
			for frame in write_frames:
				f.write("%d %s\n" % (frame, hashes[frame]))
		print("replay_check: wrote %d frames to %s" % (len(write_frames), expected_path))
		return 0

	failures = []
	for frame, want in expected:
		if frame not in hashes:
			failures.append("FAIL replay: frame %d: the run has no hash" % frame)
		elif hashes[frame] != want:
			failures.append("FAIL replay: frame %d: %s, expected %s" % (frame, hashes[frame], want))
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
