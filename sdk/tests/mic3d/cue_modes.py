# Name:         cue_modes.py
# Description:  The faces libmic3d's Gouraud depth cue leaves alone (#1237). Runs cue_modes.c's discs, with the cue and
#               without it, and compares the command lists they leave in VDP1 VRAM command by command: a face the cue
#               takes is the one drawn without it but for CMDPMOD's Gouraud bit and a CMDGRDA of the cue's tables; a
#               face it leaves alone (mic3d.h, beside render_depth_cue_set) is the one drawn without it, word by word,
#               its Gouraud table's entries where the table is one of the pool's; and no command has colour calculation
#               5. On one CPU, split, by render_meshes_xform and lit flat. With --control it runs the disc linked with a copy
#               of libmic3d's render.c whose cue takes every face, which must fail the check.
#
#                   py sdk/tests/mic3d/cue_modes.py <build> [--control] [emulator options]
# Version:      0.1.0
# Created:      30-12-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import chipcheck
import framecheck
import projection

HERE = pathlib.Path(__file__).resolve().parent
FRAMES = 1380
# The disc without the cue each disc with it is compared with.
PAIRS = (("mic3d_cue_modes", "mic3d_cue_modes_off"), ("mic3d_cue_modes_two_cpus", "mic3d_cue_modes_off"),
	("mic3d_cue_modes_batch", "mic3d_cue_modes_batch_off"), ("mic3d_cue_modes_flat", "mic3d_cue_modes_flat_off"))
CONTROL = "mic3d_cue_modes_control"
# A command table's words, all but its last: CTRL LINK PMOD COLR SRCA SIZE, four vertices, GRDA.
WORDS = 15
CTRL, LINK, PMOD, COLR, SRCA, SIZE, GRDA = 0, 1, 2, 3, 4, 5, 14
# VDP1 User's Manual ST-013-R3: a textured command's Comm (6.1), CMDPMOD (6.3).
COMM_SPRITE_LAST = 3
GOURAUD = 0x0004
MSB_ON = 0x8000


def run_disc(args, build, disc, out):
	run = framecheck.resolve_run(args)
	out.mkdir(parents=True, exist_ok=True)
	code, _, stderr = framecheck.run_emulator(run, str(build / (disc + ".cue")), FRAMES, out / "frame.png", None,
		out / "dump", extra_args=[])
	if code not in (0, 1):
		print("cue_modes: %s on %s, exit %d\n%s" % (run.kind, disc, code, stderr))
		sys.exit(2)
	return chipcheck.read_dump("cue_modes", out, stderr)["vdp1-vram"]


def commands(vram):
	"""The list's drawing commands from libmic3d's first table on, each its words, in the order the VDP1 reads them."""
	walked, broken = chipcheck.walk_list(vram)
	if broken:
		raise SystemExit("cue_modes: VDP1 list: %s" % broken)
	return [tuple(int.from_bytes(vram[t * 32 + 2 * w:t * 32 + 2 * w + 2], "big") for w in range(WORDS))
		for t, drawn in walked if drawn and t >= projection.FIRST_TABLE]


def textured(c):
	return (c[CTRL] & 0xF) <= COMM_SPRITE_LAST


def takes(c):
	"""mic3d.h's rule, on a command drawn without the cue."""
	if c[PMOD] & MSB_ON or c[PMOD] & 3 == 1:
		return False
	if textured(c):
		return (c[PMOD] >> 3) & 7 in (1, 5)
	return bool(c[COLR] & 0x8000)


def kind_of(s, c):
	"""The scene's kind a command draws, or None: the wall's."""
	if textured(c):
		return (c[SRCA] * 8 - s["TEXTURE_VRAM"]) // s["TEXTURE_BLOCK"]
	kinds = s["kinds"]
	for k in range(s["KINDS"]):
		if not s["KIND_TEXTURED"] & (1 << k) and kinds[2 * k + 1] == c[COLR]:
			return k
	return None


def check(s, on, on_vram, off, off_vram):
	fails = []
	pool = range(s["POOL_VRAM"] // 8, s["POOL_VRAM"] // 8 + s["POOL_COUNT"])
	cue = range(s["CUE_VRAM"] // 8, s["CUE_VRAM"] // 8 + s["CUE_COUNT"])
	prohibited = [c for c in on if c[PMOD] & 7 == 5]
	if prohibited:
		fails.append("FAIL %d commands of colour calculation 5, the first CMDPMOD 0x%04X CMDCOLR 0x%04X, kind %s" % (
			len(prohibited), prohibited[0][PMOD], prohibited[0][COLR], kind_of(s, prohibited[0])))
	if len(on) != len(off):
		return fails + ["FAIL %d commands with the cue, %d without it" % (len(on), len(off))]
	for i, (a, b) in enumerate(zip(on, off)):
		# Not CMDLINK: the commands are compared in the order the VDP1 reads them, and the split takes their tables in
		# another. An untextured command's CMDSRCA and CMDSIZE are what its table had
		words = [w for w in range(WORDS) if w not in (LINK, PMOD, GRDA) and (textured(b) or w not in (SRCA, SIZE))]
		bad = ["word %d 0x%04X, 0x%04X without the cue" % (w, a[w], b[w]) for w in words if a[w] != b[w]]
		if takes(b):
			if a[PMOD] != b[PMOD] | GOURAUD:
				bad.append("cued, CMDPMOD 0x%04X, 0x%04X without the cue" % (a[PMOD], b[PMOD]))
			if a[GRDA] not in cue:
				bad.append("cued, CMDGRDA 0x%04X is no table of the cue's" % a[GRDA])
		else:
			if a[PMOD] != b[PMOD]:
				bad.append("left alone, CMDPMOD 0x%04X, 0x%04X without the cue" % (a[PMOD], b[PMOD]))
			if b[GRDA] in pool and a[GRDA] in pool:
				ta, tb = on_vram[a[GRDA] * 8:a[GRDA] * 8 + 8], off_vram[b[GRDA] * 8:b[GRDA] * 8 + 8]
				if ta != tb:
					bad.append("left alone, its table %s, %s without the cue" % (ta.hex(), tb.hex()))
			elif a[GRDA] != b[GRDA]:
				bad.append("left alone, CMDGRDA 0x%04X, 0x%04X without the cue" % (a[GRDA], b[GRDA]))
		if bad:
			fails.append("FAIL command %d, kind %s: %s" % (i, kind_of(s, b), "; ".join(bad)))
	return fails


def census(s, off):
	"""Each kind's commands, and those of them cut at the inner guard or the guard planes and turned. A kind that isn't
	drawn would pass every comparison."""
	fails = []
	count = [0] * s["KINDS"]
	for c in off:
		k = kind_of(s, c)
		if k is not None:
			count[k] += 1
	print("ok   commands of each kind: %s" % " ".join("%d" % n for n in count))
	for k, n in enumerate(count):
		if n < s["ROWS"] + 1:
			fails.append("FAIL kind %d has %d commands, fewer than its %d faces" % (k, n, s["ROWS"] + 1))
	return fails


def main(argv):
	parser = argparse.ArgumentParser(description="Check the faces libmic3d's depth cue leaves alone (#1237).")
	parser.add_argument("build", help="the sdk's build folder")
	parser.add_argument("--control", action="store_true", help="run the control, which must fail")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output folder (default: <build>/tests/mic3d/cue_modes[_control])")
	args = parser.parse_args(argv)

	s = chipcheck.read_scene(str(HERE / "cue_modes.h"))
	discs = pathlib.Path(args.build) / "tests" / "mic3d"
	out = pathlib.Path(args.out) if args.out else discs / ("cue_modes_control" if args.control else "cue_modes")

	runs = {}

	def run(disc):
		if disc not in runs:
			vram = run_disc(args, discs, disc, out / disc)
			runs[disc] = (commands(vram), vram)
		return runs[disc]

	if args.control:
		on, on_vram = run(CONTROL)
		off, off_vram = run(PAIRS[0][1])
		fails = check(s, on, on_vram, off, off_vram)
		for line in fails[:6]:
			print("       " + line)
		# What it must fail by: the prohibited calculation itself
		calculation = any("colour calculation 5" in line for line in fails)
		print("cue_modes: the control failed as it must (%d places)" % len(fails) if calculation else
			"cue_modes: FAIL the control has no command of colour calculation 5")
		return 0 if calculation else 1

	fails = census(s, run(PAIRS[0][1])[0])
	for disc, plain in PAIRS:
		on, on_vram = run(disc)
		off, off_vram = run(plain)
		found = check(s, on, on_vram, off, off_vram)
		cued = sum(1 for c in off if takes(c))
		if not found:
			print("ok   %s: %d commands, %d cued and %d left alone" % (disc, len(on), cued, len(on) - cued))
		fails += ["%s: %s" % (disc, line) for line in found]
	for line in fails[:16]:
		print(line)
	if len(fails) > 16:
		print("FAIL ... %d places in all" % len(fails))
	print("cue_modes: failed" if fails else "cue_modes: passed")
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
