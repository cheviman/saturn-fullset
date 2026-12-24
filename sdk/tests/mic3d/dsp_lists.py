#!/usr/bin/env python3
"""
Name:         dsp_lists.py
Description:  Every disc of sdk/tests/mic3d with libmic3d's points on the SCU DSP against the same disc by the SH-2
              (#701): the command lists each leaves in VDP1 VRAM, and each mesh of each frame.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d/dsp_lists.py build/sdk [DISC...] [--control] [--jobs N] [emulator options]

Each disc is built as it is, and linked again (placement.py) with libmic3d's render.c and points_dsp.c compiled with
CONFIG_MIC3D_POINTS_DSP, the DSP's program (mic3d_dsp_points's, so that disc is built too) and dsp_lists.c, which gives
the DSP every mesh it can do, whatever its size, and does each again on the SH-2. Both must leave the same VDP1 VRAM,
byte by byte, and every mesh the DSP did must be the SH-2's, bit by bit. A disc whose meshes all have light leaves the
DSP none, and says so. mic3d_dual_stale is left out: see STALE_DISC.

--control links the program with one command wrong (mic3d_dsp_points_control's): every disc whose DSP did a mesh must
fail. The native runs the DSP in no time (#602), so this says nothing of what it costs: dsp_points.c does.
"""

import argparse
import re
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import framecheck                                                                       # noqa: E402
import pieces                                                                           # noqa: E402
import placement                                                                        # noqa: E402

FOLDER = "tests/mic3d"
MIC3D = Path(__file__).resolve().parents[2] / "janus" / "libmic3d"
OWN = Path(__file__).resolve().parent / "dsp_lists.c"
PROGRAM = "points_dsp_program"
# The two whose DSP way is their own (dsp_points.py checks them).
PROGRAM_DISC, CONTROL_DISC = "mic3d_dsp_points", "mic3d_dsp_points_control"
# A control with a render.c of its own, whose lists are what the slave's cache happened to keep: another build has others.
STALE_DISC = "mic3d_dual_stale"
HOOK = "__points_dsp_xform(&job)"

# A disc's frames: what its own check runs it for.
FRAMES = 1080
FRAMES_OF = (("mic3d_cull", 6000), ("mic3d_hide", 12000), ("mic3d_level", 3600), ("mic3d_dual", 2580),
	("mic3d_mode", 1380), ("mic3d_face_shade", 1380), ("mic3d_baked", 1300), ("mic3d_lamps", 1300),
	("mic3d_optimize", 1300), ("mic3d_reduce", 1100), ("mic3d_texture_colors", 1300))

# dsp_lists.c's two words: data RAM 3's words 62 and 63.
COUNTS_AT = (3 * 64 + 62) * 4

# The command tables: 2,048 at VDP1 VRAM's start (libjanus's own partitions), 32 bytes each. The VDP1 has no use for the
# last word of one (vdp1_cmdt_t's reserved), and a program that fills its command on the stack (hide.c) leaves there what
# the stack had, which is another build's: it isn't compared.
CMDT_BYTES = 32
CMDTS_BYTES = 2048 * CMDT_BYTES
CMDT_USED = 30


def compile_object(disc, source, defines, program, out):
	"""A source compiled as the disc's libmic3d is, with more defines and the program's folder before the rest."""
	base = [c for c in disc.compiles if c.replace("\\", "/").endswith("libmic3d/slave.c")][-1]
	obj = out / (source.name + ".o")
	command = re.sub(r"-MF \S+", lambda _: f"-MF {(out / (source.name + '.d')).as_posix()}", base)
	flags = " ".join(f"-D{d}" for d in defines) + f" -I{program.as_posix()} -I{MIC3D.as_posix()}"
	command = re.sub(r" -o \S+ -c \S+$", lambda _: f" {flags} -o {obj.as_posix()} -c {source.as_posix()}", command)
	disc._run(disc._inner(command), f"compiling {source.name}")
	return obj


def dsp_disc(disc, program, out):
	"""The disc with the points on the DSP, in out. Returns its .cue."""
	out.mkdir(parents=True, exist_ok=True)
	on = "CONFIG_MIC3D_POINTS_DSP=1"
	objects = [
		compile_object(disc, MIC3D / "render.c", [on], program, out),
		compile_object(disc, MIC3D / "points_dsp.c", [on, "__points_dsp_xform=__points_dsp_real_xform"], program, out),
		compile_object(disc, program / f"{PROGRAM}.c", [on], program, out),
		compile_object(disc, OWN, [on], program, out)
	]
	return disc.relink(out, objects=objects)


def dump(run, cue, frames, out):
	"""The disc's VDP1 VRAM, less the commands' unused words, and the DSP's data RAM."""
	code, lines, errors = framecheck.run_emulator(run, cue, frames, out / "frame.png", dump_dir=out / "dump")
	if code:
		raise ValueError(f"{cue}: " + "\n".join(lines[-3:]) + errors)
	vram = bytearray((out / "dump" / "vdp1-vram.bin").read_bytes())
	for at in range(CMDT_USED, CMDTS_BYTES, CMDT_BYTES):
		vram[at:at + CMDT_BYTES - CMDT_USED] = bytes(CMDT_BYTES - CMDT_USED)
	return bytes(vram), (out / "dump" / "scu-dsp-data.bin").read_bytes()


def main():
	parser = argparse.ArgumentParser(description="The mic3d discs with the points on the SCU DSP (#701).")
	parser.add_argument("build", help="the SDK's build folder")
	parser.add_argument("discs", nargs="*", help="only these (mic3d_f0); by default, every mic3d disc that is built")
	parser.add_argument("--control", action="store_true", help="the DSP's program has a command wrong: all must fail")
	pieces.add_jobs_arg(parser)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)

	folder = Path(args.build).resolve() / FOLDER
	if HOOK not in (MIC3D / "render.c").read_text(encoding="utf-8"):
		print(f"FAIL: libmic3d's render.c doesn't call {HOOK}")
		return 1
	program = folder / f"{CONTROL_DISC if args.control else PROGRAM_DISC}.assets"
	if not (program / f"{PROGRAM}.h").is_file():
		print(f"FAIL: no {program}: build {program.name.replace('.assets', '_disc')} first")
		return 1
	apart = (PROGRAM_DISC, CONTROL_DISC, STALE_DISC)
	discs = args.discs or sorted(p.stem for p in folder.glob("mic3d_*.cue") if p.stem not in apart)

	def one(name):
		"""(the meshes the DSP did, those that differ, whether the lists do)"""
		frames = next((n for prefix, n in FRAMES_OF if name.startswith(prefix)), FRAMES)
		try:
			with tempfile.TemporaryDirectory(prefix="janus-dsp-") as out:
				out = Path(out)
				disc = placement.Disc(args.build, f"{FOLDER}/{name}")
				(out / "sh2").mkdir()
				lists, _ = dump(run, folder / f"{name}.cue", frames, out / "sh2")
				dsp_lists, ram = dump(run, dsp_disc(disc, program, out / "dsp"), frames, out / "dsp")
		except ValueError as e:
			print(f"{name:32} FAIL: {e}")
			return 0, 0, False
		meshes, different = struct.unpack_from(">2I", ram, COUNTS_AT)
		same = lists == dsp_lists
		at = "" if same else f", first at 0x{next(i for i, (a, b) in enumerate(zip(lists, dsp_lists)) if a != b):05X}"
		print(f"{name:32} {meshes:6} meshes by the DSP, {different:6} differ, VDP1 VRAM "
			f"{'the same' if same else 'differs'}{at}")
		return meshes, different, same

	results = pieces.run("discs", discs, one, args.jobs)
	used = [r for r in results if r[0]]
	bad = sum(1 for _, different, same in results if different or not same)
	print(f"{len(results)} discs, {len(used)} with meshes by the DSP, {sum(r[0] for r in used)} meshes")
	if args.control:
		caught = sum(1 for _, different, same in used if different)
		print(f"CONTROL {'OK' if used and caught == len(used) else 'FAILED'}: the wrong program fails in {caught} of "
			f"{len(used)}")
		return 0 if used and caught == len(used) else 1
	print("PASS" if used and not bad else f"FAIL: {bad} differ" if bad else "FAIL: no disc gave the DSP a mesh")
	return 0 if used and not bad else 1


if __name__ == "__main__":
	sys.exit(main())
