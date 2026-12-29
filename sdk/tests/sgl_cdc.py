#!/usr/bin/env python3
"""
Name:         sgl_cdc.py
Description:  SGL's CDC functions on libsgl send the CD block's commands of spec/sgl/records/cdc.txt, return and leave the
              drive as it says, and take it through the states of spec/sgl/records/cdc_states.txt (#935)
Version:      0.2.0
Created:      24-12-2026
Modified:     29-12-2026 (0.2.0: the record measured again on the console's drive, what hangs on a seek's time bounded,
              and the order of the states, #1109)
Author:       Sebastian Toyos

    py sdk/tests/sgl_cdc.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_cdc, a project outside sdk/, in a
temporary folder (or --keep's). The discs have the records' two audio tracks, 4 and 6 seconds with 2 of pregap in each.
The records, measured with Sega's CDC on the native with the console's drive (--drive console, as here), are the
reference. Addresses are counted from track 2, whose place depends on the size of track 1, the program.

sgl_cdc makes each call of cdc.txt in its order, with the record's program's waits, and compares three things: the words
written to CR1 to CR4, read from the native's events between two marks; what the call returned; and the drive's state
after it. Every field of a state is compared exactly, but the ones the record marks "seek time": how far a drive has got
some frames after a call depends on how long its seek takes, and no console has given that time (//?). Those are bounded
by the record's two readings, with a seek's time and without: the status is one of the two, flgrep is between them and
the frame address between them give or take SECTORS. An unmarked address of a playing drive may be SAMPLE off: a sector
goes by each 13 ms, and the frames are counted from libsgl's call, not Sega's (857 read for 856 on chevoz, 26-12-2026).
What a play goes through is held exactly by the other disc.

sgl_cdc_states makes each of cdc_states.txt's 10 plays and seeks and asks for the status over and over: the reports that
differ, in order, must be the record's, address included. A state out of order or one missing must fail the comparison:
both are tried on the disc's own output.

Not compared: the state before the first call and after CDC_TgetToc, and the address on track 1, the program's own boot;
and HIRQ's words, which are Janus's: it clears a play's end flag too, and waits for a reset's end by the same flag SGL
clears before it. The play from the disc's start goes over track 1, longer here than on the record's disc: the disc
waits for track 2 before its frames.

The controls are sgl_cdc without one function each, whose lines must differ.
"""

import argparse
import math
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

RECORDS = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records"
RECORD = RECORDS / "cdc.txt"
STATES_RECORD = RECORDS / "cdc_states.txt"

# The record's tracks: a square wave of 4 and 6 seconds whose index 1 is two on. satdisc puts those 2 s before each file.
RATE, HZ, LEVEL = 44100, 441, 8000
SECONDS = (2, 4)

# The most frames each disc runs; it stops at its last line. The states' disc waits 900 V-blanks on the rejected play.
FRAMES = 4800
STATES_FRAMES = 9000
EVENTS_FROM = 840
# The SCU's VER, the marks, and the CD block's CR1 to CR4, in the 27 bits --events prints.
MARK = 0x05FE00C8
COMMAND = (0x05890018, 0x0589001C, 0x05890020, 0x05890024)
ACCESS = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) ")

# Around a marked address, the 8 sectors of about 6 frames.
SECTORS = 8
# Around an unmarked address read while the drive plays.
SAMPLE = 1
PLAYING = 3
NO_FAD = 0xFFFFFF
# A state's fields: what CDC_GetCurStat returned, status, flgrep, ctladr, tno, idx, fad. A mark's name is one of them.
FIELDS = ("returned", "status", "flgrep", "ctladr", "tno", "idx", "fad")
STATUS, TNO, FAD = 1, 4, 6
# Track 2's address in the record (its TOC's second longword), and on the states' record's disc.
TRACK_2 = 0x156
STATES_TRACK_2 = 341
CONTROLS = ("CDC_CdInit", "CDC_CdPlay", "CDC_CdSeek", "CDC_TgetToc")
STATES_DISC = "sgl_cdc_states"


def number(name, value):
	"""A field as the record writes it: the frame address in decimal, the rest in hex."""
	return int(value) if name == "fad" else int(value, 16)


def expected():
	"""The record's calls: [text, returned, the commands' words, [states after it]], and its ten toc longwords. A state is
	(its fields, {index: the other reading of a marked one})."""
	calls, toc = [], []
	text = RECORD.read_text(encoding="utf-8")
	for line in text.splitlines():
		if line.startswith("# //? seek time:"):
			if calls:
				for name, value in re.findall(r"(\w+) \((\w+)\)", line.split(":", 1)[1]):
					calls[-1][3][-1][1][FIELDS.index(name)] = number(name, value)
			continue
		if line.startswith("#"):
			continue
		m = re.match(r"^(\S.*) -> (-?\d+) \| commands ([^|]*) \|", line)
		if m:
			calls.append([m.group(1), int(m.group(2)), [c.split() for c in m.group(3).strip().split(", ")], []])
		elif line.startswith("  status:"):
			state = [int(line.split("returned ")[1].split()[0]), int(line.split("status=")[1], 16)]
			if calls:
				calls[-1][3].append((state, {}))
		elif line.startswith("   ") and calls:
			name, value = line.strip().split("=")
			calls[-1][3][-1][0].append(number(name, value))
		elif line.startswith("  toc"):
			toc.append(line.split("=")[1])
	return calls, toc


def expected_states():
	"""The states' record: [text, returned, [its lines]]."""
	calls = []
	for line in STATES_RECORD.read_text(encoding="utf-8").splitlines():
		m = re.match(r"^(\S.*) -> (-?\d+)$", line)
		if m and not line.startswith("#"):
			calls.append([m.group(1), int(m.group(2)), []])
		elif line.startswith("  ") and calls:
			calls[-1][2].append(line.strip())
	return calls


def moved(words, shift):
	"""A command's words with its frame addresses counted from the disc's own track 2: a play's or seek's start."""
	start = (int(words[0], 16) & 0xFF) << 16 | int(words[1], 16)
	if int(words[0], 16) >> 8 not in (0x10, 0x11) or not start & 0x800000 or start == 0xFFFFFF or start & 0x7FFFFF >= 75000:
		return words
	start += shift
	return [f"{int(words[0], 16) & 0xFF00 | start >> 16:04X}", f"{start & 0xFFFF:04X}", *words[2:]]


def write_track(path, seconds):
	half = RATE // HZ // 2
	samples = b"".join(struct.pack("<hh", *([LEVEL if (i // half) % 2 == 0 else -LEVEL] * 2)) for i in range(2 * half))
	size = seconds * RATE * 4
	path.write_bytes((samples * math.ceil(size / len(samples)))[:size])


def run_disc(run, base, disc):
	"""(the text's lines, the words written to CR1-CR4 between each pair of marks) of a disc; the states' disc gives no
	words."""
	out = base / f"{disc}-sci-out.txt"
	events = base / f"{disc}-events.txt"
	with events.open("w") as file:
		# A CD drive, as the records': the native's default is the ODE's.
		frames = STATES_FRAMES if disc == STATES_DISC else FRAMES
		events_args = [] if disc == STATES_DISC else [f"--events={EVENTS_FROM}-{frames}"]
		done = subprocess.run([str(run.path), str(base / "build" / f"{disc}.cue"), str(frames), run.bios, "--sci-out",
			str(out), "--sci-until", "end", "--drive", "console", *events_args], stdout=file, stderr=subprocess.PIPE, text=True)
	if done.returncode != 0:
		raise sci_project.ProjectError(f"FAIL {disc}: exit {done.returncode}\n{done.stderr[-2000:]}")
	text = bytes(b for _frame, cpu, _cycle, b in sci_project.parse_sci_out(out) if cpu == "master")
	segments, words = [], [None] * 4
	with events.open() as file:
		for line in file:
			m = ACCESS.match(line)
			if not m:
				continue
			address, value = int(m.group(2), 16), int(m.group(3), 16)
			if m.group(1) == "r" and address == MARK:
				segments.append([])
			elif m.group(1) == "w" and address in COMMAND and segments:
				words[COMMAND.index(address)] = f"{value & 0xFFFF:04X}"
				if address == COMMAND[3]:
					segments[-1].append(list(words))
	events.unlink()
	return text.decode("ascii", errors="replace").splitlines(), segments[::2]


def fits(k, got, want, other, playing):
	"""Whether a state's field k is the record's, or within its two readings where the record marks it."""
	if got is None:
		return False
	if other is None:
		return abs(got - want) <= SAMPLE if k == FAD and playing and want != NO_FAD else got == want
	low, high = sorted((want, other))
	if k == STATUS:
		return got in (want, other)
	if k == FAD:
		return low - SECTORS <= got <= high + SECTORS
	return low <= got <= high


def check(lines, commands, calls, toc):
	"""(checks, the ones that fail)."""
	wrong, checks = [], 0
	got_toc = [line.split()[1] for line in lines if line.startswith("toc ")]
	if len(got_toc) != 10:
		return 1, [f"{len(got_toc)} longwords of the TOC"]
	shift = (int(got_toc[1], 16) & 0xFFFFFF) - TRACK_2

	# The audio tracks' longwords, the first ones and the lead-out's, move with track 1; the rest are the same.
	for i, (want, got) in enumerate(zip(toc, got_toc)):
		checks += 1
		if i in (1, 2, 7):
			want = f"{int(want, 16) + shift:08X}"
		if want != got:
			wrong.append(f"toc longword {i}: {got}, not {want}")

	got_calls = []
	for line in lines:
		if line.startswith("call "):
			got_calls.append([int(line.split()[1]), []])
		elif line.startswith("status ") and got_calls:
			got_calls[-1][1].append([int(v) for v in line.split()[1:]])
	for i, (text, returned, words, states) in enumerate(calls):
		got = got_calls[i] if i < len(got_calls) else [None, []]
		sent = commands[i] if i < len(commands) else None
		checks += 2
		if got[0] != returned:
			wrong.append(f"{text}: returned {got[0]}, not {returned}")
		if sent != [moved(w, shift) for w in words]:
			wrong.append(f"{text}: commands {sent}, not {[moved(w, shift) for w in words]}")
		if i == 0:
			continue
		for k, (want, marks) in enumerate(states):
			state = got[1][k] if k < len(got[1]) else [None] * len(FIELDS)
			checks += 1
			want = list(want)
			marks = dict(marks)
			if want[FAD] != NO_FAD:
				want[FAD] += shift
				if FAD in marks:
					marks[FAD] += shift
			# Track 1, where the program left the drive, is read where its own boot ended.
			compared = [f for f in range(len(FIELDS)) if not (f == FAD and want[TNO] == 1)]
			if not all(fits(f, state[f], want[f], marks.get(f), want[STATUS] == PLAYING) for f in compared):
				readings = " ".join(f"{FIELDS[f]} or {v}" for f, v in marks.items())
				wrong.append(f"{text}, state {k + 1}: {state}, not {want}" + (f" ({readings})" if readings else ""))
	return checks, wrong


def check_states(lines, calls):
	"""(checks, the ones that fail) of the states' disc: each call's return, and its states in order."""
	got, shift = [], None
	for line in lines:
		if line.startswith("tracks "):
			shift = int(line.split()[1]) - STATES_TRACK_2
		elif line.startswith("call "):
			got.append([int(line.split()[1]), []])
		elif line.startswith("state ") and got and shift is not None:
			fields = line.split()[1:]
			if fields != ["..."]:
				fields[5] = str(int(fields[5]) - shift)
			got[-1][1].append(" ".join(fields))
	checks, wrong = 0, []
	for i, (text, returned, states) in enumerate(calls):
		ret, seen = got[i] if i < len(got) else [None, []]
		checks += 2
		if ret != returned:
			wrong.append(f"{text}: returned {ret}, not {returned}")
		if seen != states:
			k = next((k for k, (a, b) in enumerate(zip(seen, states)) if a != b), min(len(seen), len(states)))
			wrong.append(f"{text}: {len(seen)} states for {len(states)}, the first that differs is {k + 1}: "
				f"{seen[k] if k < len(seen) else None}, not {states[k] if k < len(states) else None}")
	return checks, wrong


def broken_states(lines):
	"""The states' disc's output with two states out of order, and with one missing."""
	at = [i for i in range(len(lines) - 1) if lines[i].startswith("state ") and lines[i + 1].startswith("state ")
		and lines[i] != lines[i + 1]]
	if not at:
		return {}
	i = at[0]
	return {"two states out of order": [*lines[:i], lines[i + 1], lines[i], *lines[i + 2:]],
		"a state missing": [*lines[:i], *lines[i + 1:]]}


def main():
	parser = argparse.ArgumentParser(description="libsgl's CDC functions against spec/'s record (#935).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_cdc: {e}")
		return 2
	if run.kind != "native":
		print("sgl_cdc: --events and --sci-out are the native emulator's (chevoz_headless)")
		return 2

	calls, toc = expected()
	state_calls = expected_states()
	discs = {"sgl_cdc": "none", STATES_DISC: "none", **{f"sgl_cdc_no_{name[4:].lower()}": name for name in CONTROLS}}
	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-cdc-")
		tracks = [base / f"track{i + 2}.raw" for i in range(len(SECONDS))]
		for track, seconds in zip(tracks, SECONDS):
			write_track(track, seconds)
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_cdc", base,
			["-DSGL_CDC_DISCS=" + ";".join(f"{disc}={control}" for disc, control in discs.items()),
			"-DSGL_CDC_TRACKS=" + ";".join(track.as_posix() for track in tracks)])
		with ThreadPoolExecutor(max_workers=len(discs)) as pool:
			outputs = dict(zip(discs, pool.map(lambda disc: run_disc(run, base, disc), discs)))
		results = {disc: check_states(output[0], state_calls) if disc == STATES_DISC else check(*output, calls, toc)
			for disc, output in outputs.items()}
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for disc, (checks, wrong) in results.items():
		control = discs[disc]
		if control == "none":
			failed += bool(wrong)
			print(f"{'FAIL' if wrong else 'ok  '} {disc}: {checks - len(wrong)} of {checks}")
			for line in wrong[:20]:
				print(f"     {line}")
		else:
			failed += not wrong
			print(f"{'ok  ' if wrong else 'FAIL'} {disc}: without {control} {len(wrong)} checks fail")
	broken = broken_states(outputs[STATES_DISC][0])
	if not broken:
		failed += 1
		print(f"FAIL {STATES_DISC}: no two states to break")
	for name, lines in broken.items():
		_checks, wrong = check_states(lines, state_calls)
		failed += not wrong
		print(f"{'ok  ' if wrong else 'FAIL'} {STATES_DISC} with {name}: {len(wrong)} checks fail")
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
