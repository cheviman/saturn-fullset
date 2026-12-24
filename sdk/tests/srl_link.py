#!/usr/bin/env python3
"""
Name:         srl_link.py
Description:  SaturnRingLib's samples linked against our libraries with their own makefiles, and booted on the native
              (#932)
Version:      0.2.0
Created:      21-12-2026
Modified:     24-12-2026 (0.2.0: #933's six samples)
Author:       Sebastian Toyos

    cmake --build <build> --target saturnringlib_sgl
    py sdk/tests/srl_link.py <build> --srl <SaturnRingLib checkout> [--sample NAME]... [--jobs N] [--keep FOLDER]
        [--toolchain DIR] [--satdisc FILE] [--boot [--frames N]] [--control files]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

SaturnRingLib isn't in this repository and its checkout must not have modules/sgl, Sega's SGL: sgl_interface.py's
header says how to make it. The build's saturnringlib/sgl (sdk/cmake/saturnringlib.cmake) stands in that folder's place
by make's own command line (SGLDIR=), so no file of SaturnRingLib's changes. Each sample is copied with its library and
the folder to one of its own, since shared.mk leaves the objects of modules/tlsf and of SGL's SRC beside their sources,
compiled with that sample's sizes, and so the samples build at once.

What is checked for each sample:
- its makefile, up to convert_binary (0.bin), ends well: its sources compile and link with its own flags;
- the linked ELF has no undefined symbol: the link line has no --no-undefined of ours, so it is read, not assumed;
- with --boot, its disc runs, its last frame isn't of one colour, and in the last frames the VDP2's registers still go
  by the transfer libsgl starts only after a slSynch (system.c's SGL_REGS_LEVEL): the program is in its own main loop.
  The frames are written side by side to sheet.png to be looked at: what they should show isn't checked here (#934).

The disc is satdisc's, with full ISO 9660 names as shared.mk's xorrisofs writes them, and has only the data track.

--control files takes gfs.c out of the libraries' copy: every sample must fail with GFS_Init undefined, as they all start
SRL::Cd, and the test passes when they do. The whole file goes and not one name: the libraries hold LTO code, which a
name changed by objcopy isn't changed in, and the samples linked without it.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck

HERE = Path(__file__).resolve().parent

# The samples with every function they call in libsgl (#932): the 10 that need the ports and GFS_Init, then those that
# open files too, then #933's: the disc's folders and files read through GFS, the clock and slPutPolygonX's Gouraud
# shading. The other 8 of the 39 are #935's and #936's. //? #933's six haven't been linked yet: no checkout of
# SaturnRingLib was on the machine that wrote their functions.
SAMPLES = (
	"Input - Gun", "Logs", "Makefile - pre and post build", "Math - Random", "Math - Random image", "SH2 - Slave",
	"SRL - Event", "SRL - Modules", "STL", "VDP1 - Lines",
	"ASCII - Fonts", "Input - Analog", "Input - Gamepad", "VDP1 - 2D Sprite sphere", "VDP1 - 3D - Flat teapot",
	"VDP1 - 3D - Time Based Teapot", "VDP1 - Clipping", "VDP1 - Distorted sprite", "VDP1 - Sprite effects",
	"VDP1 - Sprites", "VDP2 - Bmp2Tile", "VDP2 - ColorCalc", "VDP2 - Layers", "VDP2 - RBG0 Rotation",
	"VDP2 - RBG0 Rotation Parameters",
	"CD - File reading", "CD - Folders", "SMPC - Clock", "VDP1 - 3D - Animation", "VDP1 - 3D - Smooth teapot",
	"VDP1 - Interactive polygon",
)

# What a sample needs of the checkout beside itself (shared.mk's SDK_ROOT, MODDIR and modules_extra).
SRL_FOLDERS = ("saturnringlib", "modules", "modules_extra")
# What an earlier build of the checkout leaves in it.
BUILT = shutil.ignore_patterns("*.o", "BuildDrop", "0.bin", ".git")

# A program is reached near frame 855 (#832) and the slowest of #932's 25 shows its picture well before this.
FRAMES = 1500
# The frames before the last whose accesses are read, and the fewest slSynch transfers in them: SRL_FRAMERATE is at most
# a few fields a frame.
EVENTS_FRAMES = 16
SYNCHS_MIN = 2
# D2EN, the SCU's DMA level 2 enable register (SCU User's Manual, 3.2: 25FE0050H), in the 27 bits --events prints.
D2EN = 0x05FE0050
D2EN_ENABLE = 0x100
ACCESS = re.compile(r"ev w\d a=([0-9a-f]+) v=([0-9a-f]+) ")

# The file --control takes out of libsgl.a and the name every sample must miss then.
CONTROL_SOURCE = "gfs.c"
CONTROL_NAME = "GFS_Init"
# The sheet: this many frames a row, each at this size.
SHEET_COLUMNS = 5


def run_command(command, cwd=None, env=None):
	return subprocess.run([str(c) for c in command], cwd=cwd, env=env, stdout=subprocess.PIPE,
		stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")


def copy_sample(args, name, folder):
	"""The sample, SaturnRingLib and the SGL folder made of our libraries, in a tree of their own."""
	for part in SRL_FOLDERS:
		if (args.srl / part).is_dir():
			shutil.copytree(args.srl / part, folder / part, ignore=BUILT)
	sample = folder / "Samples" / name
	shutil.copytree(args.srl / "Samples" / name, sample, ignore=BUILT)
	kit = folder / "sgl"
	shutil.copytree(args.kit, kit)
	if args.control == "files":
		library = kit / "LIB" / "janus" / "libsgl.a"
		members = [m for m in run_command([args.tool("gcc-ar"), "t", library]).stdout.split() if m.startswith(CONTROL_SOURCE)]
		taken = run_command([args.tool("gcc-ar"), "d", library, *members])
		if len(members) != 1 or taken.returncode != 0:
			raise RuntimeError(f"{members}: {taken.stdout}")
	return sample, kit


def make_targets(sample):
	"""shared.mk's targets up to the binary: its `all` goes on to xorrisofs, whose image satdisc makes here."""
	targets = ["pre_build"]
	if re.search(r"^\s*MODULES_EXTRA\s*[+:?]?=\s*[^#\s]", (sample / "makefile").read_text(encoding="utf-8"), re.M):
		targets.append("copy_data_files")
	return targets + ["convert_binary"]


def link(args, name, folder):
	"""(error or None, sample folder, kit folder) once the sample's makefile and the ELF's symbols are checked."""
	sample, kit = copy_sample(args, name, folder)
	temporary = folder / "tmp"
	temporary.mkdir()
	env = dict(args.env)
	# On make's own line too: an MSYS2 make gives its commands neither from the environment.
	variables = [f"{v}={temporary.as_posix()}" for v in ("TMP", "TEMP", "TMPDIR")]
	for target in make_targets(sample):
		made = run_command([args.make, f"SGLDIR={kit.as_posix()}", *variables, target], cwd=sample, env=env)
		with open(folder / "make.log", "a", encoding="utf-8") as log:
			log.write(made.stdout)
		if made.returncode != 0:
			missing = sorted(set(re.findall(r"undefined reference to `([^']*)'", made.stdout)))
			if missing:
				return f"undefined: {', '.join(missing)}", sample, kit
			errors = [line for line in made.stdout.splitlines() if "error" in line.lower()]
			return f"make {target}: {errors[0] if errors else made.returncode}", sample, kit
	elves = list((sample / "BuildDrop").glob("*.elf"))
	if len(elves) != 1:
		return f"{len(elves)} ELF files in BuildDrop", sample, kit
	undefined = run_command([args.tool("nm"), "--undefined-only", elves[0]])
	# A weak name with nothing behind it (w) is a hook nobody took.
	names = [line.split()[-1] for line in undefined.stdout.splitlines() if line.split()[0] == "U"]
	if undefined.returncode != 0 or names:
		return f"undefined in the ELF: {', '.join(names) or undefined.stdout}", sample, kit
	if not (sample / "cd" / "data" / "0.bin").is_file():
		return "no cd/data/0.bin", sample, kit
	return None, sample, kit


def boot(args, run, sample, kit, folder):
	"""(error or None, detail): the sample's disc on the emulator."""
	disc = run_command([args.satdisc, "iso", "--full-names", sample / "cd" / "data", kit / "IP.BIN", folder, "disc"])
	if disc.returncode != 0:
		return f"satdisc: {disc.stdout.strip()}", ""
	cue = folder / "disc.cue"
	cue.write_text('FILE "disc.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n', encoding="ascii")
	png = folder / "frame.png"
	code, lines, stderr = framecheck.run_emulator(run, cue, args.frames, png,
		extra_args=[f"--events={args.frames - EVENTS_FRAMES}-{args.frames}"])
	if code != 0:
		return f"the emulator exited {code}: {(stderr.splitlines() or lines or [''])[-1]}", ""
	synchs = 0
	for line in lines:
		access = ACCESS.match(line)
		if access and int(access.group(1), 16) == D2EN and (int(access.group(2), 16) & D2EN_ENABLE) != 0:
			synchs += 1
	width, height, rgba = framecheck.read_rgba(png)
	colours = len({bytes(rgba[i:i + 4]) for i in range(0, len(rgba), 4)})
	detail = f"{synchs} slSynch transfers in the last {EVENTS_FRAMES} frames, {width}x{height}, {colours} colours"
	if synchs < SYNCHS_MIN:
		return f"not in its main loop: {detail}", detail
	if colours < 2:
		return f"a frame of one colour: {detail}", detail
	return None, detail


def write_sheet(frames, path):
	"""Every frame side by side at its own size, in the samples' order."""
	images = [framecheck.read_rgba(png) for png in frames]
	cell_w = max(w for w, _h, _p in images)
	cell_h = max(h for _w, h, _p in images)
	rows = (len(images) + SHEET_COLUMNS - 1) // SHEET_COLUMNS
	width = cell_w * SHEET_COLUMNS
	sheet = bytearray(b"\x40\x40\x40\xff" * (width * cell_h * rows))
	for i, (w, h, rgba) in enumerate(images):
		x0, y0 = (i % SHEET_COLUMNS) * cell_w, (i // SHEET_COLUMNS) * cell_h
		for y in range(h):
			at = ((y0 + y) * width + x0) * 4
			sheet[at:at + w * 4] = rgba[y * w * 4:(y + 1) * w * 4]
	framecheck.write_rgba_png(path, width, cell_h * rows, bytes(sheet))


def folder_of(base, name):
	"""The sample's own folder, with no spaces: make takes the path of a file (SGLDIR's) as several at each one."""
	return base / name.replace(" ", "_")


def check_sample(args, run, name, base):
	folder = folder_of(base, name)
	folder.mkdir()
	error, sample, kit = link(args, name, folder)
	if error is None and run is not None:
		error, detail = boot(args, run, sample, kit, folder)
		return name, error, detail
	return name, error, "linked"


def main():
	parser = argparse.ArgumentParser(description="SaturnRingLib's samples linked against our libraries (#932).")
	parser.add_argument("build", type=Path, help="the sdk's build tree, with saturnringlib_sgl built")
	parser.add_argument("--srl", type=Path, required=True, help="a SaturnRingLib checkout without modules/sgl")
	parser.add_argument("--sample", action="append", help="only this one (its folder's name); may be repeated")
	parser.add_argument("--jobs", type=int, default=8, help="samples at once (default 8)")
	parser.add_argument("--keep", type=Path, metavar="FOLDER", help="build in this new folder and keep it")
	parser.add_argument("--toolchain", type=Path, default=Path.home() / ".local" / "x-tools" / "sh2eb-elf")
	parser.add_argument("--satdisc", type=Path, help="satdisc (default: the one on PATH)")
	parser.add_argument("--boot", action="store_true", help="run each one's disc on the emulator too")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--control", choices=("files",), help="files: the libraries without gfs.c must not link")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	args.srl = args.srl.resolve()
	args.kit = args.build.resolve() / "saturnringlib" / "sgl"
	args.make = shutil.which("make")
	args.satdisc = args.satdisc.resolve() if args.satdisc else shutil.which("satdisc")
	suffix = ".exe" if sys.platform == "win32" else ""
	args.tool = lambda tool: args.toolchain / "bin" / f"sh2eb-elf-{tool}{suffix}"
	samples = args.sample or SAMPLES

	problems = []
	if (args.srl / "modules" / "sgl").exists():
		problems.append(f"{args.srl} has modules/sgl: this side doesn't read it (sgl_interface.py's header)")
	if not (args.kit / "sgl.linker").is_file():
		problems.append(f"no {args.kit}: build the target saturnringlib_sgl")
	if args.make is None:
		problems.append("no make on PATH")
	if args.boot and args.satdisc is None:
		problems.append("no satdisc: give --satdisc")
	if not args.tool("gcc").is_file():
		problems.append(f"no {args.tool('gcc')}: give --toolchain")
	problems += [f"no sample {name}" for name in samples if not (args.srl / "Samples" / name / "makefile").is_file()]
	if problems:
		print("\n".join(f"FAIL {p}" for p in problems))
		return 2

	args.env = dict(os.environ)
	# shared.mk calls its tools by name; make's own folder has the POSIX ones it uses (find, cp) where Windows hasn't.
	args.env["PATH"] = os.pathsep.join([str(args.toolchain / "bin"), str(Path(args.make).parent), args.env["PATH"]])
	run = framecheck.resolve_run(args) if args.boot and args.control is None else None

	with tempfile.TemporaryDirectory(prefix="srl_link_") as temporary:
		base = Path(temporary)
		if args.keep:
			base = args.keep.resolve()
			base.mkdir(parents=True)
		with ThreadPoolExecutor(max_workers=args.jobs) as pool:
			results = list(pool.map(lambda name: check_sample(args, run, name, base), samples))
		if run is not None:
			frames = [folder_of(base, name) / "frame.png" for name in samples]
			frames = [png for png in frames if png.is_file()]
			if frames and args.keep:
				write_sheet(frames, base / "sheet.png")
				print(f"the frames, in the samples' order: {base / 'sheet.png'}")

	failed = 0
	for name, error, detail in results:
		if args.control == "files":
			ok = error is not None and error.startswith("undefined: ") and CONTROL_NAME in error
			print(f"{'ok  ' if ok else 'FAIL'} {name}: {error or 'linked without it'}")
		else:
			ok = (error is None)
			print(f"{'ok  ' if ok else 'FAIL'} {name}: {error or detail}")
		failed += not ok
	print(f"{'PASS' if failed == 0 else 'FAIL'} {len(results) - failed} of {len(results)}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
