#!/usr/bin/env python3
"""
Name:         mic3d_gst_cart.py
Description:  The test of gst_put's sources (#1195): with a build of the sdk, on the native emulator with the 4 MB RAM
              cartridge, mic3d_gst_cart (tables in the cartridge) must leave the frame and the VDP1 VRAM that
              mic3d_light0 (tables in work RAM-H) leaves, and mic3d_gst_sources must pass every memory's put and stop
              at the one from VDP2 VRAM with an assert that names it.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

--control compares mic3d_light1, another light, against mic3d_light0: it must fail, so the comparison tells frames
apart.
"""

import argparse
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import framecheck
from sci_out import parse_sci_out

# mic3d.py's, for the same discs
FRAMES = 1080
CART = ["--cart", "ram-4m"]
REFUSED = "gst_put: no DMA of libmic3d's reads the Gouraud tables at 0x25E00000"


def drawn(run, cue, base):
	"""(frame, VDP1 VRAM) the disc leaves."""
	png = base / (cue.stem + ".png")
	dump = base / cue.stem
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, png, dump_dir=dump, extra_args=CART)
	if code != 0:
		raise SystemExit("FAIL: %s: exit %d\n%s\n%s" % (cue.stem, code, "\n".join(lines), stderr[-2000:]))
	return png.read_bytes(), (dump / "vdp1-vram.bin").read_bytes()


def sources(run, cue, base):
	"""What mic3d_gst_sources' master sent out."""
	out = base / "sci.txt"
	code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, base / "sources.png",
		extra_args=CART + ["--sci-out", out])
	if code not in (0, 1) or not out.is_file():
		raise SystemExit("FAIL: %s: exit %d\n%s\n%s" % (cue.stem, code, "\n".join(lines), stderr[-2000:]))
	return bytes(byte for _, cpu, _, byte in parse_sci_out(out) if cpu == "master").decode("latin-1")


def main():
	parser = argparse.ArgumentParser(description="The test of gst_put's sources (#1195).")
	parser.add_argument("build", help="the build of the sdk, with tests/mic3d and tests/mic3d_gst_cart")
	parser.add_argument("--control", action="store_true", help="another light for the cartridge's disc: must fail")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	tests = Path(args.build).resolve() / "tests"
	run = framecheck.resolve_run(args)
	failures = []
	with tempfile.TemporaryDirectory(prefix="janus-gst-cart-") as folder:
		base = Path(folder)
		other = tests / "mic3d" / "mic3d_light1.cue" if args.control else \
			tests / "mic3d_gst_cart" / "mic3d_gst_cart.cue"
		frame, vram = drawn(run, tests / "mic3d" / "mic3d_light0.cue", base)
		other_frame, other_vram = drawn(run, other, base)
		if other_frame != frame:
			failures.append("%s: the frame isn't mic3d_light0's" % other.stem)
		if other_vram != vram:
			differ = [i for i, (a, b) in enumerate(zip(vram, other_vram)) if a != b]
			failures.append("%s: VDP1 VRAM differs in %d bytes, the first at 0x%05X" %
				(other.stem, len(differ), differ[0] if differ else min(len(vram), len(other_vram))))

		if not args.control:
			text = sources(run, tests / "mic3d_gst_cart" / "mic3d_gst_sources.cue", base)
			if REFUSED not in text:
				failures.append("mic3d_gst_sources: sent %r" % text[:400])

	for failure in failures:
		print("FAIL: " + failure)
	print("ok: mic3d_gst_cart" if not failures else "mic3d_gst_cart: %d failed" % len(failures))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
