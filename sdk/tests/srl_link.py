#!/usr/bin/env python3
"""
Name:         srl_link.py
Description:  SaturnRingLib's samples linked against our libraries with their own makefiles, and booted on the native
              (#932)
Version:      0.3.1
Created:      21-12-2026
Modified:     30-12-2026 (0.3.1: the step is the V-blank-out's interrupt, as a program late for its frame writes no
              FBCR, #1206); 24-12-2026 (0.2.0: #933's six samples; 0.3.0: the eight with sound and the movie, their discs with
              the files and the audio tracks shared.mk gives them, #935, #936; 6 at once)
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
- with --boot, its disc runs, its last frame isn't of one colour, and in the last frames libsgl's step at each V-blank-out
  still comes (its interrupt; its write of FBCR until #1206, which a late frame doesn't have): a function of
  slIntFunction's that ends past the V-blank-out loses it, and slSynch never returns (#1006). The smooth teapot did that, title and all, until #933, and passed while what was counted
  was the VDP2's transfer at the V-blank-in, which goes on.
  The frames are written side by side to sheet.png to be looked at: what they should show isn't checked here (#934).
  A sample whose main returns after one picture (RETURNS) has only its frame checked;
- with --boot, the sound of the samples that play one (SOUNDS) is the file's, by the default #935 has in
  docs/decisions.md: pieces of the file, as ffmpeg gives it, are looked for in the sound the emulator writes, and each
  must be there, in its place after the first, alike and as loud on both sides as the source has it. So a gap, a repeated
  block, a wrong pitch or a sound left out fails. The control is the first piece a semitone up, which must not be found.

The disc is satdisc's, with full ISO 9660 names as shared.mk's xorrisofs writes them. As shared.mk does, a sample with
SRL_USE_SGL_SOUND_DRIVER gets the folder's DRV/ and DSP/ in its data, and the files of cd/music are its audio tracks, in
tracklist's order or by name. shared.mk converts them with sox and its filters; here ffmpeg does, without the filters
(their level, not their sound), and only with --boot. Nothing of the checkout enters this repository: --keep's folder,
which has a copy of it, goes outside.

--control files takes gfs.c out of the libraries' copy: every sample must fail with GFS_Init undefined, as they all start
SRL::Cd, and the test passes when they do. The whole file goes and not one name: the libraries hold LTO code, which a
name changed by objcopy isn't changed in, and the samples linked without it.
"""

import argparse
import array
import math
import operator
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
# shading; then the seven with sound (#935), four of which measure the CD's sound or link what does (#1005), and the
# movie (#936). They are the checkout's 39.
SAMPLES = (
	"Input - Gun", "Logs", "Makefile - pre and post build", "Math - Random", "Math - Random image", "SH2 - Slave",
	"SRL - Event", "SRL - Modules", "STL", "VDP1 - Lines",
	"ASCII - Fonts", "Input - Analog", "Input - Gamepad", "VDP1 - 2D Sprite sphere", "VDP1 - 3D - Flat teapot",
	"VDP1 - 3D - Time Based Teapot", "VDP1 - Clipping", "VDP1 - Distorted sprite", "VDP1 - Sprite effects",
	"VDP1 - Sprites", "VDP2 - Bmp2Tile", "VDP2 - ColorCalc", "VDP2 - Layers", "VDP2 - RBG0 Rotation",
	"VDP2 - RBG0 Rotation Parameters",
	"CD - File reading", "CD - Folders", "SMPC - Clock", "VDP1 - 3D - Animation", "VDP1 - 3D - Smooth teapot",
	"VDP1 - Interactive polygon",
	"CD - Disc Tray", "Debug - Print", "Sound - CDDA", "Sound - CDDA (simple)", "Sound - PCM", "TestProject",
	"VDP1 - Gouraud", "VDP1 - Cinepak",
)

# What a sample needs of the checkout beside itself (shared.mk's SDK_ROOT, MODDIR and modules_extra).
SRL_FOLDERS = ("saturnringlib", "modules", "modules_extra")
# shared.mk's name for a program with sound, and what its disc gets then; the DSP's file goes with a second one, and is
# copied with the others here: a program without it doesn't look for it.
SOUND_DRIVER = re.compile(r"^\s*SRL_USE_SGL_SOUND_DRIVER\s*[:?]?=\s*1\b", re.M)
SOUND_FOLDERS = ("DRV", "DSP")
# The audio tracks: a CD's sector, 44,100 Hz, 16 bits, two channels, and the first one's gap of 2 seconds after the data
# (shared.mk's PREGAP).
SECTOR = 2352
MUSIC = (".mp3", ".wav", ".ogg", ".flac", ".aac", ".m4a", ".wma")
# The samples whose main returns once their picture is up: nothing runs after it.
RETURNS = ("Debug - Print",)
# What a sample plays without a button pressed, in its order: the file, what ffmpeg must be told of one with no header
# (GUN.PCM's format is the sample's own RawPcm line), and whether each side has the two channels added. The CD's do: the
# samples set its level and not its pan, which is 0, the middle, for both channels then with Sega's driver too
# (spec/sgl/records/snd.txt: 00E0 in slots 16 and 17 after SND_SetCdDaLev(7, 7)).
SOUNDS = {
	"Sound - CDDA": (("cd/music/03 sample01.mp3", (), True),),
	"Sound - CDDA (simple)": (("cd/music/01 LOGO.mp3", (), True),),
	"Sound - PCM": (("cd/data/TUDU8.wav", (), False), ("cd/data/COPTER.WAV", (), False),
		("cd/data/GUN.PCM", ("-f", "s8", "-ar", "15360", "-ac", "1"), False)),
	"VDP1 - Cinepak": (("cd/data/SKYBL.CPK", (), False),),
}
# The frames of a sample that needs more than FRAMES: the three sounds; and the movie, 35.7 s from frame 886, to its end
# and into its second time (#936).
FRAMES_OF = {"Sound - PCM": 2200, "VDP1 - Cinepak": 3300}
RATE = 44100
FIELD_SECONDS = 1001 / 60000
# The frame the sounds are looked for from: past the BIOS's own, before any program starts.
SOUND_FROM = 800
# A piece of a sound: its samples (93 ms), one for each PIECE_EVERY seconds of it, the loudest there.
PIECE = 4096
PIECE_EVERY = 2.0
# The first search is on means of this many samples; the pieces after the first are looked for within two frames of
# their place: a slot's pitch has 1,024 steps an octave, 17 ms in the movie's 35 s.
COARSE = 8
NEAR = 2 * 735
# The least two sounds alike are (1, the same but for the level), and the most the sides' levels may differ, in dB.
# ffmpeg gives a sound of one channel 3 dB down on each side, and the SCSP's own passage from a lower rate loses some of
# the highest sounds, so more on the side that has more of them: 0.5 dB on COPTER.WAV, of 11,025 Hz.
ALIKE = 0.9
SIDES_DB = 1.0
SEMITONE = 2 ** (1 / 12)
# The most samples that build or run at once.
JOBS = 6
# What an earlier build of the checkout leaves in it.
BUILT = shutil.ignore_patterns("*.o", "BuildDrop", "0.bin", ".git")

# A program is reached near frame 855 (#832) and the slowest of #932's 25 shows its picture well before this.
FRAMES = 1500
# The frames before the last whose accesses are read, and the fewest V-blank-outs with libsgl's step in them: all but the
# two that the first and the last frame may cut.
EVENTS_FRAMES = 16
STEPS_MIN = EVENTS_FRAMES - 2
# The V-blank-out's interrupt taken by the master, vector 41H (SCU_IC_INTERRUPT_VBLANK_OUT, Janus's scu/ic.h).
STEP = re.compile(r"ev irq l=\d+ v=41 m=")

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


def music_of(sample):
	"""The sample's audio files in their tracks' order: cd/music/tracklist's lines (a filter may follow a colon, # starts
	a comment), or every file by its name."""
	music = sample / "cd" / "music"
	tracklist = music / "tracklist"
	if tracklist.is_file():
		lines = [line.strip() for line in tracklist.read_text(encoding="utf-8").splitlines()]
		return [music / line.split(":")[0].strip() for line in lines if line and not line.startswith("#")]
	return sorted(p for p in music.glob("*") if p.suffix.lower() in MUSIC)


def tracks_write(sample, folder):
	"""The cue's lines for the sample's audio tracks, written beside it in whole sectors."""
	cue = ""
	for number, audio in enumerate(music_of(sample), start=2):
		raw = folder / f"track{number:02}.bin"
		made = run_command(["ffmpeg", "-v", "error", "-y", "-i", audio, "-f", "s16le", "-ar", "44100", "-ac", "2", raw])
		if made.returncode != 0:
			raise RuntimeError(f"ffmpeg on {audio.name}: {made.stdout.strip()}")
		with open(raw, "ab") as track:
			track.write(bytes(-raw.stat().st_size % SECTOR))
		cue += f'FILE "{raw.name}" BINARY\n  TRACK {number:02} AUDIO\n'
		cue += "    PREGAP 00:02:00\n" if number == 2 else ""
		cue += "    INDEX 01 00:00:00\n"
	return cue


def sound_of(command, what):
	"""(left, right) of the 16-bit sound a command writes."""
	made = subprocess.run([str(c) for c in command], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
	if made.returncode != 0 or not made.stdout:
		raise RuntimeError(f"ffmpeg on {what}: {made.stderr.decode(errors='replace').strip()}")
	samples = array.array("h", made.stdout[:len(made.stdout) // 4 * 4])
	if sys.byteorder == "big":
		samples.byteswap()
	return samples[0::2], samples[1::2]


def alike(piece, sound, at):
	"""(how alike, the sound's level against the piece's) with the piece at that sample of the sound."""
	there = sound[at:at + len(piece)]
	both = sum(map(operator.mul, piece, there))
	own, its = math.sumprod(piece, piece), math.sumprod(there, there)
	if len(there) < len(piece) or own == 0 or its == 0:
		return 0.0, 0.0
	return both / math.sqrt(own * its), math.sqrt(its / own)


def find(piece, sound, first, last):
	"""(how alike, the sample) of the place between two where the sound is most like the piece."""
	def means(samples):
		return [sum(samples[i:i + COARSE]) for i in range(0, len(samples) - COARSE + 1, COARSE)]
	first = max(0, first)
	coarse = means(sound[first:last + len(piece)])
	small = means(piece)
	size = math.sqrt(math.sumprod(small, small))
	values = []
	energy = math.sumprod(coarse[:len(small)], coarse[:len(small)])
	for at in range(len(coarse) - len(small) + 1):
		values.append(math.sumprod(small, coarse[at:at + len(small)]) / math.sqrt(energy) / (size or 1)
			if energy > 0 else 0)
		if at + len(small) < len(coarse):
			energy += coarse[at + len(small)] ** 2 - coarse[at] ** 2
	# Every place nearly as good, one for each stretch of a piece, sample by sample; and of those as good as the best, the
	# first: a movie that plays again has every piece twice.
	places, least = {}, 0.9 * max(max(values, default=0), ALIKE)
	for at, value in enumerate(values):
		if value >= least and value > places.get(at // len(small), (0, 0))[0]:
			places[at // len(small)] = (value, at)
	found = []
	for _, near in places.values():
		middle = first + near * COARSE
		found.append(max((alike(piece, sound, at)[0], at) for at in range(max(0, middle - COARSE), middle + COARSE + 1)))
	best = max((value for value, _ in found), default=0.0)
	return next(((value, at) for value, at in found if value >= best - 0.005), (0.0, 0))


def faster(piece, rate):
	"""The piece at that many times its pitch, its end silent."""
	result = []
	for i in range(len(piece)):
		at, part = divmod(i * rate, 1)
		at = int(at)
		result.append(piece[at] * (1 - part) + piece[at + 1] * part if at + 1 < len(piece) else 0)
	return result


def sound_check(sounds, sample, wav):
	"""(error or None, detail): the sounds a sample plays, in the WAV of its run."""
	run_sides = sound_of(["ffmpeg", "-v", "error", "-i", wav, "-f", "s16le", "-"], wav.name)
	run_both = [a + b for a, b in zip(*run_sides)]
	details = []
	begin = int(SOUND_FROM * FIELD_SECONDS * RATE)
	for path, options, added in sounds:
		name = Path(path).name
		sides = sound_of(["ffmpeg", "-v", "error", *options, "-i", sample / path, "-f", "s16le", "-ar", RATE, "-ac", "2",
			"-"], name)
		both = [a + b for a, b in zip(*sides)]
		if added:
			sides = (both, both)
		# Where each piece starts: the loudest of each stretch.
		stretch = int(PIECE_EVERY * RATE)
		starts = []
		for i in range(0, max(1, len(both) - PIECE + 1), stretch):
			places = range(i, max(i + 1, min(i + stretch, len(both) - PIECE + 1)), PIECE // 2)
			loudest = max(places, key=lambda at: math.sumprod(both[at:at + PIECE], both[at:at + PIECE]))
			if any(both[loudest:loudest + PIECE]):
				starts.append(loudest)
		origin, least, levels, found = None, 1.0, [], 0
		for start in starts:
			piece = both[start:start + PIECE]
			if origin is None:
				value, at = find(piece, run_both, begin, len(run_both))
				semitone, _ = find(faster(piece, SEMITONE), run_both, begin, len(run_both))
				if semitone >= ALIKE:
					return f"{name}: the control, a piece a semitone up, is found ({semitone:.3f})", ""
				origin = at - start
			elif origin + start + PIECE + NEAR > len(run_both):
				break
			else:
				value, at = find(piece, run_both, origin + start - NEAR, origin + start + NEAR)
			if value < ALIKE:
				return f"{name}: the piece at {start / RATE:.2f} s isn't in the sound ({value:.3f})", ""
			least, found = min(least, value), found + 1
			levels.append([20 * math.log10(alike(side[start:start + PIECE], run_side, at)[1] or 1e-9)
				if any(side[start:start + PIECE]) else None for side, run_side in zip(sides, run_sides)])
			left, right = levels[-1]
			if left is not None and right is not None and abs(left - right) > SIDES_DB:
				return f"{name}: at {start / RATE:.2f} s the left at {left:.1f} dB and the right at {right:.1f}", ""
		level = [db for pair in levels for db in pair if db is not None]
		details.append(f"{name} from frame {origin / RATE / FIELD_SECONDS:.0f}: {found} of {len(starts)} pieces"
			f"{' (the run ends before the others)' if found < len(starts) else ''}, alike {least:.3f} or more (a semitone"
			f" up isn't there), {min(level):.1f} to {max(level):.1f} dB")
		begin = origin + (starts[found - 1] + PIECE)
	return None, "; ".join(details)


def boot(args, run, name, sample, kit, folder):
	"""(error or None, detail): the sample's disc on the emulator."""
	if SOUND_DRIVER.search((sample / "makefile").read_text(encoding="utf-8")):
		for part in SOUND_FOLDERS:
			shutil.copytree(kit / part, sample / "cd" / "data", dirs_exist_ok=True)
	try:
		tracks = tracks_write(sample, folder)
	except (OSError, RuntimeError) as e:
		return str(e), ""
	disc = run_command([args.satdisc, "iso", "--full-names", sample / "cd" / "data", kit / "IP.BIN", folder, "disc"])
	if disc.returncode != 0:
		return f"satdisc: {disc.stdout.strip()}", ""
	cue = folder / "disc.cue"
	cue.write_text('FILE "disc.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n' + tracks,
		encoding="ascii")
	png = folder / "frame.png"
	frames = args.frames or FRAMES_OF.get(name, FRAMES)
	extra = [f"--events={frames - EVENTS_FRAMES}-{frames}"]
	wav = folder / "sound.wav"
	if name in SOUNDS:
		extra += ["--audio", wav]
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, png, extra_args=extra)
	if code != 0:
		return f"the emulator exited {code}: {(stderr.splitlines() or lines or [''])[-1]}", ""
	steps = sum(1 for line in lines if STEP.match(line))
	width, height, rgba = framecheck.read_rgba(png)
	colours = len({bytes(rgba[i:i + 4]) for i in range(0, len(rgba), 4)})
	detail = f"libsgl's step in {steps} of the last {EVENTS_FRAMES} V-blank-outs, {width}x{height}, {colours} colours"
	if steps < STEPS_MIN and name not in RETURNS:
		return f"it stopped: {detail}", detail
	if colours < 2:
		return f"a frame of one colour: {detail}", detail
	if name in SOUNDS:
		try:
			error, heard = sound_check(SOUNDS[name], sample, wav)
		except (OSError, RuntimeError) as e:
			error, heard = str(e), ""
		return error, f"{detail}; {heard}"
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
	"""The sample's own folder, with no spaces nor parentheses: make takes the path of a file (SGLDIR's) as several at
	each space, and the shell stops at a parenthesis. SaturnRingLib's own modules/sgl has neither in its path."""
	return base / re.sub(r"[^\w.-]", "_", name)


def check_sample(args, run, name, base):
	folder = folder_of(base, name)
	folder.mkdir()
	error, sample, kit = link(args, name, folder)
	if error is None and run is not None:
		error, detail = boot(args, run, name, sample, kit, folder)
		return name, error, detail
	return name, error, "linked"


def main():
	parser = argparse.ArgumentParser(description="SaturnRingLib's samples linked against our libraries (#932).")
	parser.add_argument("build", type=Path, help="the sdk's build tree, with saturnringlib_sgl built")
	parser.add_argument("--srl", type=Path, required=True, help="a SaturnRingLib checkout without modules/sgl")
	parser.add_argument("--sample", action="append", help="only this one (its folder's name); may be repeated")
	parser.add_argument("--jobs", type=int, default=JOBS, help=f"samples at once (default and most: {JOBS})")
	parser.add_argument("--keep", type=Path, metavar="FOLDER", help="build in this new folder and keep it")
	parser.add_argument("--toolchain", type=Path, default=Path.home() / ".local" / "x-tools" / "sh2eb-elf")
	parser.add_argument("--satdisc", type=Path, help="satdisc (default: the one on PATH)")
	parser.add_argument("--boot", action="store_true", help="run each one's disc on the emulator too")
	parser.add_argument("--frames", type=int, help=f"the frames of every sample (default {FRAMES}, or FRAMES_OF's)")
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
	if args.boot and shutil.which("ffmpeg") is None and any(name in SOUNDS for name in samples):
		problems.append("no ffmpeg on PATH, for the audio tracks and the sounds' check")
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
		with ThreadPoolExecutor(max_workers=max(1, min(args.jobs, JOBS))) as pool:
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
