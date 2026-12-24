#!/usr/bin/env python3
"""
Name:         sgl_sound.py
Description:  SGL's sound functions on libsgl give what spec/sgl/records/pcm.txt and snd.txt say, on Janus's driver, and
              the sounds they play are the program's samples (#935)
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_sound.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_sound, a project outside sdk/, in a
temporary folder (or --keep's). The first disc makes the records' calls, measured with Sega's SGL and its driver on the
native. Compared: what slPCMOn, slPCMStat and SND_ChgMap return; the slots' pitch and pan; their level, which SGL's
driver has in DISDL, 6 dB a step, and Janus's in TL, 0.375 dB a step (ST-077-R2, 4.2); and the word at 16H of the CD's
two slots after each level and pan.

A stereo sound's two channels are on the other slot of the two each: Janus's feeds have the left on the first.

Not compared: what slPCMOff and slPCMParmChange return (not a truth value with SGL); the slots' other words, the driver's
own; and the frame a sound ends in, which must be after its last sample and before SLACK frames and a block of the
feed's ring more. With SGL no sound ends before frame 25, which ours doesn't keep: both are printed.

The second disc plays noise at 44100 Hz: 16 bits, longer than the feed's ring; stereo; 8 bits; and 16 bits at an odd
address. Every sample after the driver's attack must be in the audio, in its order and channel, at its own level.

The controls are the first disc without one function each, whose lines must differ, and the audio's second sound against
its channels the other way round.
"""

import argparse
import array
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

ROOT = Path(__file__).resolve().parents[2]
# The WAV's reader is the emulator's repository's, as cdda.py's.
sys.path.insert(0, str(ROOT / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

RECORDS = ROOT / "spec" / "sgl" / "records"
FRAMES = 6000
CONTROLS = ("slInitSound", "slPCMOff", "slPCMParmChange", "SND_SetCdDaLev", "SND_SetCdDaPan")

# The end of a sound: its samples at 11025 Hz, in frames of 1/60 s, and what the driver's start and a block of 4096
# samples add.
RATE, FPS, BLOCK, SLACK = 11025, 60, 4096, 8
# The same 2048 samples again after a while: the feed's ring is clear by then, and the sound starts at once. It ends a
# block of 4096 samples later, 22 frames.
AGAIN, AGAIN_LAST = "again", 25
# DISDL's steps in TL's: 6 dB of 0.375.
DISDL_TL = 16

# The sounds of the second disc: main.c's seeds, samples, whether of 8 bits, for the left and the right. The first half of
# a stereo sound is the slot's whose DIPAN is 0FH with SGL: the right (pcm.c).
SOUNDS = (("16 bits", (1, 1), 60000, False), ("stereo", (3, 2), 20000, False), ("8 bits", (4, 4), 12000, True),
	("odd address", (5, 5), 12000, False))
QUIET = 4000
# The audio is 1.0 at full scale, with the 16 bits it was made with. The driver's attack takes the first samples, which
# are not compared. A sound at the highest level has its samples as they are, within 1% and 2 units of rounding.
FULL = 32768
ATTACK = 64
TOLERANCE = 2
LEVEL = 0.01


def expected():
	"""main.c's lines, from the records: an end's is ("end", the samples of a channel, SGL's frame, the line's name)."""
	pcm = [line for line in (RECORDS / "pcm.txt").read_text(encoding="utf-8").splitlines() if not line.startswith("#")]
	pcm = pcm[:next(i for i, line in enumerate(pcm) if line.startswith("size 4096"))]
	want = ["SND_ChgMap 0"]
	samples, mode = 4096, 0
	stereo = []
	for line in pcm:
		m = re.search(r"-> (-?\d+)$", line)
		if line.startswith("size="):
			samples = int(line[5:], 16) // 2
		elif line.startswith("mode="):
			mode = int(line[5:], 16)
			samples = 4096 // (1 if mode & 0x10 else 2) // (2 if mode & 0x80 else 1)
		elif "slot " in line and ":" in line:
			slot, words = re.match(r"\s*slot (\d+):(\w+)", line).groups()
			out = int(words[-4:], 16)
			line = f"level {(7 - (out >> 13)) * DISDL_TL} pitch {words[32:36]} out {0xE0 | (out >> 8) & 0x1F:02X}"
			if mode & 0x80:
				stereo.append(line)
				if len(stereo) == 2:
					want += [f"slot 0 {stereo[1]}", f"slot 1 {stereo[0]}"]
					stereo = []
			else:
				want.append(f"slot {slot} {line}")
		elif line.startswith("0: slPCMOn"):
			mode = 0
			want += [AGAIN, ("end", 2048, "-", "after another"), "under another 0", f"on {m.group(1)}"]
		elif "gives 0 at frame" in line:
			want.append(("end", samples, int(m.group(1)), "end"))
		elif "slPCMOn" in line and m:
			want.append(f"on {m.group(1)}")
		elif "slPCMStat" in line and m:
			want.append(f"stat {m.group(1)}")
	# After channel 9's slPCMOff, as after any other (sound.md, slPCMStat).
	want.append("stat 0")
	for line in (RECORDS / "snd.txt").read_text(encoding="utf-8").splitlines():
		m = re.match(r"\d+ \d+ (?:level|pan), slot 16=000000(\w\w) slot 17=000000(\w\w)", line)
		if m:
			want.append(f"cd {m.group(1)} {m.group(2)}")
	return want


def compare(want, got):
	"""(the lines that differ, the ends as ours/SGL's)."""
	wrong, ends = [], []
	for i in range(max(len(want), len(got))):
		w = want[i] if i < len(want) else "(none)"
		g = got[i] if i < len(got) else "(none)"
		if w == AGAIN:
			m = re.fullmatch(r"again (\d+)", g)
			if not m or int(m.group(1)) > AGAIN_LAST:
				wrong.append((f"again, to {AGAIN_LAST}", g))
		elif isinstance(w, tuple):
			_end, samples, theirs, name = w
			m = re.fullmatch(name + r" (\d+)", g)
			first = samples * FPS // RATE
			last = (samples + BLOCK) * FPS // RATE + SLACK
			if m:
				ends.append(f"{m.group(1)}/{theirs}")
			if not m or not (0 if samples == 0 else first) <= int(m.group(1)) <= last:
				wrong.append((f"{name} {first} to {last}", g))
		elif w != g:
			wrong.append((w, g))
	return wrong, ends


def noise(seed, count, pcm8b):
	samples = []
	for _ in range(count):
		seed = (seed * 1103515245 + 12345) & 0xFFFFFFFF
		sample = ((seed >> 16) & 0x3FFF) - 8192
		samples.append((sample >> 8) << 8 if pcm8b else sample)
	return samples


def heard(left, right, seeds, count, pcm8b):
	"""None when both channels are the seeds' samples from the first on, or what is wrong."""
	for name, channel, seed in (("left", left, seeds[0]), ("right", right, seeds[1])):
		want = noise(seed, count, pcm8b)
		# The attack's first samples are too quiet to be told from silence: a few places are looked at.
		best = None
		for at in range(-4, 5):
			pairs = [(w, channel[i + at] * FULL) for i, w in enumerate(want) if i >= ATTACK and i + at < len(channel)]
			ratio = sum(w * g for w, g in pairs) / sum(w * w for w, _g in pairs)
			bad = sum(abs(g - w * ratio) > TOLERANCE for w, g in pairs) + count - ATTACK - len(pairs)
			if abs(ratio - 1) > LEVEL:
				bad = count
			best = bad if best is None else min(best, bad)
		if best != 0:
			return f"{best} of {count} samples of the {name} aren't the sound's"
	return None


def check_audio(path):
	"""[(ok, line)] for the second disc's four sounds and the control."""
	data = parse_wav(path)
	both = array.array("f", data)
	left, right = both[0::2], both[1::2]
	starts, i, end = [], 0, len(left)
	# A sound begins after QUIET samples of silence. What comes before the program's start (the BIOS's) isn't taken.
	quiet = QUIET
	while i < end:
		if left[i] == 0 and right[i] == 0:
			quiet += 1
		else:
			if quiet >= QUIET:
				starts.append(i)
			quiet = 0
		i += 1
	starts = starts[-len(SOUNDS):]
	found = []
	if len(starts) != len(SOUNDS):
		return [(False, f"{len(starts)} sounds in the audio")]
	for start, (name, seeds, count, pcm8b) in zip(starts, SOUNDS):
		piece = slice(max(start - 4, 0), start + count + 8)
		wrong = heard(left[piece][4:], right[piece][4:], seeds, count, pcm8b)
		found.append((wrong is None, f"{name}: {wrong or f'{count} samples, whole and in order'}"))
		if seeds[0] != seeds[1]:
			wrong = heard(left[piece][4:], right[piece][4:], seeds[::-1], count, pcm8b)
			found.append((wrong is not None, f"control, {name} the other way round: {wrong or 'taken'}"))
	return found


def main():
	parser = argparse.ArgumentParser(description="libsgl's sound functions against spec/'s records (#935).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_sound: {e}")
		return 2
	if run.kind != "native":
		print("sgl_sound: --sci-out and --audio are the native emulator's (chevoz_headless)")
		return 2

	discs = {"sgl_sound": (1, "none"), "sgl_sound_audio": (2, "none")}
	discs.update({f"sgl_sound_no_{name.lower()}": (1, name) for name in CONTROLS})
	want = expected()
	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-sound-")
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_sound", base,
			["-DSGL_SOUND_DISCS=" + ";".join(f"{disc}={part}={control}" for disc, (part, control) in discs.items())])
		wav = base / "audio.wav"

		def play(disc):
			extra = ("--audio", str(wav)) if discs[disc][0] == 2 else ()
			return sci_project.run_disc(run, base, disc, FRAMES, extra, until="end")

		with ThreadPoolExecutor(max_workers=4) as pool:
			printed = dict(zip(discs, pool.map(play, discs)))
		audio = check_audio(wav)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	except subprocess.CalledProcessError as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for disc, (part, control) in discs.items():
		if part == 2:
			for ok, line in audio:
				failed += not ok
				print(f"{'ok  ' if ok else 'FAIL'} {disc}, {line}")
			continue
		lines = printed[disc]
		got = lines[lines.index("start") + 1:] if "start" in lines else []
		got = got[:got.index("end")] if "end" in got else got + ["(no end)"]
		wrong, ends = compare(want, got)
		if control == "none":
			failed += bool(wrong)
			print(f"{'FAIL' if wrong else 'ok  '} {disc}: {len(want) - len(wrong)} of {len(want)} lines; "
				f"the frame each sound ends in, ours/SGL's: {' '.join(ends)}")
			for w, g in wrong[:16]:
				print(f"     the record: {w}\n     libsgl:     {g}")
		else:
			failed += not wrong
			print(f"{'ok  ' if wrong else 'FAIL'} {disc}: without {control} {len(wrong)} lines differ")
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
