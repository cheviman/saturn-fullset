#!/usr/bin/env python3
"""
Name:         sgl_cdc.py
Description:  SGL's CDC functions on libsgl send the CD block's commands of spec/sgl/records/cdc.txt, and return and leave
              the drive as it says (#935)
Version:      0.1.1
Created:      24-12-2026
Modified:     24-12-2026 (0.1.1: a play's address counted from the drive's start of it, whatever its seek takes)
Author:       Sebastian Toyos

    py sdk/tests/sgl_cdc.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_cdc, a project outside sdk/, in a
temporary folder (or --keep's). The disc has the record's two audio tracks, 4 and 6 seconds with 2 of pregap in each.
The record, measured with Sega's CDC on the native, is the reference: each of its calls is made here in its order, and
three things are compared: the words written to CR1 to CR4, read from the native's events between two marks; what the
call returned; and the drive's state after it (status, flgrep, ctladr, tno and idx equal; the frame address equal in a
pause, and within SECTORS while it plays, as the record's frames after a call are "30 to 60"). The frames of a play
are counted from where the drive starts it: the record's emulator took one step for any seek, and one that takes the
console's time (cheviman/saturn-chevoz#284) reads 9 to 52 sectors less 60 frames after the call. Addresses are counted
from track 2, whose place depends on the size of track 1, the program.

Not compared: the state before the first call and after CDC_TgetToc, the program's own boot; the address in the play
from the disc's start (DFL), which goes over track 1, and in NO_ADDRESS's play; and HIRQ's words, which are Janus's: it
clears a play's end flag too, and waits for a reset's end by the same flag SGL clears before it.

The controls are the same disc without one function each, whose lines must differ.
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

RECORD = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records" / "cdc.txt"

# The record's tracks: a square wave of 4 and 6 seconds whose index 1 is two on. satdisc puts those 2 s before each file.
RATE, HZ, LEVEL = 44100, 441, 8000
SECONDS = (2, 4)

FRAMES = 3600
EVENTS_FROM = 840
# The SCU's VER, the marks, and the CD block's CR1 to CR4, in the 27 bits --events prints.
MARK = 0x05FE00C8
COMMAND = (0x05890018, 0x0589001C, 0x05890020, 0x05890024)
ACCESS = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) ")

PLAYING = 3
SECTORS = 8
# Track 2's address in the record (its TOC's second longword), and the lead-out's.
TRACK_2 = 0x156
# The native goes on from where the pickup is with a play whose start is the one that is playing: a rule of its own for
# the ODE's drive (cheviman/saturn-chevoz#142, #253), later than the record. The drive still ends after a second pass.
NO_ADDRESS = ("play the same, mode 1",)
CONTROLS = ("CDC_CdInit", "CDC_CdPlay", "CDC_CdSeek", "CDC_TgetToc")


def expected():
	"""The record's calls: [text, returned, the commands' words, [states after it]], and its ten toc longwords."""
	calls, toc = [], []
	text = RECORD.read_text(encoding="utf-8")
	for line in text.splitlines():
		if line.startswith("#"):
			continue
		m = re.match(r"^(\S.*) -> (-?\d+) \| commands ([^|]*) \|", line)
		if m:
			calls.append([m.group(1), int(m.group(2)), [c.split() for c in m.group(3).strip().split(", ")], []])
		elif line.startswith("  status:"):
			state = [int(line.split("returned ")[1].split()[0]), int(line.split("status=")[1], 16)]
			if calls:
				calls[-1][3].append(state)
		elif line.startswith("   ") and calls:
			name, value = line.strip().split("=")
			calls[-1][3][-1].append(int(value) if name == "fad" else int(value, 16))
		elif line.startswith("  toc"):
			toc.append(line.split("=")[1])
	return calls, toc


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
	"""(the text's lines, the words written to CR1-CR4 between each pair of marks) of a disc."""
	out = base / f"{disc}-sci-out.txt"
	events = base / f"{disc}-events.txt"
	with events.open("w") as file:
		# A CD drive, as the record's: the native's default is the ODE's.
		done = subprocess.run([str(run.path), str(base / "build" / f"{disc}.cue"), str(FRAMES), run.bios, "--sci-out",
			str(out), "--sci-until", "end", "--drive", "console", f"--events={EVENTS_FROM}-{FRAMES}"], stdout=file, stderr=subprocess.PIPE, text=True)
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
		for k, want in enumerate(states):
			state = got[1][k] if k < len(got[1]) else [None] * 7
			checks += 1
			fad = want[6] if want[6] == 0xFFFFFF else want[6] + shift
			# Track 1, where the program left the drive, starts at the same place in every disc.
			if want[4] == 1 or text in NO_ADDRESS:
				same = state[:6] == want[:6]
			elif want[1] == PLAYING and state[6] is not None:
				same = state[:6] == want[:6] and abs(state[6] - fad) <= SECTORS
			else:
				same = state == [*want[:6], fad]
			if not same:
				wrong.append(f"{text}, state {k + 1}: {state}, not {[*want[:6], fad]}")
	return checks, wrong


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
	discs = {"sgl_cdc": "none", **{f"sgl_cdc_no_{name[4:].lower()}": name for name in CONTROLS}}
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
		with ThreadPoolExecutor(max_workers=4) as pool:
			results = dict(zip(discs, pool.map(lambda disc: check(*run_disc(run, base, disc), calls, toc), discs)))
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
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
