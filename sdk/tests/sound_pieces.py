#!/usr/bin/env python3
"""
Name:         sound_pieces.py
Description:  Samples loaded into sound RAM by pieces (#1020), on the native emulator: builds sdk/tests/sound_pieces from
              a reference build of the sdk and runs its three discs, the samples written by pieces, the same ones loaded
              whole, and the control, a piece of each out of its place. The samples the program made must be in sound
              RAM and in the sound, and both must be the whole load's; the control must fail for every sample.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

The reference is the samples' own formula, made again here (sound_stream_analysis.lcg_samples), and the plays' rate,
interpolated as the manual says (check_channel, #376). The comparison with the whole load comes besides: it is exact, in
sound RAM and in the sound.

Sound RAM is compared from the first sample to its end, but for the rings, which are the 68000 driver's: the program
filled it before the loads, so a byte a piece wrote out of the samples shows too. The refused calls are made after the
loads, so what one of them wrote would show the same way.

    py sdk/tests/sound_pieces.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import struct
import sys
from pathlib import Path

import framecheck
import sci_project
import sound_stream_analysis as ssa

# The WAV's reader is emu/tests/compare/audio_hash.py's (#105), which refuses anything but the --audio format: 32-bit
# float stereo at 44,100 Hz.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "emu" / "tests" / "compare"))
from audio_hash import parse_wav  # noqa: E402

PROJECT = "sound_pieces"
PIECES, WHOLE, CONTROL = "sound_pieces", "sound_pieces_whole", "sound_pieces_shifted"
# SDK discs reach their program around frame 855 with the US BIOS; the loads and the plays take some 750 fields.
FRAMES = 2400
LAST_LINE = "done"

# main.c's samples: (what, length, bits), the number its place; and its seed, fill and rate.
SAMPLES = [("16 bits, long", 70001, 16), ("8 bits, long", 70001, 8), ("16 bits, short", 5001, 16),
	("8 bits, short", 5001, 8), ("16 bits, long, written while it plays", 70000, 16)]
SEED = 0x10200000
FILL = 0xA5
STEP = 0.75
# scsp.h's SCSP_SOUND_SAMPLES_MAX, and scsp/sound.h's SCSP_SOUND_RING_SAMPLES
SAMPLES_MAX = 0x10000
RING_SAMPLES = 8193
SOUND_RAM_SIZE = 0x80000
# The calls main.c makes that must be refused: before scsp_sound_init(), and after the loads.
EARLY, REFUSED = 2, 18
# The audio's outputs a frame. The BIOS's jingle still sounds when the program starts, and the driver's start ends it: the
# plays are looked for from the frame this line leaves in, after the loads and before the first play.
FRAME_OUTPUTS = 735
LOADED_LINE = "refused"
# The silence between two plays is some 14 fields at least, and no sample's own zeros come near.
GAP = 4 * FRAME_OUTPUTS


def left(path):
	data = parse_wav(path)
	return [s[0] for s in struct.iter_unpack("<ff", data[:len(data) // 8 * 8])]


def plays(samples, start):
	"""The sounds between silences from output start on, as (first output, one past the last)."""
	found, first, last = [], None, None
	for i in range(start, len(samples)):
		if abs(samples[i]) <= ssa.SILENCE:
			continue
		if first is not None and i - last > GAP:
			found.append((first, last + 1))
			first = None
		if first is None:
			first = i
		last = i
	if first is not None:
		found.append((first, last + 1))
	return found


class Run:
	"""One disc's run: its lines, sound RAM and sound."""

	def __init__(self, emulator, base, disc):
		wav, dump = base / f"{disc}.wav", base / f"{disc}-dump"
		dump.mkdir(exist_ok=True)
		# An earlier run's go first (#405): a run that fails would leave them to be read.
		wav.unlink(missing_ok=True)
		(dump / "sound-ram.bin").unlink(missing_ok=True)
		timed = sci_project.run_disc_frames(emulator, base, disc, FRAMES, ["--audio", str(wav), "--dump", str(dump)],
			until=LAST_LINE)
		self.lines = [line for _, line in timed]
		if LAST_LINE not in self.lines:
			raise sci_project.ProjectError(f"FAIL {disc}: it did not reach its end\n" + "\n".join(self.lines[-10:]))
		self.said = {}
		self.places = {}
		for line in self.lines:
			words = line.split()
			if words and words[0] == "sample" and len(words) == 5:
				self.places[int(words[1])] = tuple(int(n) for n in words[2:])
			elif words:
				self.said[words[0]] = [int(n) for n in words[1:]]
		self.ram = (dump / "sound-ram.bin").read_bytes()
		if len(self.ram) != SOUND_RAM_SIZE or len(self.places) != len(SAMPLES):
			raise sci_project.ProjectError(f"FAIL {disc}: {len(self.ram)} bytes of sound RAM, {len(self.places)} samples")
		self.sound = left(wav)
		loaded = [frame for frame, line in timed if line.startswith(LOADED_LINE)]
		if not loaded:
			raise sci_project.ProjectError(f"FAIL {disc}: no {LOADED_LINE!r} line")
		self.plays = plays(self.sound, loaded[0] * FRAME_OUTPUTS)

	def played(self, number):
		"""The outputs of a sample's play, None when there isn't one."""
		if number >= len(self.plays):
			return None
		first, last = self.plays[number]
		return self.sound[first:last]


def sample_problems(run, number, made):
	"""What is wrong with a sample against its formula: [in sound RAM], [in the sound]."""
	name, _, bits = SAMPLES[number]
	in_ram = ssa.check_sound_ram(run.ram, run.places[number][1], made, bits, name)
	if len(run.plays) != len(SAMPLES):
		return in_ram, [f"{len(run.plays)} plays heard, not {len(SAMPLES)}"]
	first, last = run.plays[number]
	heard = run.sound[first - ssa.ATTACK:last + ssa.ATTACK]
	# A sample a slot plays straight ends as the phase passes LEA: checked to its last but one (check_channel's tail).
	straight = len(made) <= SAMPLES_MAX
	return in_ram, ssa.check_channel(heard, ssa.source_sequence(made, False, 0, len(made) + 2 * ssa.ATTACK), STEP,
		len(made) - 1 if straight else len(made), name, 0, ssa.TAIL_STRAIGHT if straight else 0)[0]


def outside(run):
	"""The bytes of sound RAM after the first sample that are no sample's nor a ring's and aren't the fill's, but for an
	odd 8-bit sample's last word, whose other byte must be 0."""
	free = bytearray(b"\1" * SOUND_RAM_SIZE)
	first = min(place[1] for place in run.places.values())
	wrong = []
	for number, (_, address, ring) in run.places.items():
		_, length, bits = SAMPLES[number]
		width = bits // 8
		free[address:address + length * width] = bytes(length * width)
		if ring:
			free[ring:ring + RING_SAMPLES * width] = bytes(RING_SAMPLES * width)
		end = address + length * width
		if end % 2:
			free[end] = 0
			if run.ram[end] != 0:
				wrong.append(end)
	wrong += [i for i in range(first, SOUND_RAM_SIZE) if free[i] and run.ram[i] != FILL]
	return sorted(wrong)


def rings_out(run):
	"""Sound RAM from the first sample on, the rings' bytes 0."""
	ram = bytearray(run.ram)
	for number, (_, _, ring) in run.places.items():
		size = RING_SAMPLES * SAMPLES[number][2] // 8
		if ring:
			ram[ring:ring + size] = bytes(size)
	return bytes(ram[min(place[1] for place in run.places.values()):])


def check_run(disc, run, made):
	"""(what, problem or None) for each thing a run of the samples in their places must give."""
	want = {"early": [EARLY, EARLY], "refused": [REFUSED, REFUSED], "free": [0], "writes": [0], "plays": [0]}
	wrong = {k: run.said.get(k) for k, v in want.items() if run.said.get(k) != v}
	results = [(f"{disc}: {EARLY + REFUSED} wrong calls refused, no room taken by them, no other call failed",
		str(wrong) if wrong else None)]
	bad = [n for n, (error, address, ring) in run.places.items()
		if error or not address or bool(ring) != (SAMPLES[n][1] > SAMPLES_MAX)]
	results.append((f"{disc}: every sample has its room, the long ones with a ring", f"samples {bad}" if bad else None))
	for number, samples in enumerate(made):
		in_ram, heard = sample_problems(run, number, samples)
		results.append((f"{disc}: {SAMPLES[number][0]}: its {len(samples)} samples in sound RAM",
			"; ".join(in_ram) or None))
		results.append((f"{disc}: {SAMPLES[number][0]}: they are what plays", "; ".join(heard[:2]) or None))
	out = outside(run)
	results.append((f"{disc}: nothing written out of the samples", f"{len(out)} bytes, the first at {out[0]:05X}"
		if out else None))
	return results


def check_same(pieces, whole):
	results = [("sound RAM is the whole load's, but for the rings", None if pieces.places == whole.places and
		rings_out(pieces) == rings_out(whole) else "it isn't")]
	for number, (name, _, _) in enumerate(SAMPLES):
		one, other = pieces.played(number), whole.played(number)
		results.append((f"{name}: {len(other or [])} outputs, the whole load's one by one",
			None if one is not None and one == other else "they differ"))
	return results


def check_control(control, whole, made):
	"""The control must fail in every sample, in each check of the others."""
	results = []
	same_ram = rings_out(control) == rings_out(whole)
	results.append(("control: sound RAM isn't the whole load's", "it is" if same_ram else None))
	for number, samples in enumerate(made):
		name = SAMPLES[number][0]
		in_ram, heard = sample_problems(control, number, samples)
		# The fifth's blocks are all in their places, but late: only its sound is wrong.
		late = number == len(SAMPLES) - 1
		passed = [what for what, failed in (("sound RAM", bool(in_ram) != late), ("the sound", bool(heard)),
			("the whole load's", control.played(number) != whole.played(number))) if not failed]
		results.append((f"control: {name}: " + ("heard wrong, its blocks written late" if late else
			"wrong in sound RAM and in the sound"), f"not in {', '.join(passed)}" if passed else None))
	return results


def main():
	parser = argparse.ArgumentParser(description="Samples loaded into sound RAM by pieces (#1020).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		emulator = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sound_pieces.py: {e}")
		return 2
	print(f"emulator: {emulator}")
	if emulator.kind != "native":
		print("sound_pieces.py: --audio is the native emulator's (chevoz_headless, #105)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-sound_pieces-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)
		pieces, whole, control = (Run(emulator, base, disc) for disc in (PIECES, WHOLE, CONTROL))
		made = [ssa.lcg_samples(SEED + number, length, bits) for number, (_, length, bits) in enumerate(SAMPLES)]

		results = check_run(PIECES, pieces, made) + check_run(WHOLE, whole, made) + check_same(pieces, whole) \
			+ check_control(control, whole, made)
		failed = 0
		for what, problem in results:
			if problem:
				failed += 1
				print(f"FAIL {what}: {problem}")
			else:
				print(f"ok   {what}")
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
