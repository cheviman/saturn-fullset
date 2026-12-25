#!/usr/bin/env python3
"""
Name:         sgl_entries.py
Description:  Smpc_Peripheral and Smpc_Status slSynch by slSynch, and slRequestCommand's queue, on libsgl against
              spec/sgl/records/smpc_entries.txt and smpc_commands.txt (#948)
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_entries.py <build> [--keep FOLDER] [--part entries|commands|controls] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_entries, a project outside sdk/, in a
temporary folder (or --keep's). The records were measured with Sega's SGL on the native; each of their parts is a disc
here, whose calls and inputs this test writes from the record's own lines, and every line is compared.

What is compared: of the entries, each "f N e I" line as it is, and so with a gun on port 1; with one on port 2, each
entry's buttons and its x and y, each in their order, since SGL changes them once every two slSynch and here they come
once each (docs/decisions.md, #948); of the commands, what
each call returned, the status, and the commands the SMPC gets in each frame (COMREG, and IREG0 for INTBACK's), read
from the bus. Differences stated there, and so not compared: with an interval of 1 SGL has no gun, and here it must give
what it gives with 2; SMPC_SETMEM and SMPC_SETTIM are refused; and of the commands waiting SGL sends one or all by the
master's FRC, and here always all, so with the FRC at 8000H or more the frames are the record's and with any other FRC
none may go later than SGL's. The line of the V-blank SGL changes the entries in isn't compared either.

The controls are discs with a copy of a libsgl source with one thing changed (sgl_entries/CMakeLists.txt): each must fail
in the parts named beside it.
"""

import argparse
import json
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

RECORDS = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records"
# The emulator's frame of f 0 with an interval of 1, which the entries' inputs count from.
F0_FRAME = 875
# The frame slInitSystem ends in with no wait before it, and the fields the programs wait for f 0 to be there.
START_FRAME = 856
START_WAIT = 11
# The commands' programs of the record are one frame earlier: the clock's second changes at their f 23.
START_WAIT_COMMANDS = 10
# The slSynch before f 0 in the record's programs: with them f 0 is in F0_FRAME, and the inputs show where they do.
SYNCHS_BEFORE = 10
SYNCHS_BEFORE_GUN = 12
# With an interval of 3 the record's gun program is a field or two later against its input: one here.
START_WAIT_GUN = {1: START_WAIT, 2: START_WAIT, 3: START_WAIT + 1}
# The bus trace's frame of f 0 in smpc_commands.txt.
F0_TRACE = 11
EVENTS_FROM = 850
# Runs at once: the machine's other work comes first.
AT_ONCE = 2
# The commands of the queue's part, none of which stops anything.
QUEUE_COMMANDS = ("SMPC_RESENA", "SMPC_RESDIS")
QUEUE_CODES = {0x19, 0x1A}
GUN_ENABLE = 'STEP(6, (void)slIntBackCancel()); STEP(8, VDP2_EXTEN = 0x0200); {select} STEP(10, (void)slRequestCommand(' \
	"SMPC_GETSTS, SMPC_NO_WAIT));"

MARK = 0x05FE00C8
COMREG = 0x0010001F
IREG0 = 0x00100001
EVENT = re.compile(r"^ev (?:irq l=\d+ v=(\w+)|([rw])\d a=([0-9a-f]+) v=([0-9a-f]+)) ")
VBLANK_IN = 0x40
INTBACK = 0x10

# Each control's parts, by the disc whose plan it runs.
CONTROLS = {"due": "pads_i2", "push": "pads_i1", "mouse": "others_i1", "gun": "gun1_i2", "queue": "queue_8_f10",
	"every": "getsts_intback_running"}


class Disc:
	"""One program: its plan, its interval, its input and what the record says of it."""

	def __init__(self, synchs, steps, interval=1, frc=-1, inputs=(), smem="00000000", before=SYNCHS_BEFORE,
			wait=START_WAIT):
		self.synchs = synchs
		self.steps = steps
		self.interval = interval
		self.frc = frc
		self.inputs = inputs
		self.smem = smem
		self.before = before
		self.wait = wait
		self.want = {}

	def plan(self):
		return (f"#define PLAN_START_WAIT {self.wait}U\n#define PLAN_SYNCHS_BEFORE {self.before}U\n#define PLAN_SYNCHS {self.synchs}U\n#define PLAN_FRC {self.frc}\n#define PLAN {self.steps or '(void)0'}\n")

	def frames(self):
		return F0_FRAME + 15 * self.interval + self.synchs * self.interval


def input_steps(text, from_f):
	"""--input's list from the record's "# input:" line, by f of interval 1 or by frame."""
	steps = []
	for step in text.split(";"):
		at, sets = step.strip().split(": ", 1)
		frame = int(at.split()[-1]) + (F0_FRAME if from_f else 0)
		fields = {}
		for one in sets.split():
			name, value = one.split("=")
			# The bytes are in hexadecimal; what moves and where a gun aims, in decimal.
			if re.fullmatch(r"(pad|key|wheel|an)\d(_\d)?[a-z]?", name):
				fields[name] = int(value, 16)
			elif value in ("True", "False"):
				fields[name] = value == "True"
			else:
				fields[name] = int(value) if re.fullmatch(r"-?\d+", value) else value
		steps.append({"frame": frame, "set": fields})
	return steps


def record_parts(name):
	"""[(title, lines)] of a record."""
	parts = []
	for line in (RECORDS / name).read_text(encoding="utf-8").splitlines():
		if line.startswith("## "):
			parts.append((line[3:], []))
		elif parts:
			parts[-1][1].append(line)
	return parts


def entry_discs():
	discs = {}
	given = None
	for title, lines in record_parts("smpc_entries.txt"):
		for line in lines:
			if line.startswith("# input: ") and "the same" not in line:
				given = line[len("# input: "):]
		wanted = [line for line in lines if line.startswith("f ")]
		interval = int(m.group(1)) if (m := re.search(r"interval (\d)", title)) else 1
		synchs = max((int(line.split()[1]) for line in wanted), default=0) + 1
		if title.startswith("The Stunner"):
			both = "both ports" in title
			ports = (1, 2) if both else (1,) if "port 1" in title else (2,)
			select = " ".join(f"STEP(8, (void)slSetPortSelect{port}(SMPC_SH2_DIRECT));" for port in ports)
			# Every disc goes on to the end of its input: 4 fields a slSynch are enough for the last to show.
			inputs = input_steps(given, False)
			synchs = (inputs[-1]["frame"] - F0_FRAME) // interval + 6
			disc = Disc(synchs, GUN_ENABLE.format(select=select), interval, inputs=inputs,
				before=SYNCHS_BEFORE_GUN, wait=START_WAIT_GUN[interval])
			name = f"gun{'12' if both else ports[0]}_i{interval}"
			wanted = [line for line in wanted if line.split()[3] in ("0", "15")]
			if ports == (1,):
				disc.want["guns"] = wanted
			disc.want["sequence"] = wanted
		elif title.startswith(("Pads", "The same input", "The mouse")):
			name = "others_i1" if title.startswith("The mouse") else f"pads_i{interval}"
			disc = Disc(synchs, "", interval, inputs=input_steps(given, True))
			disc.want["lines"] = wanted
			status = next(line for line in wanted if " status:" in line)
			disc.smem = status[-8:]
		else:
			continue
		discs[name] = disc
	# With an interval of 1 a gun must give what it gives with 2; and SGL's program with both and 3 ended soon, so the
	# end of its input isn't in the record.
	for name in ("gun1", "gun2", "gun12"):
		discs[f"{name}_i1"].inputs = discs[f"{name}_i2"].inputs
		discs[f"{name}_i1"].synchs = discs[f"{name}_i2"].synchs * 2
		discs[f"{name}_i1"].want = {"sequence": discs[f"{name}_i2"].want["sequence"]}
	return discs


def frames_of(text):
	"""{trace frame: its commands} of a queue line's "17:1 18:2"."""
	return {int(a): int(b) for a, b in re.findall(r"(\d+):(\d+)", text)}


def command_discs():
	discs = {}
	for title, lines in record_parts("smpc_commands.txt"):
		if title.startswith("How many"):
			for line in lines:
				one = re.match(r"(\d+) commands asked for at f (\d+): ([\d: ]+)(?:; (\d+) of the calls)?", line)
				each = re.match(r"(\d+) in each(?: of f 5 to 34)?(?:, FRC (\w+))?: (.*)", line)
				if one:
					count, at = int(one.group(1)), int(one.group(2))
					calls = [f"STEP({at}, for (uint32_t i = 0; i < {count}U; i++) {{ CALL_PLAIN(\"queue\", slRequestCommand("
						f"((i & 1U) != 0) ? {QUEUE_COMMANDS[1]} : {QUEUE_COMMANDS[0]}, SMPC_NO_WAIT)); }});"]
					disc = Disc(46, " ".join(calls))
					disc.want["refused"] = int(one.group(4) or 0)
					disc.want["queue"] = frames_of(one.group(3))
					discs[f"queue_{count}_f{at}"] = disc
				else:
					count, frc = int(each.group(1)), each.group(2)
					steps = (f"if ((_f >= 5) && (_f <= 34)) {{ for (uint32_t i = 0; i < {count}U; i++) {{ CALL_PLAIN(\"queue\", "
						f"slRequestCommand(((i & 1U) != 0) ? {QUEUE_COMMANDS[1]} : {QUEUE_COMMANDS[0]}, SMPC_NO_WAIT)); }} }}")
					disc = Disc(52, steps, frc=int(frc, 16) if frc else -1)
					disc.want["queue"] = frames_of(each.group(3))
					disc.want["exact"] = frc is not None and int(frc, 16) >= 0x8000
					discs[f"each_{count}_{frc or 'own'}"] = disc
			continue
		if title.startswith(("SETMEM", "SETTIM")):
			skip = True
		elif title == "the same after slIntBackCancel":
			skip = True
		else:
			skip = False
		if skip:
			continue
		steps = []
		for line in lines:
			m = re.match(r"f (\d+) (.+)=(\w{8})$", line)
			if m:
				name = m.group(2)
				call = f"{name}()" if " " not in name else \
					f"slRequestCommand({name.split()[0]}, {'SMPC_WAIT' if name.endswith(' wait') and 'no wait' not in name else 'SMPC_NO_WAIT'})"
				steps.append(f"STEP({m.group(1)}, CALL(\"{name}\", {call}));")
		disc = Disc(46, " ".join(steps), smem="A1B2C3D4", wait=START_WAIT_COMMANDS)
		disc.want["said"] = [line for line in lines if line.startswith("f ")]
		disc.want["trace"] = [(int(m.group(1)), m.group(2)) for m in (re.match(r"  (\d+) (.*)", line) for line in lines) if m]
		discs[re.sub(r"\W+", "_", title.lower()).strip("_")] = disc
	return discs


def run_disc(run, base, name, disc, events):
	"""(the text's lines, {trace frame: [commands]}) of a disc."""
	frames = disc.frames() + 900
	file = base / f"{name}-input.json"
	extra = ["--smem", disc.smem]
	if disc.inputs:
		file.write_text(json.dumps(disc.inputs), encoding="ascii")
		extra += ["--input", str(file)]
	lines = sci_project.run_disc_frames(run, base, f"sgl_entries_{name}", frames, extra, until="end")
	if not lines or lines[0][0] != START_FRAME + disc.wait:
		raise sci_project.ProjectError(f"FAIL {name}: slInitSystem ended in frame {lines and lines[0][0]}, not "
			f"{START_FRAME + disc.wait}: START_FRAME and START_WAIT place the record's f 0")
	commands = {}
	if events:
		to = F0_FRAME + disc.synchs + 2
		cmd = [str(run.path), str(base / "build" / f"sgl_entries_{name}.cue"), str(to), run.bios, *extra,
			f"--events={EVENTS_FROM}-{to}"]
		done = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
		if done.returncode != 0:
			raise sci_project.ProjectError(f"FAIL {name}: exit {done.returncode}\n{done.stderr[-2000:]}")
		commands = frame_commands(done.stdout)
	return [line for _frame, line in lines], commands


def frame_commands(text):
	"""{trace frame: ["COMREG", or "10/IREG0" for INTBACK's]}: a frame goes from a V-blank-in to the next, and f 0, the
	program's first mark, is in F0_TRACE."""
	frames, marked, ireg0 = [[]], None, 0
	for line in text.splitlines():
		m = EVENT.match(line)
		if not m:
			continue
		if m.group(1):
			if int(m.group(1), 16) == VBLANK_IN:
				frames.append([])
			continue
		address, value = int(m.group(3), 16), int(m.group(4), 16) & 0xFF
		if m.group(2) == "r":
			if address == MARK and marked is None:
				marked = len(frames) - 1
		elif address == IREG0:
			ireg0 = value
		elif address == COMREG:
			frames[-1].append(f"{value:X}/{ireg0:X}" if value == INTBACK else f"{value:X}")
	if marked is None:
		return {}
	return {i - marked + F0_TRACE: commands for i, commands in enumerate(frames)}


def trace_commands(text):
	"""As frame_commands' list, of a line of the record's trace."""
	commands, ireg0 = [], "0"
	for name, value in re.findall(r"\b(IREG0|COMREG)=(\w+)@", text):
		if name == "IREG0":
			ireg0 = value
		else:
			commands.append(f"{value}/{ireg0}" if value == "10" else value)
	return commands


def values(lines, entry, part):
	"""An entry's values in the order they came, without the F0H id SGL gives at times (peripheral.md), and without the
	ones that repeat: part 0 is its id, data, push and pull, and part 1 where the gun aims."""
	got = []
	for line in lines:
		m = re.match(rf"f \d+ e {entry} :(\w{{16}})(\w+)$", line)
		if m and not m.group(1).startswith("F0") and (not got or got[-1] != m.group(part + 1)):
			got.append(m.group(part + 1))
	return got


def compare(want, got):
	"""The first differences of two lists of lines."""
	return [f"{'record' if line in want else 'here'}: {line}" for line in
		[w for w in want if w not in got] + [g for g in got if g not in want]] or \
		(["the same lines in another order"] if want != got else [])


def check(disc, lines, commands):
	"""(how many things were compared, the ones that differ)."""
	count, wrong = 0, []
	lines = lines[lines.index("start") + 1:] if "start" in lines else []
	if not lines:
		return 1, ["no text"]
	want = disc.want
	if "lines" in want:
		count += len(want["lines"])
		wrong += compare(want["lines"], [line for line in lines if re.match(r"f \d+ (e|status)", line) and
			int(line.split()[1]) < disc.synchs])
	if "guns" in want:
		count += len(want["guns"])
		wrong += compare(want["guns"], [line for line in lines if re.match(r"f \d+ e (0|15) ", line)])
	if "sequence" in want:
		for entry, part in ((0, 0), (0, 1), (15, 0), (15, 1)):
			mine, theirs = values(lines, entry, part), values(want["sequence"], entry, part)
			count += len(theirs)
			for i in range(max(len(mine), len(theirs))):
				pair = [side[i] if i < len(side) else "nothing" for side in (theirs, mine)]
				if pair[0] != pair[1]:
					wrong.append(f"entry {entry}, {'x and y' if part else 'buttons'} {i}: record {pair[0]}, here {pair[1]}")
	if "said" in want:
		count += len(want["said"])
		wrong += compare(want["said"], [line for line in lines if re.match(r"f \d+ (status|\w+)", line) and " e " not in line])
	if "trace" in want:
		theirs, last = dict(want["trace"]), []
		# The commands that waited, up to each frame: here in the record's order and none later than the record's; the
		# INTBACK's in the record's own frame, after them.
		sent, asked = [], []
		for frame in range(min(theirs), disc.synchs + F0_TRACE):
			last = trace_commands(theirs[frame]) if frame in theirs else last
			mine = commands.get(frame, [])
			sent += [command for command in mine if "/" not in command]
			asked += [command for command in last if "/" not in command]
			intbacks = [command for command in last if "/" in command]
			count += 1
			if sent[:len(asked)] != asked or mine[len(mine) - len(intbacks):] != intbacks or \
					len([command for command in mine if "/" in command]) != len(intbacks):
				wrong.append(f"frame {frame}: record {last}, here {mine}")
		count += 1
		if sent != asked:
			wrong.append(f"in all: record {asked}, here {sent}")
	if "queue" in want:
		mine = {frame: sum(int(c.split("/")[0], 16) in QUEUE_CODES for c in cs) for frame, cs in commands.items()}
		refused = sum(line.endswith("queue=FFFFFFFF") for line in lines)
		sent, asked = 0, 0
		for frame in range(F0_TRACE, max(max(mine), max(want["queue"])) + 1):
			sent += mine.get(frame, 0)
			asked += want["queue"].get(frame, 0)
			count += 1
			if want.get("exact") and mine.get(frame, 0) != want["queue"].get(frame, 0):
				wrong.append(f"frame {frame}: record {want['queue'].get(frame, 0)}, here {mine.get(frame, 0)}")
			elif sent < asked:
				wrong.append(f"up to frame {frame}: record {asked}, here {sent}")
		count += 1
		if "refused" in want and refused != want["refused"]:
			wrong.append(f"refused: record {want['refused']}, here {refused}")
		if "refused" in want and sent != asked:
			wrong.append(f"in all: record {asked}, here {sent}")
	return count, wrong


def main():
	parser = argparse.ArgumentParser(description="libsgl's peripheral entries and SMPC commands against spec/'s records (#948).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	parser.add_argument("--part", choices=("entries", "commands", "controls"), help="one part alone")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_entries: {e}")
		return 2
	if run.kind != "native":
		print("sgl_entries: --events and --sci-out are the native emulator's (chevoz_headless)")
		return 2

	entries, commands = entry_discs(), command_discs()
	plans = {**entries, **commands}
	discs = {}   # {disc: (its plan's name, its control)}
	if args.part in (None, "entries"):
		discs.update({name: (name, "none") for name in entries})
	if args.part in (None, "commands"):
		discs.update({name: (name, "none") for name in commands})
	if args.part in (None, "controls"):
		discs.update({f"no_{control}": (name, control) for control, name in CONTROLS.items()})

	base = None
	failed = 0
	try:
		_sdk, cache = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-entries-")
		folder = base / "plans"
		folder.mkdir(exist_ok=True)
		for name in {plan for plan, _control in discs.values()}:
			(folder / f"{name}.h").write_text(plans[name].plan(), encoding="ascii", newline="\n")
		listed = ";".join(f"sgl_entries_{disc}={plan}.h={plans[plan].interval}={control}"
			for disc, (plan, control) in discs.items())
		sci_project.build(cache, Path(__file__).resolve().parent / "sgl_entries", base,
			[f"-DSGL_ENTRIES_DISCS={listed}", f"-DSGL_ENTRIES_FOLDER={folder.as_posix()}"])

		def one(disc):
			plan = discs[disc][0]
			return check(plans[plan], *run_disc(run, base, disc, plans[plan], plan in commands))

		with ThreadPoolExecutor(max_workers=AT_ONCE) as pool:
			for disc, (count, wrong) in zip(discs, pool.map(one, discs)):
				control = discs[disc][1] != "none"
				bad = (not wrong) if control else bool(wrong)
				failed += bad
				print(f"{'FAIL' if bad else 'ok  '} {disc}: {count - min(count, len(wrong))} of {count}", flush=True)
				for line in wrong[:1 if control else 12]:
					print(f"     {line}", flush=True)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)
	print("PASS" if failed == 0 else f"FAIL {failed} of {len(discs)}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
