#!/usr/bin/env python3
"""
Name:         sgl_model.py
Description:  When libsgl reads a model (#1043) and which SH-2 draws it (#1044), on the native emulator: builds
              sdk/tests/sgl_model against a reference build of the sdk, runs its disc with --sci-out and checks its lines
              against spec/sgl/sprite.md's "When SGL reads a model" and against each other
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

What is checked:
- read: 12 quads called, a wait of 0, 400 or 800 turns, every point's x moved by 20 units, slSynch, 12 frames. The
  commands have the points the models had at the calls, in all 144 quads of each wait: SGL's (#1043; "The points changed
  after the call were never seen in these runs", sprite.md). libsgl until #1043 had the moved ones in all of them;
- hand: 8 frames of sprites, slPutPolygon's and slDispPolygon's cubes under a light and a depth limit of each one's own
  and two windows, with the slave free, busy past slSynch, and busy for a part of the models. The command tables' words
  are the same in the three, and the slave had drawn all 24 of slPutPolygon's models, none, and some of them when the
  calls ended: the same list whichever SH-2 draws a model (#1044).

- asm: 400 random models placed and drawn by libmic3d's SH-2 assembly and by the same file's C (reference.c), which
  mic3d_model.py checks on the PC: no point nor command differs, and no model with points far out goes untold.

The control, --control, moves the points before the calls, gives the busy frames another light and moves a point of each
of asm's models: read, hand's lists and asm must fail, and how many models the slave drew must not.

    py sdk/tests/sgl_model.py <repository's build of the sdk> [--control] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

FRAMES = 6000
SPRITE_MD = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "sprite.md"
SAID = (
	"The points changed after the call were never seen in these runs, but nothing promises it.",
)
QUADS, READ_FRAMES = 12, 12
WAITS = (0, 400, 800)
HAND_FRAMES = 8
# main.c's HAND_MODELS, and the last of the frame's records that is slPutPolygon's: the slave's count goes by records.
MODELS = 30

READ = re.compile(r"^read wait=(\d+) frames=(\d+) old=(\d+) new=(\d+) other=(\d+)$")
ASM = re.compile(r"^asm models=(\d+) points=(\d+) differ=(\d+) far=(\d+) missed=(\d+) commands=(\d+) differ=(\d+)$")
HAND = re.compile(r"^hand (\w+) frame=(\d+) commands=(\d+) hash=([0-9a-f]+) drawn=(\d+)$")


def check(lines):
	"""(name, ok, detail) for each check."""
	out = []
	read = {int(m.group(1)): tuple(map(int, m.groups()[1:])) for m in map(READ.match, lines) if m}
	for wait in WAITS:
		got = read.get(wait)
		if got is None:
			out.append((f"read {wait}", False, "the line didn't come"))
			continue
		frames, old, new, other = got
		out.append((f"read {wait}", got == (READ_FRAMES, QUADS * READ_FRAMES, 0, 0),
			f"{old} quads with the points of the call, {new} with the moved ones, {other} with neither, in {frames} frames"))
	asm = [tuple(map(int, m.groups())) for m in map(ASM.match, lines) if m]
	if len(asm) != 1:
		out.append(("asm", False, "the line didn't come"))
	else:
		models, points, points_differ, far, missed, commands, commands_differ = asm[0]
		out.append(("asm", (points_differ, missed, commands_differ) == (0, 0, 0) and far > 0 and commands > 0,
			f"{points_differ} of {points} points and {commands_differ} of {commands} commands differ in {models} models; "
			f"{missed} of the {far} with points far out untold"))
	hand = {}
	for m in map(HAND.match, lines):
		if m:
			hand.setdefault(m.group(1), {})[int(m.group(2))] = (int(m.group(3)), m.group(4), int(m.group(5)))
	want = set(range(HAND_FRAMES))
	if any(set(hand.get(name, {})) != want for name in ("free", "busy", "some")):
		out.append(("hand", False, "not every line came"))
	else:
		free = {f: v[:2] for f, v in hand["free"].items()}
		out.append(("hand moves", len(set(free.values())) == HAND_FRAMES, f"{len(set(free.values()))} different lists in "
			f"{HAND_FRAMES} frames, {min(v[0] for v in free.values())} to {max(v[0] for v in free.values())} commands"))
		for name in ("busy", "some"):
			same = sum(hand[name][f][:2] == free[f] for f in want)
			out.append((f"hand {name}", same == HAND_FRAMES, f"{same} of {HAND_FRAMES} lists as with the slave free"))
		drawn = {name: [hand[name][f][2] for f in sorted(want)] for name in hand}
		out.append(("drawn free", all(d == MODELS for d in drawn["free"]), f"{drawn['free']} models behind the slave"))
		out.append(("drawn busy", not any(drawn["busy"]), f"{drawn['busy']}"))
		out.append(("drawn some", any(0 < d < MODELS for d in drawn["some"]), f"{drawn['some']}"))
	out.append(("end", "end" in lines, "the program's last line " + ("came" if "end" in lines else "didn't come")))
	return out


def main():
	parser = argparse.ArgumentParser(description="When libsgl reads a model, and on which SH-2 (#1043, #1044).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", action="store_true", help="the points moved before the calls, the busy frames' light")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	said = SPRITE_MD.read_text(encoding="utf-8")
	unsaid = [s for s in SAID if s not in said]
	if unsaid:
		print(f"FAIL sprite.md no longer says: {unsaid[0]}")
		return 1

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_model: {e}")
		return 2
	if run.kind != "native":
		print("sgl_model: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-model-")
		sci_project.build(entries, sdk / "tests" / "sgl_model", base,
			[f"-DSGL_MODEL_CONTROL={'ON' if args.control else 'OFF'}"])
		lines = sci_project.run_disc(run, base, "sgl_model", FRAMES, until="end")
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	results = check(lines)
	for name, ok, detail in results:
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {detail}")

	if args.control:
		fails = {f"read {w}" for w in WAITS} | {"asm", "hand busy", "hand some"}
		wrong = [name for name, ok, _ in results if ok == (name in fails)]
		if wrong or not fails <= {name for name, _, _ in results}:
			print(f"FAIL the control: {', '.join(wrong) or 'a line'} didn't come out as the control's change says")
			return 1
		print("control: asm, read's lines and the busy lists fail and the others pass, as its changes say")
		return 0

	if all(ok for _, ok, _ in results):
		print("sgl_model: a model is drawn with the points of its call, the same on either SH-2")
		return 0
	return 1


if __name__ == "__main__":
	sys.exit(main())
