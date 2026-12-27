#!/usr/bin/env python3
"""
Name:         pong.py
Description:  Plays the Pong sample (#46) with a script of buttons and checks it frame by frame: the paddle, the
              bounces on the paddles and the walls, the score, the end of the match and its sounds.
Version:      0.3.0
Created:      30-11-2026
Modified:     21-12-2026 (0.3.0: --replay, the match played from a recording, chevoz #261),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              30-11-2026
Author:       Sebastian Toyos

The match is worked out here by the sample's rules, written apart, with the sample's constants, and each of its frames
drawn by reference.py. The native writes the hash of every field it shows (--frame-hashes), so the two are compared
frame by frame, with no capture between them. Each frame of a match has another picture than the one before it (the
ball moves, or the serve's bar shrinks), so a run of fields with one hash is one frame, whatever fields it takes.

One number is taken from the run: how many fields after the emulator gives the pad a button the game sees it, the
same for the whole match. The check must match with one, and only with the script's buttons: the same match with no
buttons must not match the run, which is its control. pong_control, with one of the rules' numbers changed, is
the other.

Every frame's hash is checked until the match's second point, and one of every STRIDE after it, with all the
scores and the end: a hash takes Python a few hundredths of a second. The sounds are checked all along, in the
SCSP's keys (--scsp-keys): one key on for each bounce and each point, when its frame shows. Native only.

With --replay the buttons come from a chevoz input recording (chevoz #261) instead of the script: the emulator
plays the recording's input (chevoz_headless --replay), and the match by the rules is played with the buttons the
recording gives pad 1, so a recorded match is judged by the same rules as the scripted one. pong_replay.jsonl is the
script's match recorded (chevoz_headless --record with the script's --input, 21-12-2026): scripted input, not a match a
person played (cheviman/saturn-chevoz#261 asks for one, and none is here yet).

    py sdk/tests/game2d/pong.py <build of the sdk>/samples/pong/pong.cue [--replay RECORDING] [--expect-fail TEXT]...
        [--out DIR] [the emulator's options, framecheck.py's]
"""

import argparse
import itertools
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import reference
import framecheck
import replay_check

PROGRAM = pathlib.Path(reference.SDK) / "samples" / "pong" / "main.c"

# A pad's first data byte, 0 pressed (ST-169, Table 3.10): Right, Left, Down, Up, Start, A, C and B from bit 7 down.
PAD_NONE = 0xFF
DOWN, UP, START = 0x20, 0x10, 0x08

# The fields the emulator runs, and the buttons player 1 holds from a field on. The program starts near frame 855
# (BIOS 1.01a (U)) and START begins the match. The first serve comes to the left at about y 157, and 14 fields down
# put the paddle there whether a frame takes one field (42 dots, y 148) or two (21, y 127). Once it has returned the
# ball, it goes up to the top, as far as it can, then down to the bottom, and stays there: it misses the next serves,
# which come to it at the same place, and the computer wins.
FIELDS = 3180
STEPS = ((1040, 0), (1080, START), (1090, 0), (1095, DOWN), (1109, 0), (1260, UP), (1390, DOWN), (1530, 0))
# The most fields between a button and the frame it changes.
DELAY_MAX = 8
# Past the second point, one frame of this many is compared.
STRIDE = 25
# How far a sound's key on may be from the first field its frame shows.
SOUND_FIELDS = 6

LEFT, RIGHT = 0, 1


class Match:
	"""The match by the sample's rules: step() runs a frame, with player 1's buttons."""

	def __init__(self, constants):
		self.c = c = constants
		middle = (c["COURT_TOP"] + reference.HEIGHT - c["PADDLE_HEIGHT"]) // 2
		self.paddles = [middle, middle]
		self.paddle_x = [c["PADDLE_MARGIN"], reference.WIDTH - c["PADDLE_MARGIN"] - c["PADDLE_WIDTH"]]
		self.score = [0, 0]
		self.over = False
		self.serve_to(LEFT)

	def serve_to(self, side):
		self.x, self.y = reference.WIDTH // 2, (self.c["COURT_TOP"] + reference.HEIGHT) // 2
		self.dx = -self.c["BALL_SPEED"] if side == LEFT else self.c["BALL_SPEED"]
		self.dy = 1
		self.serve = self.c["SERVE_FRAMES"]

	def move(self, side, distance):
		self.paddles[side] = min(max(self.paddles[side] + distance, self.c["COURT_TOP"]),
			reference.HEIGHT - self.c["PADDLE_HEIGHT"])

	def touches(self, side):
		"""Whether the ball and the paddle have a dot in common."""
		r = self.c["BALL_RADIUS"]
		left, top = self.paddle_x[side], self.paddles[side]
		return any(dx * dx + dy * dy <= r * r + r
			and left <= self.x + dx < left + self.c["PADDLE_WIDTH"]
			and top <= self.y + dy < top + self.c["PADDLE_HEIGHT"]
			for dx in range(-r, r + 1) for dy in range(-r, r + 1))

	def step(self, buttons):
		"""A frame. Returns what happened in it, each thing with its sound."""
		c, events = self.c, []
		if buttons & UP:
			self.move(LEFT, -c["PADDLE_SPEED"])
		if buttons & DOWN:
			self.move(LEFT, c["PADDLE_SPEED"])
		if self.dx > 0:
			away = self.y - (self.paddles[RIGHT] + c["PADDLE_HEIGHT"] // 2)
			if abs(away) > c["COMPUTER_SPEED"]:
				self.move(RIGHT, c["COMPUTER_SPEED"] if away > 0 else -c["COMPUTER_SPEED"])
		if self.serve:
			self.serve -= 1
			return events

		self.x += self.dx
		self.y += self.dy
		r = c["BALL_RADIUS"]
		inside = min(max(self.y, c["COURT_TOP"] + r), reference.HEIGHT - 1 - r)
		if self.y != inside:
			self.y, self.dy = inside, -self.dy
			events.append("wall")
		side = LEFT if self.dx < 0 else RIGHT
		if self.touches(side):
			self.x = self.paddle_x[side] + (c["PADDLE_WIDTH"] + r if side == LEFT else -1 - r)
			self.dx = -self.dx
			away = self.y - (self.paddles[side] + c["PADDLE_HEIGHT"] // 2)
			# C's division drops the fraction towards 0.
			self.dy = abs(away) // c["HIT_DIVISOR"] * (1 if away > 0 else -1)
			events.append("paddle %s" % ("left", "right")[side])
		if self.x < -r or self.x >= reference.WIDTH + r:
			winner = RIGHT if self.x < 0 else LEFT
			self.score[winner] += 1
			self.over = self.score[winner] == c["SCORE_TO_WIN"]
			self.serve_to(LEFT if winner == RIGHT else RIGHT)
			events.append("point %d-%d" % tuple(self.score))
		return events

	def court(self, screen):
		c, color = self.c, reference.COLORS
		screen.drawRectangle(0, c["COURT_TOP"] - c["COURT_LINE"], reference.WIDTH, c["COURT_LINE"], color["COLOR_GRAY"])
		for y in range(c["COURT_TOP"] + (c["NET_STEP"] - c["NET_HEIGHT"]) // 2, reference.HEIGHT, c["NET_STEP"]):
			screen.drawRectangle((reference.WIDTH - c["NET_WIDTH"]) // 2, y, c["NET_WIDTH"], c["NET_HEIGHT"],
				color["COLOR_GRAY"])
		middle = reference.WIDTH // 2
		screen.drawText(str(self.score[LEFT]), middle - c["SCORE_DISTANCE"] - reference.GLYPH_SIDE, c["SCORE_Y"],
			color["COLOR_WHITE"])
		screen.drawText(str(self.score[RIGHT]), middle + c["SCORE_DISTANCE"], c["SCORE_Y"], color["COLOR_WHITE"])

	def draw(self, screen):
		c, color = self.c, reference.COLORS
		self.court(screen)
		bar = self.serve * c["SERVE_DOTS"]
		screen.drawRectangle((reference.WIDTH - bar) // 2, c["SERVE_Y"], bar, c["SERVE_HEIGHT"], color["COLOR_YELLOW"])
		for side, name in ((LEFT, "COLOR_CYAN"), (RIGHT, "COLOR_ORANGE")):
			screen.drawRectangle(self.paddle_x[side], self.paddles[side], c["PADDLE_WIDTH"], c["PADDLE_HEIGHT"],
				color[name])
		screen.drawCircle(self.x, self.y, c["BALL_RADIUS"], color["COLOR_WHITE"])

	def picture(self):
		"""What the frame shows depends on this alone."""
		return (tuple(self.paddles), tuple(self.score), self.x, self.y, self.serve)


def centered(screen, text, y, color):
	screen.drawText(text, (reference.WIDTH - reference.GLYPH_SIDE * len(text)) // 2, y, reference.COLORS[color])


def held(field, steps=STEPS):
	"""Player 1's buttons in a field of the script, or of a recording's (frame, buttons) steps."""
	buttons = 0
	for start, value in steps:
		if field >= start:
			buttons = value
	return buttons


class Check:
	def __init__(self, constants, fields, keys, steps=STEPS):
		self.c = constants
		self.steps = steps
		self.font = reference.read_font()
		self.hashes = {}
		# The frames the run showed: each one's hash and its first field.
		self.shown = [(value, next(group)[0]) for value, group in itertools.groupby(fields, lambda f: f[1])]
		self.keys = keys
		title = reference.Screen(self.font)
		centered(title, "PONG", constants["TITLE_Y"], "COLOR_YELLOW")
		centered(title, "PRESS START", constants["START_Y"], "COLOR_WHITE")
		self.title = reference.frame_hash(title)
		names = [value for value, _ in self.shown]
		if self.title not in names:
			raise ValueError("the title isn't on the screen in any field")
		# The match starts after the title's last run.
		self.frames = self.shown[len(names) - names[::-1].index(self.title):]

	def hash(self, match):
		"""The hash of a match's frame, worked out once."""
		key = match.picture()
		if key not in self.hashes:
			screen = reference.Screen(self.font)
			match.draw(screen)
			self.hashes[key] = reference.frame_hash(screen)
		return self.hashes[key]

	def play(self, delay, buttons=None):
		"""The match with the buttons `delay` fields before each frame's first one. Returns (frame that differs or
		None, the frames compared, what happened before it, as (frame, what))."""
		if buttons is None:
			buttons = lambda field: held(field, self.steps)
		match, happened, compared, whole = Match(self.c), [], 0, True
		for index, (shown, first) in enumerate(self.frames):
			events = match.step(buttons(first - delay))
			happened += [(index, what) for what in events]
			# From the second point on, one of every STRIDE, and the ones where something is scored.
			point = any(what.startswith("point") for what in events)
			if match.over:
				screen = reference.Screen(self.font)
				match.court(screen)
				centered(screen, "LEFT WINS" if match.score[LEFT] > match.score[RIGHT] else "RIGHT WINS",
					self.c["TITLE_Y"], "COLOR_YELLOW")
				centered(screen, "PRESS START", self.c["START_Y"], "COLOR_WHITE")
				# The point's own frame is the match's, with the ball served again, and the end's comes next.
				if self.hash(match) != shown:
					return index, compared, happened
				if index + 1 >= len(self.frames) or self.frames[index + 1][0] != reference.frame_hash(screen):
					return index + 1, compared, happened
				return None, compared + 2, happened
			if whole or point or index % STRIDE == 0:
				compared += 1
				if self.hash(match) != shown:
					return index, compared, happened
			whole = whole and sum(match.score) < 2
		return len(self.frames), compared, happened

	def run(self):
		fails = []
		results = {}
		for delay in range(DELAY_MAX + 1):
			results[delay] = self.play(delay)
			if results[delay][0] is None:
				break
		best = max(results, key=lambda d: len(self.frames) + 1 if results[d][0] is None else results[d][0])
		differs, compared, happened = results[best]
		kinds = {what.split()[0] + (" " + what.split()[1] if what.startswith("paddle") else "")
			for _, what in happened}
		if differs == len(self.frames):
			fails.append("FAIL pong: the match isn't over in the run, %d frames, after %s" % (differs, happened[-4:]))
			return fails
		if differs is not None:
			hits = [index for index, what in happened if what.startswith("paddle")]
			last = happened[-1] if happened else None
			fails.append("FAIL pong: frame %d of the match differs (%d fields' delay); %s" % (differs, best,
				"the first ball a paddle returned is frame %d's, and the last thing before, %s, frame %d's" %
				(hits[0], last[1], last[0]) if hits else "no paddle had returned a ball"))
			return fails
		missing = {"paddle left", "paddle right", "wall", "point"} - kinds
		if missing:
			fails.append("FAIL pong: the script's match has no %s, so they aren't checked" % ", ".join(sorted(missing)))
		else:
			points = [(index, what) for index, what in happened if what.startswith("point")]
			print("ok   pong: %d frames of the match's %d compared, the buttons %d fields before; %d bounces on the "
				"left paddle, %d on the right one, %d on the walls; %s" % (compared, happened[-1][0] + 1, best,
				sum(w == "paddle left" for _, w in happened), sum(w == "paddle right" for _, w in happened),
				sum(w == "wall" for _, w in happened), ", ".join("%s at frame %d" % (w, i) for i, w in points)))

		still = self.play(best, lambda field: 0)[0]
		if still is None:
			fails.append("FAIL pong: the match with no buttons matches too, so the check proves nothing about them")
		else:
			print("ok   pong's control, the match with no buttons, differs at frame %d" % still)

		starts = [self.frames[index][1] for index, _ in happened]
		keys = [frame for frame in self.keys if frame >= self.frames[0][1] - SOUND_FIELDS]
		if len(keys) != len(starts) or any(abs(k - s) > SOUND_FIELDS for k, s in zip(keys, starts)):
			fails.append("FAIL pong: %d sounds, at fields %s; expected %d, at %s" %
				(len(keys), keys[:12], len(starts), starts[:12]))
		else:
			print("ok   pong's sounds: %d, one for each bounce and point" % len(keys))
		return fails


def main(argv):
	parser = argparse.ArgumentParser(description="Play the Pong sample and check every frame.")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc>.check)")
	parser.add_argument("--replay", metavar="RECORDING", help="play a chevoz input recording instead of the script "
		"(chevoz #261), its pad 1 buttons the rules' match's")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the check must fail, and a FAIL line have TEXT")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("pong: %s\n" % e)
		return 2
	print("emulator: %s" % run)
	if run.kind != "native":
		sys.stderr.write("pong: --frame-hashes and --scsp-keys are the native's\n")
		return 2

	cue = pathlib.Path(args.cue).resolve()
	out = pathlib.Path(args.out) if args.out else cue.parent / (cue.stem + ".check")
	out.mkdir(parents=True, exist_ok=True)
	steps, hashes, keys = out / "input.json", out / "hashes", out / "keys"
	# What an earlier run left goes first: a run that writes nothing can't be judged by it (#374).
	for old in (out / "frame.png", hashes, keys):
		old.unlink(missing_ok=True)
	if args.replay:
		# The recording's pad 1 buttons, each step's first data byte (0 pressed), for the rules' match; the run
		# goes to the frame the recording ended at.
		try:
			_, recorded, end = replay_check.read_recording(args.replay)
		except ValueError as e:
			sys.stderr.write("pong: %s\n" % e)
			return 2
		if end is None:
			sys.stderr.write("pong: %s: the recording has no end\n" % args.replay)
			return 2
		buttons = [(frame, PAD_NONE & ~fields["pad1a"]) for frame, fields in recorded if "pad1a" in fields]
		code, lines, stderr = framecheck.run_emulator(run, cue, end, out / "frame.png", None, None,
			["--replay", pathlib.Path(args.replay).resolve(), "--frame-hashes", hashes, "--scsp-keys", keys])
	else:
		buttons = STEPS
		steps.write_text(json.dumps([{"frame": frame, "set": {"peripheral1": "pad", "peripheral2": "none",
			"pad1a": PAD_NONE & ~pressed, "pad1b": PAD_NONE}} for frame, pressed in STEPS]))
		code, lines, stderr = framecheck.run_emulator(run, cue, FIELDS, out / "frame.png", steps, None,
			["--frame-hashes", hashes, "--scsp-keys", keys])
	if code != 0:
		sys.stderr.write("\n".join(lines) + "\n" + stderr)
		return 2

	with open(PROGRAM, "r", encoding="utf-8") as f:
		constants = {m.group(1): int(m.group(2)) for m in re.finditer(r"^#define\s+(\w+)\s+(\d+)\s*$", f.read(), re.M)}
	on = [int(line.split()[0]) for line in keys.read_text().splitlines() if line.split()[2] == "on"]
	fails = Check(constants, reference.read_hashes(hashes), on, buttons).run()
	for line in fails:
		print(line)

	if args.expect_fail:
		missing = [t for t in args.expect_fail if not any(t in line for line in fails)]
		if missing:
			print("control: no FAIL line has %s" % ", ".join(missing))
			return 1
		print("control: failed as it must")
		return 0
	print("pong: %s" % ("failed" if fails else "passed"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
