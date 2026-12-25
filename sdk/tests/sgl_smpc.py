#!/usr/bin/env python3
"""
Name:         sgl_smpc.py
Description:  The port functions and slRequestCommand on libsgl write the SMPC's registers and return what
              spec/sgl/records/smpc_ports.txt says, and Smpc_Peripheral and Smpc_Status hold what is connected (#932)
Version:      0.2.0
Created:      21-12-2026
Modified:     25-12-2026 (0.2.0: the mouse's entry as SGL's, #948)
Author:       Sebastian Toyos

    py sdk/tests/sgl_smpc.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_smpc, a project outside sdk/, in a
temporary folder (or --keep's). The reference is the record, measured with Sega's SGL on the native. Each of its parts
is a program here, whose calls this test writes from the record's lines; each call runs between two reads of the SCU's
VER, which --events prints, so what it writes to and reads from the SMPC's registers is read from the bus. Checked for
each: the register accesses during the call, what it returned, and COMREG in the frames after it, which says whether the
INTBACK goes on and when a command queued for the next V-blank is sent. slRequestCommand's lines are one program, but
those whose command stops the machine or a CPU, one each.

Left out by name, both stated differences (docs/decisions.md, #948): SGL's EXLE 01 in every frame with a port in direct
mode, a gun's latch, which here is written only with a gun there; and commands 15 and 16, SMPC_SETMEM and SMPC_SETTIM,
which are refused.

The peripherals' part is what a program sees with several at once (records/smpc_entries.txt's rules, which
sgl_entries.py checks slSynch by slSynch): the pads, the mouse and the analog pad are put in the native's ports by
--input, and the data is the peripheral's own bytes (Sega's SMPC manual ST-169-R1, 3.4's formats). The status's date
must be one whose week day is right, and SMEM what --smem gave.

Thirteen more discs are the controls, each without one of the functions or variables: its lines must fail.
"""

import argparse
import datetime
import json
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

RECORD = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records" / "smpc_ports.txt"

# A program reaches main near frame 855 (#832) and the longest makes its calls in some 100 frames.
FRAMES = 1150
EVENTS_FROM = 840
# A program that stops something makes its call near frame 860. Run on, SSHON's slave, restarted with no code of its own,
# writes registers without end: 1.2 GB of events by frame 1150.
STOP_FRAMES = 875
DISCS_AT_ONCE = 12

# The SCU's VER (SCU User's Manual), read only by the program's marks, in the 27 bits --events prints.
MARK = 0x05FE00C8
# The SMPC's registers a call may touch (ST-169-R1, the register map).
REGISTERS = {0x00100001 + 2 * i: f"IREG{i}" for i in range(7)}
REGISTERS.update({0x0010001F: "COMREG", 0x00100075: "PDR1", 0x00100077: "PDR2", 0x00100079: "DDR1", 0x0010007B: "DDR2",
	0x0010007D: "IOSEL", 0x0010007F: "EXLE"})
ACCESS = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) ")
VOID = ("slSetPortData1", "slSetPortData2")

# slRequestCommand's commands that stop the machine or a CPU: SSHON, SSHOFF, SYSRES and NMIREQ.
STOPS = (1, 2, 7, 10)
# SETSMEM and SETTIME, which libsgl refuses (smpc.c).
UNKNOWN = (15, 16)

# What each reading of the mouse adds to its entry's x and y: x + 20 - 256 and y - 7 (peripheral.md: the native sends -20
# as sign and size, and SGL reads two's complement). The first the program says may already hold a few.
MOUSE_LINE = re.compile(r"entry 15 id E3 data A3FF bytes (\w\w) (\w\w) (\w\w) (\w\w)")
MOUSE_X, MOUSE_Y = 20 - 256, -7

SMEM = "12345678"
# What is plugged in and pressed, by frame.
INPUT = (
	{"frame": 1000, "set": {"peripheral1": "pad", "pad1a": 0xF7, "pad1b": 0x7F,
		"peripheral2": "mouse", "mouse2btn": 0x9, "mouse2dx": -20, "mouse2dy": 7}},
	{"frame": 1050, "set": {"peripheral1": "6p", "peripheral1_1": "pad", "pad1_1a": 0xFB, "pad1_1b": 0xFF,
		"peripheral1_3": "pad", "pad1_3a": 0xFF, "pad1_3b": 0xBF,
		"peripheral2": "pad3d", "pad2a": 0xFF, "pad2b": 0xF7, "an2x": 0x20, "an2y": 0xC0, "an2r": 0xFF, "an2l": 0x10}},
)
# What the entries must say, each line at least once. The mouse's START and left button are bits 11 and 10, its direction
# 14 (x below 0) and 12 (y above 0).
ENTRIES = (
	"entry 0 id 02 data FFFF",
	"entry 0 id 02 data F77F",
	"entry 0 id 02 data FBFF",
	"entry 2 id 02 data FFBF",
	"entry 15 id E3 data A3FF",
	"entry 15 id 16 data FFF7 bytes 20 C0 FF 10",
)


class Call:
	"""One of the record's calls: its C text, what it must return (None: nothing said) and must do."""

	def __init__(self, text, returned, during, after=None):
		self.text = text
		# The record's is all of R0; libsgl's functions return the interface's _Bool, whose true is 1.
		self.returned = "00000001" if returned == "FFFFFFFF" else returned
		self.during = during
		self.after = after   # COMREG's writes in the frames after, or None when only "during" is said

	def line(self):
		void = self.text.startswith(VOID)
		return f"{'CALL_VOID' if void else 'CALL'}({self.text});"


def record_programs():
	"""{file: its Calls}, from the record: a file for each of its four parts, one for the requests that go on, and one
	for each that stops something."""
	parts, part, requests = [], None, []
	for line in RECORD.read_text(encoding="utf-8").splitlines():
		if line.startswith("["):
			part = []
			parts.append(part)
		elif line.startswith("slRequestCommand"):
			m = re.match(r"slRequestCommand\((\d+), (\d)\)( after slIntBackCancel)? -> (\w+) \| COMREG during: ([^|]*) \| "
				r"COMREG after, about 2 frames: ([^|]*) \|", line)
			words = [[] if m.group(i).strip() == "none" else m.group(i).split() for i in (5, 6)]
			requests.append((int(m.group(1)), int(m.group(2)), m.group(3) is not None, m.group(4),
				[f"write COMREG {v}" for v in words[0]], words[1]))
		elif not line.startswith("#"):
			m = re.match(r"(\w+\([^)]*\))(?: -> (\w+))? \| during: ([^|]*) \|[^|]*\| only without it: (.*)", line)
			during = [] if m.group(3) == "none" else m.group(3).split(", ")
			# With the INTBACK going on every frame's command is its own, and with it cancelled there is none.
			part.append(Call(m.group(1), m.group(2), during, [] if "COMREG" in m.group(4) else ["10", "10"]))

	programs = {f"ports_{i + 1}.inc": calls for i, calls in enumerate(parts)}
	going, cancelled = [], [Call("slIntBackCancel()", None, [], None)]
	for command, wait, cancel, returned, during, after in requests:
		if command in UNKNOWN:
			continue
		call = Call(f"slRequestCommand({command}, {wait})", returned, during, after)
		if command in STOPS:
			# What comes after the command itself is the stopped machine's: only the command is compared.
			call.returned = None
			call.after = after[:1] if after else None
			name = f"stop_{command}{'_cancelled' if cancel else ''}.inc"
			programs[name] = [Call("slIntBackCancel()", None, [], None), call] if cancel else [call]
		else:
			(cancelled if cancel else going).append(call)
	programs["requests.inc"] = going + cancelled
	return programs


def run_disc(run, base, disc, frames=FRAMES, extra=(), events=False):
	"""(the text's lines, the accesses between marks: [during, after, during, ...]) of a disc."""
	options = list(extra)
	if events:
		options.append(f"--events={EVENTS_FROM}-{frames}")
	out = base / f"{disc}-sci-out.txt"
	done = subprocess.run([str(run.path), str(base / "build" / f"{disc}.cue"), str(frames), run.bios, "--sci-out", str(out),
		*options], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
	if done.returncode != 0:
		raise sci_project.ProjectError(f"FAIL {disc}: exit {done.returncode}\n{done.stderr[-2000:]}")
	text = bytes(b for _frame, cpu, _cycle, b in sci_project.parse_sci_out(out) if cpu == "master")
	segments = []
	for line in done.stdout.splitlines():
		m = ACCESS.match(line)
		if not m:
			continue
		address, value = int(m.group(2), 16), int(m.group(3), 16)
		if m.group(1) == "r" and address == MARK:
			segments.append([])
		elif segments and address in REGISTERS:
			segments[-1].append(f"{'read' if m.group(1) == 'r' else 'write'} {REGISTERS[address]} {value & 0xFF:02X}")
	return text.decode("ascii", errors="replace").splitlines(), segments


def check_calls(calls, lines, segments):
	"""(checks, the ones that fail)."""
	wrong = []
	checks = 0
	returned = lines[lines.index("start") + 1:] if "start" in lines else []
	for i, call in enumerate(calls):
		during = segments[2 * i] if 2 * i < len(segments) else None
		after = segments[2 * i + 1] if 2 * i + 1 < len(segments) else (segments[-1] if call.returned is None and segments
			else None)
		checks += 1
		if during != call.during:
			wrong.append(f"{call.text}: during {during}, not {call.during}")
		if call.after is not None:
			commands = [a.split()[2] for a in after or [] if a.startswith("write COMREG")]
			checks += 1
			same = not commands if not call.after else commands[:len(call.after)] == call.after
			if not same:
				wrong.append(f"{call.text}: COMREG after {commands}, not {call.after}")
		if call.returned is not None and not call.text.startswith(VOID):
			checks += 1
			got = returned[i] if i < len(returned) else None
			if got != call.returned:
				wrong.append(f"{call.text}: returned {got}, not {call.returned}")
	return checks, wrong


def check_peripherals(lines):
	wrong = [f"no line: {want}" for want in ENTRIES if not any(line.startswith(want) for line in lines)]
	status = next((line for line in lines if line.startswith("status")), "")
	m = re.fullmatch(r"status year (\d{4}) month (\w)(\w) date (\d\d) smem (\w+)", status)
	try:
		day = datetime.date(int(m.group(1)), int(m.group(3), 16), int(m.group(4)))
		# The SMPC counts the days of the week from Sunday, 0 (ST-169-R1, INTBACK's OREG3).
		if day.isoweekday() % 7 != int(m.group(2), 16):
			wrong.append(f"{day} isn't day {m.group(2)} of the week")
		if m.group(5) != SMEM:
			wrong.append(f"SMEM {m.group(5)}, not {SMEM}")
	except (AttributeError, ValueError):
		wrong.append(f"no date: {status!r}")
	points = [[int(a + b, 16) - ((int(a, 16) >> 7) << 16) for a, b in ((m.group(1), m.group(2)), (m.group(3), m.group(4)))]
		for m in map(MOUSE_LINE.match, lines) if m]
	readings = [x // MOUSE_X for x, _y in points]
	if not points or readings[0] < 1 or readings != sorted(set(readings)) or \
			any((x, y) != (n * MOUSE_X, n * MOUSE_Y) for (x, y), n in zip(points, readings)):
		wrong.append(f"the mouse's x and y aren't {MOUSE_X} and {MOUSE_Y} a reading: {points}")
	return len(ENTRIES) + 3, wrong


def main():
	parser = argparse.ArgumentParser(description="libsgl's SMPC functions against spec/'s record (#932).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_smpc: {e}")
		return 2
	if run.kind != "native":
		print("sgl_smpc: --events and --sci-out are the native emulator's (chevoz_headless)")
		return 2

	programs = record_programs()
	parts = [name for name in programs if name.startswith("ports_")]
	discs = {f"sgl_smpc_{name[:-4]}": (name, "none") for name in programs}
	discs["sgl_smpc_peripherals"] = ("none", "none")
	for calls, functions in ((parts[0], ("slSetPortData1", "slSetPortData2")),
			(parts[1], ("slSetPortExt1", "slSetPortExt2", "slSetPortSelect1", "slSetPortSelect2")),
			(parts[3], ("slSetPortDir1", "slSetPortDir2", "slGetPortData1", "slGetPortData2")),
			("requests.inc", ("slRequestCommand",)), ("none", ("Smpc_Peripheral", "Smpc_Status"))):
		discs.update({f"sgl_smpc_no_{function}": (calls, function) for function in functions})

	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-smpc-")
		folder = base / "calls"
		folder.mkdir(exist_ok=True)
		for name, calls in programs.items():
			(folder / name).write_text("".join(call.line() + "\n" for call in calls), encoding="ascii", newline="\n")
		(base / "input.json").write_text(json.dumps(INPUT), encoding="ascii")
		listed = ";".join(f"{disc}={calls}={control}" for disc, (calls, control) in discs.items())
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_smpc", base,
			[f"-DSGL_SMPC_DISCS={listed}", f"-DSGL_SMPC_FOLDER={folder.as_posix()}"])

		def check(disc):
			calls = discs[disc][0]
			if calls == "none":
				lines, _ = run_disc(run, base, disc, extra=("--input", str(base / "input.json"), "--smem", SMEM))
				return check_peripherals(lines)
			frames = STOP_FRAMES if calls.startswith("stop_") else FRAMES
			return check_calls(programs[calls], *run_disc(run, base, disc, frames, events=True))

		with ThreadPoolExecutor(max_workers=DISCS_AT_ONCE) as pool:
			results = dict(zip(discs, pool.map(check, discs)))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for disc, (checks, wrong) in results.items():
		control = discs[disc][1]
		if control == "none":
			failed += bool(wrong)
			print(f"{'FAIL' if wrong else 'ok  '} {disc}: {checks - len(wrong)} of {checks}")
			for line in wrong[:12]:
				print(f"     {line}")
		else:
			# Its own lines must be among the ones that fail, not only some other's.
			own = [line for line in wrong if control in line or control.startswith("Smpc_")]
			failed += not own
			print(f"{'ok  ' if own else 'FAIL'} {disc}: without {control} {len(own)} checks fail")
	print("PASS" if failed == 0 else f"FAIL {failed} of {len(discs)}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
