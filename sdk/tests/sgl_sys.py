#!/usr/bin/env python3
"""
Name:         sgl_sys.py
Description:  SYS_CheckTrack's and SYS_Exit's test on the native emulator (#561): builds sdk/tests/sgl_sys against a
              reference build of the sdk, runs its three discs with --sci-out and --events and checks the CD block's
              commands and whether the call returned
Version:      0.1.1
Created:      14-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              14-12-2026
Author:       Sebastian Toyos

What is checked, each from system.md's SYS_CheckTrack and SYS_Exit (its sentences are checked there word for word,
never copied into the expected values but for the numbers the program uses, which main.c names):
- the CD block's commands the program writes between its two marks, in order, with the last command's CR1..CR4 when
  the last command is the seek (11H);
- every 04H command's CR1..CR4 are zeros (CDC_CdInit with zeros);
- HIRQ's first write is 0BE1H when the program calls SYS_Exit;
- the call returns ("returned" came over the SCI) or leaves as SYS_Exit does (it doesn't).
The marks are reads of the SCU's VER (MARK_ADDRESS) --events prints; only accesses whose master pc is in the program's
range count, and only until the first access from the boot ROM, so the BIOS's CD player's own commands after the
jump don't.

The control, --control cue, builds the disc sgl_sys_absent with the cue alone: that disc returns (the control calls the
cue alone), so its "returns" and "commands" checks must fail and every check of the two other discs must pass.

    py sdk/tests/sgl_sys.py <repository's build of the sdk> [--control cue] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

import framecheck
import sci_project
from sci_out import parse_sci_out

# The program reaches main near frame 855 and slInitSystem lasts some 6 fields.
FRAMES = 1080
# The program's two marks come well after the BIOS hands over near frame 855 and well before frame 1080.
EVENTS_FROM = 780
EVENTS_TO = 1080
SYSTEM_MD = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "system.md"
SAID = (
	"It ends the file transfer that may be going on (commands 75H and 06H), and then reads the disc's table of contents (02H, and 06H to end it).",
	"When the track is there, it moves the pickup to it (command 11H, with the track in CR2's high byte and index 0) and returns.",
	"When it isn't, it leaves for the BIOS's CD player, as SYS_Exit does: its commands go on with 00H, 04H and 75H, and it doesn't return.",
	"The call starts by writing 0BE1 to HIRQ; its first commands to the CD block are then 00H, 04H (CDC_CdInit with zeros) and 75H.",
)
# The SCU's VER, the address the program reads twice to mark the window, in the 27 bits --events prints.
MARK_ADDRESS = 0x05FE00C8
# Janus's cd-block-internal.h: the CD block's registers and the command protocol.
CD_BLOCK_BASE = 0x05890000
HIRQ = CD_BLOCK_BASE + 0x08
CR1 = CD_BLOCK_BASE + 0x18
CR2 = CD_BLOCK_BASE + 0x1C
CR3 = CD_BLOCK_BASE + 0x20
CR4 = CD_BLOCK_BASE + 0x24
# Only accesses whose master pc is in the program's range count. The BIOS's CD player is copied into work RAM and runs
# there too (its commands came from 0602B1xx, measured with 1.01a (U)), so the window also ends at the first access from
# the boot ROM after the first mark: the jump to the CD player goes through it (000040F6 to 000043xx, measured).
BOOT_ROM_END = 0x00100000
PROGRAM_BASE = 0x06004000
HWRAM_END = 0x06100000
ADDRESS_BITS = 0x07FFFFFF
# disc -> (command codes in order, the CR1..CR4 of the last command or None, returns, hirq_first).
EXPECTED = {
	"sgl_sys_there": ([0x75, 0x06, 0x02, 0x06, 0x11], (0x1100, 0x0200, 0x0000, 0x0000), True, False),
	"sgl_sys_absent": ([0x75, 0x06, 0x02, 0x06, 0x00, 0x04, 0x75], None, False, False),
	"sgl_sys_exit": ([0x00, 0x04, 0x75], None, False, True),
}
# SYS_Exit's first HIRQ write.
HIRQ_EXIT = 0x0BE1

ACCESS = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) m=([0-9a-f]+) mc=(\d+)")


def write_track(path):
	"""1 second of silence as the audio track file: 44100 stereo 16-bit little-endian samples, all zero."""
	path.write_bytes(bytes(44100 * 4))


def sci_out_lines(sci_out):
	"""The master's SCI lines, as sci_project.run_disc_frames splits them; a run that left sends none of it."""
	if not sci_out.exists():
		return []
	data = bytes(b for (_frame, cpu, _cycle, b) in parse_sci_out(sci_out) if cpu == "master")
	return [line.decode("ascii", errors="replace") for line in data.split(b"\n")]


def events(run, cue, sci_out, out_dir):
	"""(marks, commands, hirq_first_value) from the emulator's --events and --sci-out."""
	marks = 0
	commands = []
	hirq_first_value = None
	command_started = False
	cr1 = cr2 = cr3 = 0
	stderr_path = out_dir / "stderr.txt"
	# The whole output is read: stopping at the second mark would leave the emulator blocked on a full pipe.
	with open(stderr_path, "w", encoding="utf-8") as stderr_file:
		proc = subprocess.Popen(
			[str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(sci_out),
			 f"--events={EVENTS_FROM}-{EVENTS_TO}"],
			stdout=subprocess.PIPE, stderr=stderr_file, text=True, cwd=out_dir)
		lines = list(proc.stdout)
		proc.wait()
	if proc.returncode != 0:
		raise RuntimeError(f"the emulator exited {proc.returncode}: {stderr_path}")
	for line in lines:
		if marks >= 2:
			break
		m = ACCESS.match(line)
		if m is None:
			continue
		kind, address, value, pc, _mc = m.group(1), int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16), m.group(5)
		if marks == 1 and (pc & ADDRESS_BITS) < BOOT_ROM_END:
			break
		if (pc & ADDRESS_BITS) < PROGRAM_BASE or (pc & ADDRESS_BITS) >= HWRAM_END:
			continue
		if kind == "r" and address == MARK_ADDRESS:
			marks += 1
			continue
		if marks != 1 or kind != "w":
			continue
		if address == HIRQ:
			if hirq_first_value is None and not command_started:
				hirq_first_value = value
		elif address == CR1:
			cr1 = value & 0xFFFF
		elif address == CR2:
			cr2 = value & 0xFFFF
		elif address == CR3:
			cr3 = value & 0xFFFF
		elif address == CR4:
			cr4 = value & 0xFFFF
			commands.append((cr1 >> 8 & 0xFF, (cr1, cr2, cr3, cr4)))
			command_started = True
	return marks, commands, hirq_first_value


def check(disc, marks, commands, hirq, lines):
	"""(name, ok, detail) for each check of this disc."""
	codes, last_crs, returns, hirq_first = EXPECTED[disc]
	got_codes = [code for code, _crs in commands]
	out = []

	ok = got_codes == codes
	detail = (f"got {', '.join(f'{c:02X}' for c in got_codes)}, "
		f"wanted {', '.join(f'{c:02X}' for c in codes)}")
	out.append(("commands", ok, detail))

	if last_crs is not None:
		got = commands[-1][1] if commands else None
		ok = got == last_crs
		got = got or (0, 0, 0, 0)
		detail = (f"got {', '.join(f'{w:04X}' for w in got)}, "
			f"wanted {', '.join(f'{w:04X}' for w in last_crs)}")
		out.append(("last", ok, detail))

	init_crs = [(code, crs) for code, crs in commands if code == 0x04]
	if init_crs or any(c == 0x04 for c in codes):
		ok = all(crs == (0x0400, 0, 0, 0) for _code, crs in init_crs)
		detail = (f"{len(init_crs)} init command(s), "
			f"CRs {', '.join(str(crs) for _c, crs in init_crs)} "
			f"(all (0400, 0, 0, 0) wanted)")
		out.append(("init", ok, detail))

	if hirq_first:
		ok = hirq == HIRQ_EXIT
		detail = f"HIRQ first write {hirq:X}H ({HIRQ_EXIT:X}H wanted)" if hirq is not None else "HIRQ was never written"
		out.append(("hirq", ok, detail))

	returned = "returned" in lines
	ok = (returned and marks >= 2) == returns
	detail = (f"the call {'returned' if returned else 'did not return'} "
		f"({'return' if returns else 'leave'} wanted)")
	out.append(("returns", ok, detail))

	out.append(("start", "start" in lines,
		"the program ran" if "start" in lines else "the program's start line didn't come"))
	return out


def main():
	parser = argparse.ArgumentParser(description="SYS_CheckTrack's and SYS_Exit's test on the native emulator (#561).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", choices=("cue",), help="cue: sgl_sys_absent's disc returns (the control calls the cue alone)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	said = SYSTEM_MD.read_text(encoding="utf-8")
	unsaid = [s for s in SAID if s not in said]
	if unsaid:
		print(f"FAIL system.md no longer says: {unsaid[0]}")
		return 1

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_sys: {e}")
		return 2
	if run.kind != "native":
		print("sgl_sys: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-sys-")
		track = base / "track2.raw"
		write_track(track)
		sci_project.build(entries, sdk / "tests" / "sgl_sys", base,
			[f"-DSGL_SYS_TRACK={track.as_posix()}",
			 "-DSGL_SYS_CONTROL=ON" if args.control else "-DSGL_SYS_CONTROL=OFF"])
		all_results = {}
		for disc in EXPECTED:
			out_dir = base / disc
			out_dir.mkdir(parents=True, exist_ok=True)
			cue = base / "build" / f"{disc}.cue"
			sci_out = base / f"{disc}-sci-out.txt"
			marks, commands, hirq = events(run, cue, sci_out, out_dir)
			lines = sci_out_lines(sci_out)
			all_results[disc] = check(disc, marks, commands, hirq, lines)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	except RuntimeError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	for disc, results in all_results.items():
		for name, ok, detail in results:
			print(f"{'ok  ' if ok else 'FAIL'} {disc} {name}: {detail}")

	if args.control:
		# The control must fail sgl_sys_absent's returns and commands and pass every check of the two other discs.
		wrong = []
		for disc, results in all_results.items():
			for name, ok, _detail in results:
				if disc == "sgl_sys_absent":
					if name in ("returns", "commands") and ok:
						wrong.append(f"{disc} {name} passed")
					elif name not in ("returns", "commands") and not ok:
						wrong.append(f"{disc} {name} failed")
				else:
					if not ok:
						wrong.append(f"{disc} {name} failed")
		if wrong:
			print(f"FAIL the control: {', '.join(wrong)} didn't come out as the control's swap says")
			return 1
		print("control: sgl_sys_absent's returns and commands fail and every check of the two other discs passes, as the swap says")
		return 0

	if all(ok for results in all_results.values() for _name, ok, _detail in results):
		print("sgl_sys: SYS_CheckTrack and SYS_Exit send system.md's commands, and return or leave as it says")
		return 0
	return 1


if __name__ == "__main__":
	sys.exit(main())
