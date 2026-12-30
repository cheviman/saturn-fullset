#!/usr/bin/env python3
"""
Name:         limits.py
Description:  Checks libgame2d's limits (#46): each game2d_<limit> disc must stop on the assert that names what it
              went past, and each game2d_<limit>_in, one less, must run on with its green screen. Each pair is the
              other's control: the same program, one step apart. The discs run in threads through pieces.py,
              half the cores by default (#612).
Version:      0.6.0
Created:      30-11-2026
Modified:     30-12-2026 (0.6.0: the slots are no limit any more, priority.py's, #1243),
              24-12-2026 (0.5.0: the characters of a font that is drawn from a cache, #1009),
              16-12-2026 (0.4.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.4.0: --jobs is pieces.py's, its default half the cores, not 1, #612)
Author:       Sebastian Toyos

An assert leaves its message on dbgio's page (libc/exit/assert.c), which is read from VDP2 VRAM (chipcheck.py).

    py sdk/tests/game2d/limits.py <build of the sdk>/tests/game2d [--only LIMIT]... [--jobs N]
        [the emulator's options, framecheck.py's]
"""

import argparse
import pathlib
import shutil
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import chipcheck
import framecheck
import pieces

# Each limit and what its assert says (the library's sources; liblayer2d's draw_list.c for the commands, and for the
# tiles that don't fit its plane_banks.c, whose assert names the screen: the fourth map of a bank's tiles is NBG3's,
# and any other of plane_banks' asserts is another failure, #374).
LIMITS = {
	"commands": "draw_list: more tables than the command table region holds",
	"text_colors": "drawText: more than GAME_TEXT_COLORS_MAX colours in a frame",
	"sprite_palettes": "loadSprite: more than GAME_SPRITE_PALETTES_MAX sprites of 256 colours",
	"sprite_vram": "loadSprite: no VDP1 VRAM for the sheet",
	"sound_ram": "loadSound: no sound RAM for the sound",
	"radius": "drawCircle: a radius outside 0..GAME_RADIUS_MAX",
	"line": "drawLine: an end outside -1024..1023 of the screen",
	"color": "game2d: a colour without COLOR_OPAQUE (COLOR_RGB sets it)",
	"camera_left_on": "endFrame: beginCamera without endCamera",
	"frame": "game2d: a frame the sprite doesn't have",
	"maps": "loadTileMap: more than GAME_TILE_MAPS_MAX maps",
	"front_maps": "setTileMapFront: more maps in front than priorities over the sprites",
	"map_twice": "drawTileMap: the same map twice in a frame",
	"action": "game2d: an action that isn't bound (bindAction)",
	"map_vram": "plane_banks: NBG3's data fits in no bank",
	"map_stale": "game2d: a tile map from before unloadTileMaps",
	"font_cache": "drawTextFont: more different characters in a frame than loadFontCache was told",
	# A sheet whose frames are padded to 8 bytes, as satasset's were before #352: frame 1 starts off 20H.
	"sheet_align": "draw_list: character base is not on a 20H-byte boundary",
}
# What Janus's _assert writes first (libc/exit/assert.c).
ASSERTION = "Assertion"
# The program starts near frame 855 on the native and is in its loop long before this.
FRAMES = 1180
GREEN = (0, 31, 0)
CHANNEL_SHIFT = 3


def squeeze(text):
	"""Without blanks: the message wraps at the screen's width."""
	return "".join(text.split())


def run_disc(run, folder, disc):
	"""Runs a disc; (its message on the screen or "", whether every dot is green, an error). What an earlier run left
	is deleted first, so a run that writes nothing is an error, not the old run's result (#374)."""
	cue, out = folder / (disc + ".cue"), folder / (disc + ".check")
	out.mkdir(exist_ok=True)
	(out / "frame.png").unlink(missing_ok=True)
	shutil.rmtree(out / "dump", ignore_errors=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, out / "frame.png", None, out / "dump")
	if code != 0:
		return "", False, "the emulator ended with %d: %s %s" % (code, " ".join(lines), stderr)
	if not (out / "frame.png").is_file() or not (out / "dump" / "vdp2-vram.bin").is_file():
		return "", False, "the emulator wrote no frame or no dump"
	page = chipcheck.dbgio_text((out / "dump" / "vdp2-vram.bin").read_bytes())
	text = "".join(squeeze(line) for line in page)
	w, h, rgba = framecheck.read_rgba(out / "frame.png")
	green = all(tuple(v >> CHANNEL_SHIFT for v in rgba[i:i + 3]) == GREEN for i in range(0, w * h * 4, 4))
	return text if ASSERTION in text else "", green, None


def main(argv):
	parser = argparse.ArgumentParser(description="Check libgame2d's limits.")
	parser.add_argument("folder", help="the build's folder with the discs (tests/game2d)")
	parser.add_argument("--only", action="append", choices=sorted(LIMITS), help="one limit (default: all)")
	framecheck.add_emulator_args(parser)
	pieces.add_jobs_arg(parser)
	args = parser.parse_args(argv)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		sys.stderr.write("limits: %s\n" % e)
		return 2
	print("emulator: %s" % run)

	folder = pathlib.Path(args.folder).resolve()
	names = args.only or list(LIMITS)
	discs = [prefix % name for name in names for prefix in ("game2d_%s", "game2d_%s_in")]
	# A disc is a piece (#612): it prints nothing, and its run is in its own <disc>.check folder.
	results = dict(zip(discs, pieces.run("limits discs", discs, lambda disc: run_disc(run, folder, disc), args.jobs)))

	failed = False
	for name in names:
		text, _, error = results["game2d_" + name]
		if error is None and squeeze(LIMITS[name]) in text:
			print("ok   %s: stopped by \"%s\"" % (name, LIMITS[name]))
		else:
			print("FAIL %s: %s" % (name, error or "expected \"%s\", the screen says \"%s\"" % (LIMITS[name], text)))
			failed = True
		text, green, error = results["game2d_%s_in" % name]
		if error is None and not text and green:
			print("ok   %s, inside it: runs" % name)
		else:
			print("FAIL %s, inside it: %s" % (name, error or text or "the screen isn't green"))
			failed = True
	print("limits: %s" % ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
