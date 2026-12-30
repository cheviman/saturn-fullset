"""
Name:         qoa_pool.py
Description:  Sound effects kept as QOA and decoded into a pool of sound RAM (#1096, codec/qoa_pool.h), on the native
              emulator: makes eight sounds, builds sdk/tests/qoa_pool with them from a reference build of the sdk, runs its
              discs with --audio and --sci-out, and holds what comes out against the decoded files, sample by sample.
Version:      0.6.1
Created:      27-12-2026
Modified:     30-12-2026 (0.6.1: a sound that begins over a release is told as that, whatever its first outputs, #1221);
              29-12-2026 (0.6.0: the discs that change the slices of each update, #1225);
              29-12-2026 (0.5.2: replace.c's old sound heard for 9 frames, not 6, in the disc with beginnings, #1175);
              29-12-2026 (0.5.1: two channels that lose a slot, #1194);
              29-12-2026 (0.5.0: replace.c's discs, a play in the place of a slot's sound, #1175);
              29-12-2026 (0.4.0: samples.c's two discs, sounds kept as samples, #1169);
              29-12-2026 (0.3.0: the pool in 8 bits, held to the decoded samples cut to their high byte, #1160);
              29-12-2026 (0.2.0: from.c's two discs, a play from a sample on and the beginnings left to jobs, #1148);
              27-12-2026
Author:       Sebastian Toyos

The reference is each QOA file of the build decoded by tools/tests/qoa_ref.py, written from the format's specification,
never an earlier output. A slot at TL 0 on its own side gives its samples times one gain, fitted to the first sound and
held to the level math of ST-077-R2 (audio_stream.py's), so an output is a sample, or two added, within their rounding; at
half the rate every second output is one. Only the first outputs of a key on, its attack, aren't
compared (docs/decisions.md, #202).

In the step of the held frame an output may also be 0, and nothing else: what was in sound RAM before is loud and
nowhere like the sound. The control disc clears nothing ahead of the slot and has to be caught there.

from.c's discs (#1148) play from a sample on: qoa_pool_from decodes on the master, qoa_pool_begins leaves each sound's
beginning to a job of the slave, with the pool in low work RAM. Their controls: a sound expected from one sample later,
and a loop entered past its start expected to go back to where it was entered, both have to be found wrong.

Each disc but the control is run again with the pool in 8 bits (#1160), its name ending in _pcm8b: what comes out must
be the decoded samples cut to their high byte. The controls: what the 16-bit pool plays has to be found wrong against
that, and what the 8-bit one plays against the whole 16 bits.

samples.c's two discs (#1169) play sounds kept as samples, in a pool of 16 bits and in one of 8. The program itself
reads each sound's room in sound RAM back and counts what isn't its source's; the control holds a room to its source a
sample on, and has to count differences.

replace.c's discs (#1175) play a sound in the place of a slot's. Where it only fits in that one's room, the old sound has
to be heard up to its key off, then its release, never louder than what it was releasing, then silence, and then the new
one from its first sample: the release was over before the new one began. The control is the sound that has room elsewhere,
whose play cuts the old one with no silence, which that check has to find; and a stop followed by a play, which the
program must say was refused.

The same discs then play a looped sound of two channels and take one of its slots (#1194): the other one's side has to
fall silent there, and stay so while other sounds take the room. And the program counts the commands the driver takes, so
that no key off is queued that the play didn't need.

The _budget discs are the first two with another number of slices at each update (config.slices, #1225): what comes out is
held to the same decoded files. Their control holds the first sound to another sound's file, which has to be found wrong.

    py sdk/tests/qoa_pool.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import math
import struct
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project
from audio_codecs import wav_write
from audio_stream import Lcg, triangle
import qoa_ref

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

PROJECT = "qoa_pool"
DISC, SLAVE, CONTROL = "qoa_pool", "qoa_pool_slave", "qoa_pool_nohold"
# The least and the most slices main.c's budgets give an update (#1225).
BUDGETS = ("qoa_pool_budget", "qoa_pool_budget_slave")
BUDGET_LEAST, BUDGET_MOST = 2, 160
FROM, BEGINS = "qoa_pool_from", "qoa_pool_begins"
# The same with the pool in 8 bits.
PCM8B = "_pcm8b"
# samples.c's, at 16 and at 8 bits.
SAMPLES = ("qoa_pool_samples", "qoa_pool_samples_pcm8b")
# replace.c's: the master decodes or the slave's jobs, in 16 and 8 bits, and with the beginnings left to jobs.
REPLACES = tuple(f"qoa_pool_replace{kind}" for kind in ("", "_slave", PCM8B, "_slave" + PCM8B, "_begins"))
# replace.c's samples and FROM_SAMPLE.
RAW_SAMPLES = 40000
FROM_SAMPLE = 30000
# The outputs a key off at RR 1FH takes to silence (qoa_pool.c's RELEASE_US), and how far past the first output that
# isn't the old sound's the key off may seem to start: the first steps of the release change less than NEAR.
RELEASE_OUTPUTS = 256
RELEASE_LATE = 32
# How long after the old sound's key off the new one is looked for: 100 ms.
NEW_WITHIN = 4410
# replace.c's OLD_FRAMES, the frames of two channels heard before a slot is taken, and the outputs of a frame. gain_fit
# needs more than FIT outputs of the first sound, which with beginnings left to jobs starts up to 3 frames late.
OLD_FRAMES, OLD_FRAMES_BEGINS = 6, 9
FRAME_OUTPUTS = 735
# The samples an evicted sound of samples.c copies when it is played again: MONO_SAMPLES.
EVICTED = 20000
# The sound RAM of main.c's pool of 72 * 1024 samples, in bytes, at 16 and at 8 bits.
POOL_BYTES = {False: 2 * 72 * 1024, True: 72 * 1024}
# A loop's compared samples: less than from.c's LOOP_FRAMES give.
FROM_LOOP = 20000
FRAMES = 4000
LAST_LINE = "done"
# The control runs up to the line after the held frame.
CONTROL_LAST = "back "
SEED = 1096
# The BIOS's own sound is over by then, and main() starts near field 855 (735 outputs a field).
PROGRAM = 850 * 735
ATTACK = 24
FULL = 32768
# How far an output may be from its samples times the gain: a slot's rounding, twice, and the output's.
NEAR = 2.5
# How far past the first output that isn't the sample one by one the pitch's twos may seem to start: the pitch changed
# before it, and the outputs kept agreeing by chance, as equal samples side by side do, often so in 8 bits.
PITCH_LATE = 16
# The gain fitted, over so many samples, may be this far from full level.
FIT = 4096
GAIN_TOLERANCE_DB = 0.2
# The outputs of silence that tell a step from the next, fewer than main.c's GAP_FRAMES give.
GAP = 9000
LOOP_COMPARED = 26000
# The sounds: rate, channels and samples of a channel. Two together stay in 16 bits.
SOUNDS = {
	"a": (44100, 1, 22000), "b": (44100, 1, 17003), "c": (44100, 1, 12345), "d": (44100, 1, 9876),
	"loop": (44100, 1, 3001), "sides": (22050, 2, 15000), "fill": (44100, 1, 60000), "long": (44100, 1, 52920)
}


def sounds_make(folder):
	"""The sounds' WAVs: two notes that change every 1/20 s over a little noise, so nothing in them repeats and a piece
	in the wrong place can't pass for the right one."""
	rng = Lcg(SEED)
	folder.mkdir(parents=True, exist_ok=True)
	for name, (rate, channels, count) in SOUNDS.items():
		values = []
		for n in range(count):
			if n % (rate // 20) == 0:
				notes = [(40 + rng.next(300), 30 + rng.next(90)) for _ in range(channels)]
			for low, high in notes:
				values.append(triangle(n, low, 4500) + triangle(n, high, 2500) + rng.next(401) - 200 + 300)
		wav_write(folder / f"{name}.wav", rate, channels, values)


def decoded(base):
	"""{name: its channels, each a list of samples} of the files the build linked."""
	out = {}
	for name, (rate, channels, count) in SOUNDS.items():
		data = (base / "build" / f"{DISC}.assets" / f"snd_{name}.qoa").read_bytes()
		got_rate, got_channels, samples = qoa_ref.decode(data)
		if (got_rate, got_channels, len(samples)) != (rate, channels, count * channels):
			raise sci_project.ProjectError(f"FAIL: snd_{name}.qoa: {got_rate} Hz, {got_channels} channels, "
				f"{len(samples)} samples")
		out[name] = [samples[c::channels] for c in range(channels)]
	return out


def cut(sounds):
	"""The sounds as an 8-bit slot plays them in 16-bit steps: each sample's high byte, the low one 0."""
	return {name: [[v >> 8 << 8 for v in channel] for channel in channels] for name, channels in sounds.items()}


def noise_of(sounds):
	"""(mean, rms around it) of what cutting takes from the sounds, in 16-bit steps."""
	lost = [(v >> 8 << 8) - v for channels in sounds.values() for channel in channels for v in channel]
	mean = sum(lost) / len(lost)
	return mean, math.sqrt(sum((v - mean) ** 2 for v in lost) / len(lost))


def added(first, second):
	size = max(len(first), len(second))
	return [(first[n] if n < len(first) else 0) + (second[n] if n < len(second) else 0) for n in range(size)]


def steps_of(sounds):
	"""main.c's steps in order: (name, the left's samples, the right's, outputs a sample, kind)."""
	s = {name: channels[0] for name, channels in sounds.items()}
	none = []
	# A slot's loop takes its last sample as the first again (scsp.h).
	lap = s["loop"][:-1]
	loop = [lap[n % len(lap)] for n in range(LOOP_COMPARED)]
	return [
		("one alone", s["a"], none, 1, "all"),
		("four together", added(s["a"], s["b"]), added(s["c"], s["d"]), 1, "all"),
		("one again from the pool", none, s["b"], 1, "all"),
		("a loop", loop, none, 1, "start"),
		("two channels from the cartridge", sounds["sides"][0], sounds["sides"][1], 2, "all"),
		("60,000 samples", s["fill"], none, 1, "all"),
		("a frame of ten fields", none, s["long"], 1, "held"),
		("one whose room was given out", s["a"], none, 1, "all"),
		("an octave up", none, s["b"], 1, "pitch"),
	]


def from_steps(sounds, disc):
	"""from.c's steps in order, as steps_of()'s."""
	s = {name: channels[0] for name, channels in sounds.items()}
	none = []

	def loop(name, start, at):
		"""From at to the loop's end, and then from its start on: the last sample is the start's again."""
		sound = s[name]
		last = len(sound) - 1
		out = sound[start if at == last else at:last]
		while len(out) < FROM_LOOP:
			out = out + sound[start:last]
		return out[:FROM_LOOP]

	steps = [
		("from 7777, beside one from 0", s["a"][7777:], s["d"], 1, "all"),
		("from 10001, in the pool", none, s["a"][10001:], 1, "all"),
		("from 0 after", s["a"], none, 1, "all"),
		("from 30000", none, s["long"][30000:], 1, "all"),
		("two channels from 9001", sounds["sides"][0][9001:], sounds["sides"][1][9001:], 2, "all"),
		("a loop from before its start", loop("loop", 1000, 500), none, 1, "start"),
		("a loop from past its start", s["d"], loop("loop", 1000, 2000), 1, "start"),
		("a loop from its last sample", loop("loop", 1000, 3000), none, 1, "start"),
		("a long loop from near its end", none, loop("long", 6001, 51000), 1, "start"),
		("four together from their samples", added(s["a"][100:], s["b"][5000:]), added(s["c"], s["d"][9000:]), 1,
			"all"),
	]
	if disc.startswith(BEGINS):
		steps.append(("the last of three, the others never heard", s["b"][3:], none, 1, "all"))
	return steps


def from_said(disc):
	right = [("init", 0, 0), ("again", 1, 0), ("steps", 0, 0),
		("arguments", -1, -1)]
	if disc.startswith(BEGINS):
		right += [("dropped", 1, 0), ("no_room", -3, 0)]
	return right


def check_from(disc, lines, sides, sounds):
	steps = from_steps(sounds, disc)
	sides, db = gain_fit(sides, steps[0][1])
	results = [(f"{disc}: a slot at full level, {db:+.3f} dB", None if abs(db) < GAIN_TOLERANCE_DB else "not full")]
	said = said_of(lines)
	wrong = [f"{name} {said.get(name)}, not {[a, b]}" for name, a, b in from_said(disc) if said.get(name) != [a, b]]
	results.append((f"{disc}: {len(from_said(disc))} lines of what the calls return", "; ".join(wrong) or None))
	# With the beginnings out, the slot starts at the first or the second update after the play.
	waited = said.get("waited", [-1, 0])[0]
	results.append((f"{disc}: {waited} updates until it was started",
		None if waited in ((1, 2) if disc.startswith(BEGINS) else (0,)) else "not what it must be"))
	found = pieces(sides)
	# What comes after the steps are the sounds of the plays from.c times.
	if len(found) < len(steps):
		return results + [(f"{disc}: the steps' sounds", f"{len(found)} heard, not {len(steps)}")]
	for step_of, piece in zip(steps, found):
		what, problem = step_check(sides, step_of, piece)
		results.append((f"{disc}, {what}", problem))

	# The controls: what must be found wrong.
	a = sounds["a"][0]
	problem = step_check(sides, ("from 7778", a[7778:], sounds["d"][0], 1, "all"), found[0])[1]
	results.append((f"{disc}, control, expected from one sample later: {problem}", None if problem else "it passed"))
	loop = sounds["loop"][0]
	turned = (loop[2000:-1] * 25)[:FROM_LOOP]
	problem = step_check(sides, ("turned", sounds["d"][0], turned, 1, "start"), found[6])[1]
	results.append((f"{disc}, control, a loop back to where it was entered: {problem}", None if problem
		else "it passed"))
	return results


def check_samples(disc, lines):
	"""samples.c's lines: what its sounds' rooms have that their sources don't."""
	said = said_of(lines)
	right = [("init", 0, 0), ("begins", 0, 0), ("whole", 0, 0), ("sides", 0, 0), ("from", 0, 0), ("loop", 0, 0),
		("turned", 0, 0), ("evicted", EVICTED, 0), ("again", 0, 0), ("mixed", 0, 0), ("width", -2, 0), ("steps", 0, 0)]
	wrong = [f"{name} {said.get(name)}, not {[a, b]}" for name, a, b in right if said.get(name) != [a, b]]
	control = said.get("control", [0, 0])[0]
	return [(f"{disc}: {len(right)} lines of what its sounds hold in sound RAM", "; ".join(wrong) or None),
		(f"control, {disc}: a room beside its source a sample on differs in {control} samples",
			None if control > 0 else "it passed")]


def raw_sound(pcm8b):
	"""replace.c's samples, as a slot plays them in 16-bit steps."""
	values = [((i * i * 31 + i * 977) & 0x3FFF) - 0x2000 for i in range(RAW_SAMPLES)]
	return [v >> 8 << 8 for v in values] if pcm8b else values


def hand_over(sides, old, new):
	"""In a piece that begins with old and goes on with new, on the left: (the output of old's first sample that isn't
	its own, the output of new's first one), either None if it isn't found."""
	found = pieces(sides[0:2])
	if not found:
		return None, None
	at = place(sides, (old, []), found[0][0], 1)
	if at is None:
		return None, None
	off = differ(sides, (old, []), at, 1, ATTACK, len(old))
	if off is None:
		return None, None
	off += at
	for begin in range(off - RELEASE_LATE, off + NEW_WITHIN):
		if differ([sides[0][begin:begin + ATTACK + 200], sides[1][begin:begin + ATTACK + 200]], (new, []), 0, 1,
				ATTACK, ATTACK + 200) is None:
			return off, begin
	return off, None


def release_check(sides, old, new):
	"""(what was found, problem or None): the old sound's release was over before the new one began."""
	off, begin = hand_over(sides, old, new)
	if off is None:
		return "the old sound", "it isn't heard up to a key off"
	if begin is None:
		return "the new sound", "it isn't heard from its first sample"
	# Before the loudness of each output: over a release what is heard is the two sounds, so any of them may be louder.
	gap = begin - off
	if gap < RELEASE_OUTPUTS:
		return "the release", f"the new sound began {gap} outputs after the key off, over it"
	at = place(sides, (old, []), pieces(sides)[0][0], 1)
	for n in range(off, begin):
		value = abs(sides[0][n])
		# The release only attenuates what the slot was reading: anything louder is something else's.
		if n < off + RELEASE_OUTPUTS and n - at < len(old) and value > abs(old[n - at]) + NEAR:
			return "the release", f"output {n - off} after the key off is louder than what the old sound had there"
		if n >= off + RELEASE_OUTPUTS and value > NEAR:
			return "the release", f"still heard {n - off} outputs after the key off"
	return f"the new sound {gap} outputs ({gap / 44.1:.1f} ms) after the key off", None


def orphan_check(piece, orphan, frames):
	"""(what was found, problem or None): the side of the slot that wasn't taken is heard for the frames before, and no
	more, while the other side goes on with what came after."""
	what = ("left", "right")[orphan]
	heard = [n for n, v in enumerate(piece[orphan]) if abs(v) > NEAR]
	if not heard:
		return f"the {what} side", "not heard at all"
	length = heard[-1] - heard[0]
	if not (frames - 3) * FRAME_OUTPUTS < length < (frames + 3) * FRAME_OUTPUTS:
		return f"the {what} side", f"heard for {length} outputs: {frames} frames of it were due"
	if not any(abs(v) > NEAR for v in piece[1 - orphan][heard[0] + (frames + 3) * FRAME_OUTPUTS:]):
		return "the other side", "nothing is heard after"
	return f"the {what} side silent after {length} outputs", None


def said_replace(disc):
	return [
		("init", 0, 0), ("refused", 0, 0), ("old", 0, -3), ("second", 0, 1), ("kept", -3, 1), ("counted", 1, 0),
		("arguments", -1, 0), ("own", 0, 0), ("over_same", 0, 1), ("over_first", 1, 1), ("over_second", 1, 0),
		# With the beginnings left to jobs, the two channels still wait when the one takes them.
		("over_waiting", 0 if disc.endswith("_begins") else 1, 0), ("replace_second", 0, 0)
	]


# replace.c's calls that must work, each line's second number the microseconds until the slot was keyed on.
REPLACED = ("replace", "elsewhere", "from", "samples", "stopped", "sides", "two")


def check_replace(disc, lines, sides, sounds):
	pcm8b = disc.endswith(PCM8B)
	s = {name: channels[0] for name, channels in sounds.items()}
	raw = raw_sound(pcm8b)
	results = []
	said = said_of(lines)
	wrong = [f"{name} {said.get(name)}, not {[a, b]}" for name, a, b in said_replace(disc) if said.get(name) != [a, b]]
	wrong += [f"{name} {said.get(name)}" for name in REPLACED if said.get(name, [None])[0] != 0]
	results.append((f"{disc}: {len(said_replace(disc)) + len(REPLACED)} lines of what the calls return",
		"; ".join(wrong) or None))
	sides, db = gain_fit(sides, s["fill"])
	results.append((f"{disc}: a slot at full level, {db:+.3f} dB", None if abs(db) < GAIN_TOLERANCE_DB else "not full"))

	# The four steps replace.c's _heard() plays and the three of _channels(), each one piece.
	found = pieces(sides)
	if len(found) < 7:
		return results + [(f"{disc}: the steps' sounds", f"{len(found)} heard, not 7 at least")]
	steps = [
		("only in the old one's room", s["fill"], s["long"]),
		("room elsewhere", s["d"], s["b"]),
		("from a sample on", s["long"], s["fill"][FROM_SAMPLE:]),
		("samples", s["fill"], raw),
	]
	for (name, old, new), (start, last) in zip(steps, found):
		piece = [side[max(0, start - 64):last + 64] for side in sides]
		what, problem = release_check(piece, old, new)
		# With the beginnings left to jobs, the play alone stops the old one and starts the new one an update later.
		if name == "room elsewhere" and not disc.endswith("_begins"):
			# The control: the play alone cuts the old one, and the check has to say so.
			results.append((f"{disc}, control, {name}: {what}: {problem}",
				None if problem and "over it" in problem else "the check didn't find the new sound over the release"))
		else:
			results.append((f"{disc}, {name}: {what}", problem))
	channels = (("a sound on the first slot of two channels", 1), ("a sound on their second slot", 0),
		("the program's own sound on their first slot", 1))
	for (name, orphan), (start, last) in zip(channels, found[4:]):
		what, problem = orphan_check([side[max(0, start - 64):last + 64] for side in sides], orphan,
			OLD_FRAMES_BEGINS if disc.endswith("_begins") else OLD_FRAMES)
		results.append((f"{disc}, {name}: {what}", problem))
	return results


def outputs_read(path):
	"""The two sides from the program's start on, in 16-bit steps."""
	data = parse_wav(path)
	values = struct.unpack(f"<{len(data) // 4}f", data)
	return [[v * FULL for v in values[c::2][PROGRAM:]] for c in range(2)]


def gain_fit(sides, left):
	"""The outputs over the slot's gain, and that gain in dB, by least squares over the first sound."""
	heard = next(n for n, v in enumerate(sides[0]) if abs(v) > 1)
	best = None
	for at in range(heard - 64, heard + 4):
		pairs = [(sides[0][at + n], left[n]) for n in range(ATTACK, ATTACK + FIT)]
		gain = sum(o * v for o, v in pairs) / sum(v * v for _, v in pairs)
		off = sum((o - gain * v) ** 2 for o, v in pairs)
		if best is None or off < best[0]:
			best = off, gain
	gain = best[1]
	if gain <= 0:
		return sides, -math.inf
	return [[v / gain for v in side] for side in sides], 20 * math.log10(gain)


def pieces(sides):
	"""Where each sound starts and ends: runs of outputs with no more than GAP of silence in them."""
	out = []
	start = last = None
	for n, (left, right) in enumerate(zip(*sides)):
		if abs(left) > NEAR or abs(right) > NEAR:
			if start is None:
				start = n
			elif n - last > GAP:
				out.append((start, last))
				start = n
			last = n
	if start is not None:
		out.append((start, last))
	return out


def differ(sides, want, at, step, first, count):
	"""The first of count samples from first on that isn't its output, or None."""
	for n in range(first, count):
		for c in range(2):
			value = want[c][n] if n < len(want[c]) else 0
			if at + n * step >= len(sides[c]) or abs(sides[c][at + n * step] - value) > NEAR:
				return n
	return None


def place(sides, want, heard, step):
	"""The output its first sample came out at: the attack hides it, so the samples after it say which."""
	for at in range(max(0, heard - 64), heard + 4):
		if differ(sides, want, at, step, ATTACK, ATTACK + 200) is None:
			return at
	return None


def step_check(sides, step_of, piece):
	"""(what was found, problem or None)."""
	name, left, right, step, kind = step_of
	want = (left, right)
	count = max(len(left), len(right))
	at = place(sides, want, piece[0], step)
	if at is None:
		return name, f"nothing like its start at output {piece[0]}"
	if kind in ("all", "start"):
		bad = differ(sides, want, at, step, ATTACK, count)
		if bad is not None:
			return name, f"sample {bad} of {count} isn't the file's"
		if kind == "all" and piece[1] > at + count * step + 64:
			return name, f"something is heard {piece[1] - at - count * step} outputs after its end"
		return f"{name}: {count - ATTACK} samples", None
	if kind == "held":
		silent = 0
		for n in range(ATTACK, count):
			got = sides[1][at + n]
			if abs(got - right[n]) > NEAR:
				if abs(got) > 1:
					return name, f"sample {n} of {count} is neither the file's nor silence: {got:.0f}, not {right[n]}"
				silent += 1
			if abs(sides[0][at + n]) > 1:
				return name, f"something on the left at sample {n}"
		if not 2000 < silent < count // 2:
			return name, f"{silent} samples of silence: the frame didn't catch it half decoded"
		return f"{name}: {count - ATTACK} samples, {silent} of them silence and the rest the file's", None
	# The pitch: one by one up to some sample, and then by twos.
	turn = differ(sides, want, at, 1, ATTACK, count)
	if turn is None:
		return name, "its pitch didn't change"
	for first in range(turn - 3, turn + PITCH_LATE):
		rest = [right[first::2]]
		if differ([sides[1], sides[1]], [rest[0], rest[0]], at + turn, 1, 2, len(rest[0]) - 1) is None:
			return f"{name}: {turn} samples one by one and {len(rest[0])} by twos", None
	return name, f"after sample {turn} it isn't the file's by twos"


# What the program must say: (line, its two numbers, None for one that isn't fixed).
def said_right(disc):
	return [
		("before", -4, 0), ("init", 0, 0), ("ram", POOL_BYTES[disc.endswith(PCM8B)], 0), ("cartridge", 1, 0), ("arguments", 8, 0), ("again", 1, 0), ("playing", 1, 0),
		("stopped", 0, 0), ("late", 0, 0), ("back", SOUNDS["a"][2], 0), ("pitch", 0, 0), ("steps", 0, 0),
		("room", 0, -3), ("room_stopped", 0, -3), ("room_later", 0, 0), ("forget", 0, 0)
	] + ([("budgets", BUDGET_LEAST, BUDGET_MOST)] if disc in BUDGETS else [])


def said_of(lines):
	return {line.split()[0]: [int(n) for n in line.split()[1:]] for line in lines if len(line.split()) == 3}


def check_widths(sides16, sides8, sounds):
	"""A pool that plays the sounds in 16 bits has to fail the 8-bit check, and the other way round."""
	results = []
	for what, sides, expected, against in (("the 16-bit pool held to the 8 bits", sides16, sounds, cut(sounds)),
			("the 8-bit pool held to the 16 bits", sides8, cut(sounds), sounds)):
		sides = gain_fit(sides, expected["a"][0])[0]
		problem = step_check(sides, steps_of(against)[0], pieces(sides)[0])[1]
		results.append((f"control, {what}: {problem}", None if problem else "it passed"))
	return results


def check(disc, lines, sides, sounds):
	results = []
	sides, db = gain_fit(sides, sounds["a"][0])
	results.append((f"{disc}: a slot at full level, {db:+.3f} dB", None if abs(db) < GAIN_TOLERANCE_DB else "not full"))
	said = said_of(lines)
	wrong = [f"{name} {said.get(name)}, not {[a, b]}" for name, a, b in said_right(disc) if said.get(name) != [a, b]]
	results.append((f"{disc}: {len(said_right(disc))} lines of what the calls return", "; ".join(wrong) or None))
	if said.get("held", [0, 0])[0] == 0:
		results.append((f"{disc}: the held frame counted as late", "it wasn't"))
	found = pieces(sides)
	steps = steps_of(sounds)
	if len(found) < len(steps):
		return results + [(f"{disc}: the steps' sounds", f"{len(found)} heard, not {len(steps)}")]
	for step_of, piece in zip(steps, found):
		what, problem = step_check(sides, step_of, piece)
		results.append((f"{disc}, {what}", problem))
	return results


def check_controls(sides, held, sounds):
	"""What has to be found wrong: the disc that clears nothing, and a sound beside another's file."""
	steps = steps_of(sounds)
	at = [s[4] for s in steps].index("held")
	results = []
	sides, held = (gain_fit(s, sounds["a"][0])[0] for s in (sides, held))
	problem = step_check(held, steps[at], pieces(held)[at])[1]
	results.append((f"control, with nothing cleared: {problem}", None if problem and "neither" in problem
		else "the old sound wasn't found"))
	changed = list(sounds["a"][0])
	changed[len(changed) - 7] += 4
	problem = step_check(sides, ("one alone", changed, [], 1, "all"), pieces(sides)[0])[1]
	results.append((f"control, a file with a sample changed by 4: {problem}", None if problem
		and str(len(changed) - 7) in problem else "it passed"))
	return results


def check_budget_control(disc, sides, sounds):
	"""A budget disc's first sound held to another sound's file (#1225): it has to be found wrong."""
	sides = gain_fit(sides, sounds["a"][0])[0]
	problem = step_check(sides, ("one alone", sounds["b"][0], [], 1, "all"), pieces(sides)[0])[1]
	return [(f"control, {disc}, held to another sound's samples: {problem}", None if problem else "it passed")]


COSTS = [
	("call_one", "a play of a sound at 22,050 Hz, the first time and again, us"),
	("call_four", "a play of four together, the first time and again, us"),
	("call_short", "the first time with start_ms 34 and hold_ms 100, one and four together, us"),
	("cost_idle", "an update with nothing to decode, mean and longest, us"),
	("cost_one", "an update while one is decoded, mean and longest, us"),
	("cost_four", "an update while four are decoded, mean and longest, us"),
	("latency_qoa", "from the call to the key on, decoded, mean and longest, us"),
	("latency_pcm", "from the call to the key on, PCM, mean and longest, us"),
	("job_one", "an update's job on the slave while one is decoded, mean and longest, us"),
	("job_four", "an update's job on the slave while four are decoded, mean and longest, us"),
]


def main():
	parser = argparse.ArgumentParser(description="Sound effects kept as QOA, from a pool of sound RAM (#1096).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"qoa_pool.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("qoa_pool.py: --audio is the native emulator's (chevoz_headless, #105)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-qoa_pool-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sounds_make(base / "sounds")
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base,
			[f"-DQOA_POOL_SOUNDS={(base / 'sounds').as_posix()}"])
		sounds = decoded(base)

		def disc_run(disc):
			wav = base / f"{disc}.wav"
			lines = sci_project.run_disc(run, base, disc, FRAMES, ["--audio", str(wav), "--cart", "ram-1m"],
				until=sci_project.Prefix(CONTROL_LAST) if disc == CONTROL else LAST_LINE)
			return lines, outputs_read(wav)

		plain = (DISC, SLAVE)
		from_discs = (FROM, BEGINS)
		mains = plain + tuple(disc + PCM8B for disc in plain) + BUDGETS
		froms = from_discs + tuple(disc + PCM8B for disc in from_discs)
		discs = (CONTROL, *mains, *froms, *SAMPLES, *REPLACES)
		with ThreadPoolExecutor(2) as pool:
			ran = dict(zip(discs, pool.map(disc_run, discs)))

		results = []
		for disc in mains + froms + SAMPLES + REPLACES:
			if LAST_LINE not in ran[disc][0]:
				results.append((disc, "it did not reach its end\n" + "\n".join(ran[disc][0][-10:])))
		heard = {disc: cut(sounds) if disc.endswith(PCM8B) else sounds for disc in mains + froms}
		for disc in mains:
			results += check(disc, *ran[disc], heard[disc])
		results += check_controls(ran[DISC][1], ran[CONTROL][1], sounds)
		for disc in BUDGETS:
			results += check_budget_control(disc, ran[disc][1], sounds)
		results += check_widths(ran[DISC][1], ran[DISC + PCM8B][1], sounds)
		for disc in froms:
			results += check_from(disc, *ran[disc], heard[disc])
		for disc in SAMPLES:
			results += check_samples(disc, ran[disc][0])
		for disc in REPLACES:
			results += check_replace(disc, *ran[disc], cut(sounds) if disc.endswith(PCM8B) else sounds)

		failed = 0
		for what, problem in results:
			failed += problem is not None
			print(f"FAIL {what}: {problem}" if problem else f"ok   {what}")
		mean, rms = noise_of(sounds)
		print(f"     what cutting to 8 bits takes from these sounds: {mean:+.1f} mean, {rms:.1f} rms, of 32768")
		for disc in mains:
			said = said_of(ran[disc][0])
			for name, what in COSTS:
				print(f"     {disc}: {what}: {said.get(name)}")
		for disc in froms:
			said = said_of(ran[disc][0])
			for name in ("sizes", "sizes_begin"):
				print(f"     {disc}: {name}: {said.get(name)}")
			for name in ("one", "three", "mid", "pool"):
				print(f"     {disc}: {name}, us of the master (mean, most): the play {said.get('call_' + name)}, "
					f"the update that starts it {said.get('start_' + name)}, the longest other "
					f"{said.get('update_' + name)}; updates waited {said.get('wait_' + name)}")
		for disc in SAMPLES:
			said = said_of(ran[disc][0])
			for name in ("samples", "qoa"):
				print(f"     {disc}: {name}, us of the master: the play {said.get('cost_play_' + name)}, an update (mean, "
					f"longest) {said.get('cost_update_' + name)}")
		for disc in REPLACES:
			said = said_of(ran[disc][0])
			times = ", ".join(f"{name} {said.get(name, [0, None])[1]}" for name in REPLACED)
			print(f"     {disc}: us from the call to the key on: {times}")
		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
