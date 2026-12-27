# Name:         planes_shared.py
# Description:  The check of two screens that read the same characters (#1057): runs planes_shared, whose NBG0 and NBG1
#               are over the same 256 KB of 256-colour tiles as plane_banks_set planned them, and checks the cycle
#               patterns by plane_banks.py's rules and every dot of the frame, worked out from scene.h. Then the
#               controls: the same set with nothing shared must stop on plane_banks_set's assert, and the frame with
#               NBG1's character reads left out must fail. Then the 2D layer's planes over one tile set (#1067): the
#               same scene and one whose set ends in the middle of a bank, by the same checks and with the tiles in
#               VRAM once; and two that must stop on an assert, a set each and a set shared with a later plane. Then the
#               same scene as two of libgame2d's tile maps (#1074), and two maps with a set each, which must stop.
# Version:      0.3.0
# Created:      26-12-2026
# Modified:     26-12-2026 (0.3.0: libgame2d's maps, #1074; 0.2.0: the 2D layer's planes, #1067)
# Author:       Sebastian Toyos

import argparse
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent), str(HERE.parent / "layer2d")]

import chipcheck
import pieces
import plane_banks

# Counted from power on: the program starts near frame 855 (framecheck.py) and takes some frames to make the tiles.
FRAMES = 1300
WIDTH, HEIGHT = 320, 224
TILE_DOTS = 16
PAGE_BYTES = 0x1000
TILE_BYTES = 0x100
# The VDP2's cycle pattern registers, A0's to B1's, from CYCA0L (10H, p. 38).
CYCP = 0x10
APART_SAYS = "plane_banks: NBG1's data fits in no bank"
LATER_SAYS = "plane: a tile set shared with no earlier plane that has one of its own"
# What the layer keeps of each bank (PLANE_LAYER_CONFIG_DEFAULT), and what it rounds a set larger than a bank up to
# (scroll_plane.h).
LAYER_KEPT = (0, 0, 0, 0x4000)
LAYER_ROUND = 0x4000
# The bank libgame2d has its maps' names in, with timings for the CPU (tile_map.c's NAMES_BANK).
GAME_NAMES = 3


def code(scene, t, x, y):
	return 1 + (t * scene["CODE_T"] + x * scene["CODE_X"] + y * scene["CODE_Y"]) % scene["CODES"]


def frame(scene, tiles):
	"""scene.h's frame in 5 bits a channel: NBG0's tile, and NBG1's where that one is transparent. tiles: each one's."""
	def dot(x, y):
		mx, my = x // TILE_DOTS, y // TILE_DOTS
		k = (mx + my) & 1
		t = 1 + (mx * scene["NBG%d_X" % k] + my * scene["NBG%d_Y" % k] + scene["NBG%d_FIRST" % k]) % (tiles[k] - 1)
		c = code(scene, t, x % TILE_DOTS, y % TILE_DOTS)
		return c % 32, c * scene["GREEN_NUM"] // scene["GREEN_DEN"] % 32, 31 - c // scene["BLUE_DEN"]

	return [[dot(x, y) for x in range(WIDTH)] for y in range(HEIGHT)]


def cycles(sizes, regs, kept=(0, 0, 0, 0), names=None):
	"""The cycle patterns against plane_banks.py's rules, with the data in the plan's banks: (the faults, the characters'
	bank). sizes: the bytes of characters NBG0 and NBG1 read. names: the bank of both planes' names, which the CPU
	writes in the display, or None for the plan's."""
	sc = plane_banks.screens([plane_banks.screen(colours=256, pn_size=PAGE_BYTES, cg_size=sizes[0], pn_bank=names),
		plane_banks.screen(colours=256, pn_size=PAGE_BYTES, cg_size=sizes[1], pn_bank=names, cg_shared=0),
		plane_banks.OFF, plane_banks.OFF], reserved=kept, cpu_banks=() if names is None else (names,))
	words = [int.from_bytes(regs[CYCP + 4 * b:CYCP + 4 * b + 4], "big") for b in range(plane_banks.BANKS)]
	plan = plane_banks.plan_for(sc)
	print("cycle patterns %s, the characters in %s, the names in %s" % (" ".join("%08X" % w for w in words),
		plane_banks.BANK_NAMES[plan["bank"][("cg", 0)]], " and ".join(plane_banks.BANK_NAMES[plan["bank"][("pn", n)]]
		for n in (0, 1))))
	return plane_banks.check(sc, {"bank": plan["bank"], "slots": plane_banks.slots_of(words)}), plan["bank"][("cg", 0)]


def tiles_once(scene, count, vram, bank):
	"""The tile set, whole in its bank and nowhere else in VRAM. Returns the faults."""
	# A tile's four cells of 8x8 dots: top left, top right, bottom left, bottom right (Figure 4.7, p. 59).
	dots = [(cx + d % 8, cy + d // 8) for cy in (0, 8) for cx in (0, 8) for d in range(64)]
	want = bytes(TILE_BYTES) + bytes(code(scene, t, x, y) for t in range(1, count) for x, y in dots)
	at = bank * plane_banks.BANK_SIZE
	out = [] if vram[at:at + len(want)] == want else ["the tiles aren't whole from %05XH" % at]
	# The set's last tile's bytes, which another copy would have too: tiles SCENE_CODES apart are the same.
	same = sum(1 for t in range(1, count) if (t - (count - 1)) % scene["CODES"] == 0)
	copies = sum(vram[i:i + TILE_BYTES] == want[-TILE_BYTES:] for i in range(0, len(vram), 0x20))
	if copies != same:
		out.append("the last tile is %d times in VRAM, not the set's %d" % (copies, same))
	return out


def run(args, scene, name, out, tiles=None):
	"""One disc: (its FAIL lines, the screen's text, the VDP2's registers, its VRAM)."""
	out.mkdir(parents=True, exist_ok=True)
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	chipcheck.write_png(out / "expected.png", frame(scene, tiles or (scene["TILES"],) * 2))
	_, lines, stderr = chipcheck.run_frame("planes_shared", args, str(pathlib.Path(args.build) / (name + ".cue")), out)
	dump = chipcheck.read_dump("planes_shared", out, stderr)
	text = "".join("".join(line.split()) for line in chipcheck.dbgio_text(dump["vdp2-vram"]))
	return lines, text, dump["vdp2-regs"], dump["vdp2-vram"]


def layer(args, scene, name, out, tiles, names=None):
	"""A disc of layer.c or game.c that shows its planes, each over that many tiles. Whether it failed."""
	lines, _, regs, vram = run(args, scene, name, out / name, tiles)
	sizes = [n * TILE_BYTES for n in tiles]
	sizes = [n if n <= plane_banks.BANK_SIZE else -(-n // LAYER_ROUND) * LAYER_ROUND for n in sizes]
	faults, bank = cycles(sizes, regs, LAYER_KEPT, names)
	faults = ["the cycle patterns: " + fault for fault in faults] + tiles_once(scene, tiles[0], vram, bank)
	for fault in faults:
		print("FAIL %s: %s" % (name, fault))
	if not faults:
		print("ok   %s: %d tiles in VRAM once, for NBG0 and for NBG1, which reads %d" % (name, tiles[0], tiles[1]))
	return bool(lines or faults)


def stops(args, scene, name, out, says):
	"""A disc that must stop on an assert that says that. Whether it failed."""
	_, text, _, _ = run(args, scene, name, out / name)
	stopped = "".join(says.split()) in text
	print("%s %s: %s" % (("ok  ", name, "stopped, saying: " + says) if stopped else
		("FAIL", name, "no assert says: " + says)))
	return not stopped


def main(argv):
	parser = argparse.ArgumentParser(description="Two screens that read the same characters (#1057).")
	parser.add_argument("build", help="the folder with the discs (<build>/tests/planes_shared)")
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args(argv)
	scene = chipcheck.read_scene(str(HERE / "scene.h"))
	out = pathlib.Path(args.out) if args.out else pathlib.Path(args.build) / "planes_shared_out"
	sizes = (scene["TILES"] * TILE_BYTES,) * 2

	def shown():
		lines, _, regs, _ = run(args, scene, "planes_shared", out / "planes_shared")
		faults, _ = cycles(sizes, regs)
		for fault in faults:
			print("FAIL the cycle patterns: %s" % fault)
		return bool(lines or faults)

	def unread():
		lines, _, regs, _ = run(args, scene, "planes_shared_control_unread", out / "control_unread")
		faults, _ = cycles(sizes, regs)
		caught = bool(lines) and bool(faults)
		print("%s control unread: the frame and the rules %s" % (("ok  ", "fail, as they must") if caught else
			("FAIL", "let through a screen with no character reads")))
		return not caught

	# A disc is a piece (#612), in a folder of its own.
	discs = (shown,
		lambda: stops(args, scene, "planes_shared_control_apart", out, APART_SAYS),
		unread,
		lambda: layer(args, scene, "planes_shared_layer", out, (scene["TILES"],) * 2),
		lambda: layer(args, scene, "planes_shared_layer_tail", out, (scene["TAIL_TILES"], scene["TAIL_TILES_NBG1"])),
		lambda: stops(args, scene, "planes_shared_layer_apart", out, APART_SAYS),
		lambda: stops(args, scene, "planes_shared_layer_later", out, LATER_SAYS),
		lambda: layer(args, scene, "planes_shared_game", out, (scene["TILES"],) * 2, GAME_NAMES),
		lambda: stops(args, scene, "planes_shared_game_apart", out, APART_SAYS))
	bad = sum(pieces.run("planes_shared discs", discs, lambda disc: disc(), args.jobs))

	print("planes_shared: %s" % ("failed" if bad else "passed"))
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
