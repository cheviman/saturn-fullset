#!/usr/bin/env python3
"""
Name:         disc_maker_test.py
Description:  The disc maker's own test (#1099), with no Saturn: a made-up game (tools/tests/disc_maker) with every kind of
              input and of line, whose kit is written here. The disc is read back with satdisc_test.py's reader of
              ISO 9660, and each file compared with the bytes worked out here.
Version:      0.3.0
Created:      27-12-2026
Modified:     28-12-2026 (0.3.0: a packed file and audio tracks of the player's, #1101); 28-12-2026 (0.2.0: each file of the kit taken out and cut, #1103; prepare's own runs, #1102)
Author:       Sebastian Toyos

    py tools/tests/disc_maker_test.py [--cmake PATH] [--generator NAME] [--sdl FOLDER] [--maker FOLDER] [--work FOLDER]

--sdl is SDL 3's source (emu/third_party/SDL has it): with it the maker has its window, and the window's states are drawn
to pictures in <work>/states with no display. --maker is the maker's sources, the repository's by default (an installed
Janus has them in share/janus/maker). --work is a folder of its own, kept.

What it checks: the disc from the files as they are and from .zip files under other names is the same image; without the
optional input the disc goes without its file; a wrong ROM, a set that lacks a file, a kit with any of its files missing, cut
or changed, or of another version, a run that fails and one cut in the middle each leave the disc of before as it was, say what is wrong by its
name, and leave nothing behind; the runs go at the same time, prepare's own too, which are counted, told when one fails
and end with a maker that is stopped; a packed file of the player's is on the disc packed (read back with a decoder of this
file's own), and the player's audio tracks are beside the kit's, a left-out one as silence, a missing, empty or cut one
refused; pack_disc_maker.py's package has the maker and the kit, and stops at a file or a track of the player's.
"""

import argparse
import os
import random
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "tests"))
import satdisc_test  # noqa: E402

MAKER = Path(__file__).resolve().parents[1] / "maker"

EPOCH = "1766300000"
KEY = 90                                     # the test game's first_options
SLOW = 3                                     # seconds each `xor` file takes in the cases that need it slow
SECTOR = 2352
PLAYERS = ("GAME.ROM", "UPPER.BIN", "SET.BIN", "READY.BIN", "LEVEL.BIN", "S1.BIN", "S2.BIN", "S3.BIN", "S4.BIN", "MUSIC.BIN",
	"packed/PACKED.BIN")
# the player's tracks: the file in the kit's audio/ and the name the list has
TRACKS = (("02.raw", "SONG.RAW"), ("03.raw", "TUNE.RAW"))
PREGAP = 150                                 # sectors of silence before each track
SILENT = 300                                 # the sectors of a track left out

# The groups of cases run at the same time, each in a folder of its own; what each says is printed when it ends.
said = threading.local()


def check(good, what, detail=""):
	said.lines.append(f"{'ok  ' if good else 'FAIL'} {what}")
	if not good:
		said.failed += 1
		if detail:
			said.lines.append(detail)
	return good


def group(cases, *args):
	said.lines, said.failed = [], 0
	try:
		cases(*args)
	except Exception as e:  # noqa: BLE001 (the other groups go on, and this one counts as failed)
		check(False, f"{cases.__name__}: {type(e).__name__}: {e}")
	return said.lines, said.failed


def xor(data, value):
	return bytes(b ^ value for b in data)


def unpacked(data):
	"""The bytes a packed file holds (fs_pack.h: the 16-byte header, then an LZ4 block), None when it isn't one"""
	if len(data) < 16 or data[:5] != b"SPK\x01\x02" or int.from_bytes(data[12:16], "big") != len(data) - 16:
		return None
	block, out, at = data[16:], bytearray(), 0

	def length(n, at):
		if n == 15:
			while True:
				n += block[at]
				at += 1
				if block[at - 1] != 255:
					break
		return n, at

	while at < len(block):
		token = block[at]
		n, at = length(token >> 4, at + 1)
		out += block[at:at + n]
		at += n
		if at >= len(block):
			break
		offset = int.from_bytes(block[at:at + 2], "little")
		n, at = length(token & 15, at + 2)
		for _ in range(n + 4):
			out.append(out[-offset])
	return bytes(out) if len(out) == int.from_bytes(data[8:12], "big") else None


def track_file(data):
	"""A track's file as the disc has it: the pregap, the samples, and its last sector padded"""
	return bytes(PREGAP * SECTOR) + data + bytes(-len(data) % SECTOR)


def stamped(lines):
	"""image.txt's bytes: the lines and the "end" line that sums them (satdisc_iso.h), as `satdisc kit` writes them"""
	text = "".join(line + "\n" for line in lines).encode()
	return text + b"end %08x\n" % zlib.crc32(text)


def kit_damage(place, first):
	"""Each file of the kit taken out, and cut, in turn (#1103): refused by its name, and the disc of before stays"""
	kit = place.folder / "saturn"
	for path in sorted(p for p in kit.rglob("*") if p.is_file()):
		name = path.relative_to(kit).as_posix()
		data = path.read_bytes()
		path.unlink()
		refused(place, f"a kit without {name}", [path.name], first)
		# (image.txt is cut in the middle: without its last LF alone it says the same)
		path.write_bytes(data[:len(data) // 2 if name == "image.txt" else -1])
		refused(place, f"a kit with {name} cut", [path.name], first)
		path.write_bytes(data)
	(kit / "cd" / "A.BIN").write_bytes(xor((kit / "cd" / "A.BIN").read_bytes(), 1))
	refused(place, "a kit with a file of other bytes and the same size", ["A.BIN"], first)
	(kit / "cd" / "A.BIN").write_bytes(xor((kit / "cd" / "A.BIN").read_bytes(), 1))
	text = (kit / "image.txt").read_bytes()
	lines = text.decode().splitlines()[:-1]
	(kit / "image.txt").write_bytes(stamped(["satdisc-kit 1", *(x for x in lines[1:] if not x.startswith("file "))]))
	refused(place, "a kit of an older Janus, with no list of its files", ["older Janus"], first)
	(kit / "image.txt").write_bytes(text.replace(b"\n", b"\r\n"))
	r = place.run()
	check(r.returncode == 0 and place.made() == first, "image.txt with CR LF: the same disc", r.stdout + r.stderr)
	(kit / "image.txt").write_bytes(text)


class Game:
	"""The player's files, the kit, and the disc they must give."""

	def __init__(self):
		rnd = random.Random(1099)
		self.rom = rnd.randbytes(5000)
		self.set = {"a.ic1": rnd.randbytes(700), "b.ic2": b"janus " * 3000, "c.ic3": rnd.randbytes(33)}
		self.music = rnd.randbytes(2048)
		self.track = rnd.randbytes(SECTOR * 5)
		self.kit = {"IP.BIN": rnd.randbytes(6000), "A.BIN": rnd.randbytes(9000), "DATA/WORLD.DAT": rnd.randbytes(100),
			"ABS.TXT": b"abstract", "BIB.TXT": b"bibliography", "CPY.TXT": b"copyright", "ZONES.OVL": rnd.randbytes(3000)}

	def tracks(self, music=True):
		"""The disc's three track files: the kit's, and the player's two"""
		tune = xor(self.music, KEY ^ 6) if music else bytes(SILENT * SECTOR)
		return [track_file(self.track), track_file(xor(self.rom, KEY ^ 7)), track_file(tune)]

	def disc(self, music=True):
		level = (ROOT / "tools/tests/disc_maker/levels/first.txt").read_bytes()
		files = {name: data for name, data in self.kit.items() if name != "IP.BIN"}
		files |= {"GAME.ROM": self.rom, "UPPER.BIN": xor(self.rom, KEY ^ 1), "SET.BIN": b"".join(self.set.values()), "READY.BIN": b"ready 700",
			"LEVEL.BIN": level}
		for n in range(1, 5):
			files[f"S{n}.BIN"] = xor(self.rom, KEY ^ (10 + n))
		if music:
			files["MUSIC.BIN"] = xor(self.music, KEY ^ 3)
		# (compared unpacked)
		files["PACKED.BIN"] = b"".join(self.set.values())
		return files

	def write_header(self, folder):
		folder.mkdir(parents=True, exist_ok=True)
		lines = []
		for name, data in (("ROM", self.rom), *((n[0].upper(), d) for n, d in self.set.items())):
			lines += [f"#define {name}_SIZE {len(data)}", f"#define {name}_CRC {zlib.crc32(data):#x}u"]
		(folder / "inputs.h").write_text("\n".join(lines) + "\n")

	def write_kit(self, folder):
		for name, data in self.kit.items():
			(folder / "cd" / name).parent.mkdir(parents=True, exist_ok=True)
			(folder / "cd" / name).write_bytes(data)
		(folder / "audio").mkdir()
		(folder / "audio" / "01.raw").write_bytes(self.track)
		listed = sorted([("cd/" + name, data) for name, data in self.kit.items()] + [("audio/01.raw", self.track)])
		lines = ["satdisc-kit 2", "names level1", "order LEVEL.BIN", "order MUSIC.BIN", *(f"player {n}" for n in PLAYERS),
			*(f"player audio/{file} {name}" for file, name in TRACKS),
			"track 01.raw", *(f"track {file}" for file, name in TRACKS), *(f"file {len(data)} {zlib.crc32(data):08x} {name}" for name, data in listed)]
		(folder / "image.txt").write_bytes(stamped(lines))


class Place:
	"""A folder as the player unzips it: the maker, its kit and what they put beside it."""

	def __init__(self, folder, maker, game, plain=False, music=True):
		self.folder, self.game = folder, game
		if folder.exists():
			shutil.rmtree(folder)
		folder.mkdir(parents=True)
		self.maker = folder / maker.name
		shutil.copy2(maker, self.maker)
		game.write_kit(folder / "saturn")
		if plain:
			(folder / "game.rom").write_bytes(game.rom)
			(folder / "set").mkdir()
			for name, data in game.set.items():
				(folder / "set" / name).write_bytes(data)
		else:
			self.zip("game.zip", {"roms/Game (World).bin": game.rom, "readme.txt": b"a scan"})
			self.zip("set.zip", {f"other{i}": d for i, d in enumerate(game.set.values())})
		if music:
			(folder / "music.bin").write_bytes(game.music)

	def zip(self, name, files):
		with zipfile.ZipFile(self.folder / name, "w", zipfile.ZIP_DEFLATED) as f:
			for path, data in files.items():
				f.writestr(path, data)

	def env(self, **more):
		return {**os.environ, "SOURCE_DATE_EPOCH": EPOCH, **{f"DISC_MAKER_TEST_{k}": str(v) for k, v in more.items()}}

	def run(self, *options, **more):
		"""With an option it is a console program that doesn't wait; its own output folder is the default one."""
		return subprocess.run([str(self.maker), "--out", str(self.folder), *map(str, options)], env=self.env(**more),
			cwd=tempfile.gettempdir(), stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8",
			errors="replace", timeout=120)

	def made(self):
		"""Every file of the disc's folder, or {}"""
		disc = self.folder / "TestGame"
		return {p.relative_to(disc).as_posix(): p.read_bytes() for p in sorted(disc.rglob("*")) if p.is_file()}

	def left(self):
		"""What a run left beside the disc"""
		return (self.folder / "TestGame.making").exists()


def build(args, work, game):
	game.write_header(work / "data")
	command = [args.cmake, "-S", str(ROOT / "tools/tests/disc_maker"), "-B", str(work / "build"), "-DCMAKE_BUILD_TYPE=Release",
		f"-DMAKER_TEST_DATA={(work / 'data').as_posix()}"]
	if args.generator:
		command += ["-G", args.generator]
	if args.sdl:
		command.append(f"-DDISC_MAKER_SDL_SOURCE={Path(args.sdl).resolve().as_posix()}")
	if args.maker:
		command.append(f"-DMAKER_DIR={Path(args.maker).resolve().as_posix()}")
	for step in (command, [args.cmake, "--build", str(work / "build"), "--config", "Release", "--parallel", "8"]):
		r = subprocess.run(step, capture_output=True, text=True, encoding="utf-8", errors="replace")
		if r.returncode:
			print((r.stdout + r.stderr)[-6000:])
			sys.exit("the maker doesn't build")
	exe = ".exe" if os.name == "nt" else ""
	found = {n: next(iter((work / "build").rglob(n + exe)), None) for n in ("Test Saturn", "states")}
	return found["Test Saturn"], found["states"]


def same_disc(what, place, want):
	made = place.made()
	names = [f"TestGame-0{n}.bin" for n in (1, 2, 3)]
	if not check(set(made) == {"TestGame.iso", "TestGame.cue", *names},
			f"{what}: the image, its three tracks and the cue", repr(sorted(made))):
		return None
	files = satdisc_test.read_tree(made["TestGame.iso"], False)[0]
	files = {name.split(";")[0]: data for name, data in files.items()}
	if "PACKED.BIN" in files:
		packed = files["PACKED.BIN"]
		files["PACKED.BIN"] = unpacked(packed)
		check(len(packed) < len(want["PACKED.BIN"]) // 2, f"{what}: PACKED.BIN is packed", f"{len(packed)} bytes")
	wrong = [n for n in sorted(set(files) | set(want)) if files.get(n) != want.get(n)]
	check(not wrong, f"{what}: the disc's {len(want)} files", f"differ or missing: {wrong}")
	tracks = place.game.tracks(music="MUSIC.BIN" in want)
	wrong = [name for name, data in zip(names, tracks) if made[name] != data]
	check(not wrong, f"{what}: the three audio tracks", f"differ: {wrong}")
	# Mednafen takes no path with a folder in it with its settings as they come (#1116).
	named = [line.split(b'"')[1] for line in made["TestGame.cue"].splitlines() if line.startswith(b"FILE ")]
	check(named == [b"TestGame.iso", *(n.encode() for n in names)], f"{what}: the cue names its files with no folder",
		repr(named))
	return made


def refused(place, what, words, before, **more):
	"""A run that must fail saying each of the words, with the disc of before as it was and nothing left"""
	r = place.run(**more)
	check(r.returncode == 1 and all(w in r.stderr for w in words), f"{what}: refused, naming it", (r.stdout + r.stderr)[-1500:])
	check(place.made() == before and not place.left(), f"{what}: the disc of before is as it was, nothing left")


def cut(place, before, mark):
	"""The maker stopped in the middle of its runs, as by its window's X in the task manager"""
	out = place.folder / "TestGame.making" / "out"
	mark.unlink(missing_ok=True)
	process = subprocess.Popen([str(place.maker), "--out", str(place.folder)], env=place.env(SLOW=SLOW, MARK=mark),
		stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
	limit = time.time() + 30
	while time.time() < limit and not (out / "S1.BIN").exists():
		time.sleep(0.02)
	started = (out / "S1.BIN").exists()
	process.kill()
	process.wait()
	check(started and place.made() == before and place.left(), "cut in the middle: the disc of before is as it was")
	time.sleep(SLOW + 1)
	check(not mark.exists(), "cut in the middle: its runs ended with it", mark.read_text() if mark.exists() else "")
	r = place.run()
	check(r.returncode == 0 and not place.left(), "the next run cleans what was left", r.stdout + r.stderr)
	if os.name != "nt":
		# (a run that starts once its maker is gone: by chance the kill above leaves one, here its parent is another)
		out = mark.with_name("orphan.bin")
		for parent, code in ((os.getpid(), 0), (os.getpid() + 1, 1)):
			out.unlink(missing_ok=True)
			r = subprocess.run([str(place.maker), "--write", "copy", str(place.maker), str(out)], stdin=subprocess.DEVNULL,
				env={**place.env(), "DISC_MAKER_PARENT": str(parent)}, capture_output=True, text=True, errors="replace")
			check(r.returncode == code and out.exists() == (code == 0),
				"a run " + ("of its own maker writes" if code == 0 else "whose maker is gone writes nothing"), r.stderr)


def prepare_runs(maker, game, work):
	"""The runs prepare asks for (disc_maker_run, #1102): counted, one that fails told by its line, several at a time, and
	ended with a maker stopped while they go"""
	place = Place(work / "prepare", maker, game)
	r = place.run()
	check(r.returncode == 0 and "prepare      (1 of 1)" in r.stdout and "prepare      (10 of 10)" in r.stdout,
		"prepare's runs: each call's counted in the log", r.stdout + r.stderr)
	first = place.made()
	refused(place, "a run prepare asked for fails", ["What the disc needs", "part 4: the test asked it to fail"], first,
		PREPARE_FAIL=4)
	if (os.cpu_count() or 1) >= 4:
		start = time.time()
		r = place.run(PREPARE_SLOW=2)
		took = time.time() - start
		check(r.returncode == 0 and took < 12, f"its ten runs of 2 s each at the same time: {took:.1f} s", r.stdout + r.stderr)

	# stopped while they go: once every one there is room for has written its file, so none is still starting
	mark = work / "prepare-mark.txt"
	mark.unlink(missing_ok=True)
	folder = place.folder / "TestGame.making"
	process = subprocess.Popen([str(place.maker), "--out", str(place.folder)], env=place.env(PREPARE_SLOW=SLOW, MARK=mark),
		stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
	at_once = min(10, os.cpu_count() or 1)
	limit = time.time() + 30
	while time.time() < limit and len(list(folder.glob("part*.bin"))) < at_once:
		time.sleep(0.02)
	started = len(list(folder.glob("part*.bin"))) >= at_once
	process.kill()
	process.wait()
	check(started and place.made() == first and place.left(), "cut in prepare: the disc of before is as it was")
	time.sleep(SLOW + 1)
	check(not mark.exists(), "cut in prepare: its runs ended with it", mark.read_text() if mark.exists() else "")


def pictures(states, place, out):
	"""{state: the picture's (width, height, how many red dots, how many yellow)}"""
	out.mkdir(parents=True, exist_ok=True)
	r = subprocess.run([str(states), str(place.folder) + os.sep, str(out)], env=place.env(), stdin=subprocess.DEVNULL,
		capture_output=True, text=True, errors="replace", timeout=120)
	got = {}
	for path in sorted(out.glob("*.bmp")):
		data = path.read_bytes()
		start, width, height, bits = (int.from_bytes(data[a:b], "little", signed=True) for a, b in ((10, 14), (18, 22), (22, 26), (28, 30)))
		step = bits // 8
		row = (width * step + 3) & ~3
		dots = {}
		for y in range(abs(height)):
			line = data[start + y * row:start + y * row + width * step]
			for x in range(0, len(line), step):
				dot = line[x:x + 3]
				dots[dot] = dots.get(dot, 0) + 1
		got[path.stem] = (width, abs(height), dots.get(bytes((90, 110, 255)), 0), dots.get(bytes((64, 220, 255)), 0))
	return r, got


def window(name, states, game, work):
	"""The window in a folder that is ready, that lacks the ROM, or whose ROM is another"""
	# (the program that draws has the test's maker inside, and starts itself again for the disc's files)
	place = Place(work / "window" / name, states, game, music=name != "ready")
	if name == "missing":
		(place.folder / "game.zip").unlink()
	elif name == "wrong":
		place.zip("game.zip", {"game.rom": xor(game.rom, 1)})
	r, got = pictures(states, place, work / "states" / name)
	if not check(r.returncode == 0 and set(got) == {"idle", "working", "end"}, f"window, {name}: its states are drawn",
			f"{r.returncode} {r.stderr} {sorted(got)}"):
		return
	red = {state: dots[2] > 0 for state, dots in got.items()}
	good = name == "ready"
	check(red["idle"] == red["end"] == (not good) and got["idle"][3] > 0, f"window, {name}: red only when something is wrong",
		repr(got))
	check(bool(place.made()) == good, f"window, {name}: {'the disc is made' if good else 'no disc'}")
	if good:
		told = (work / "states" / name / "steps.txt").read_text().splitlines()
		# (this folder has no music: the run that names it is left out, so nine)
		want = [f"{n} 9 getting the test ready" for n in range(10)]
		check([line for line in told if line.split(" ")[1] == "9" and "ready" in line] == want,
			"window: prepare's runs are counted while it lasts", "\n".join(told))


def plain_files(maker, game, work):
	plain = Place(work / "plain", maker, game, plain=True)
	start = time.time()
	r = plain.run(SLOW=2)
	took = time.time() - start
	check(r.returncode == 0, "from the files as they are: made", r.stdout + r.stderr)
	same_disc("from the files as they are", plain, game.disc())
	if (os.cpu_count() or 1) >= 4:
		check(took < 10, f"its six files of 2 s each at the same time: {took:.1f} s")


def no_music(maker, game, work):
	quiet = Place(work / "quiet", maker, game, music=False)
	r = quiet.run()
	check(r.returncode == 0 and "without the music" in r.stdout, "without the music: made, and said", r.stdout + r.stderr)
	check("prepare      (9 of 9)" in r.stdout, "without the music: prepare's run that names it is left out", r.stdout)
	same_disc("without the music", quiet, game.disc(music=False))


def old_layout(place, first, kit):
	"""A disc of before with more tracks, and one of before #1116 with them in a folder: the new disc leaves none of its
	tracks behind, and no file that isn't the disc's is touched"""
	disc = place.folder / "TestGame"
	stale = {"TestGame-02.bin": b"a track of a disc with more", "TestGame-98.bin": b"the last one there can be",
		"TestGame.audio/01.bin": b"a track of before #1116"}
	others = {"TestGame-1.bin": b"not a track's name", "TestGame-01.bin.bak": b"nor this", "Other-01.bin": b"another disc's",
		"TestGame-99.bin": b"past the last track"}
	(disc / "TestGame.audio").mkdir()
	for name, data in {**stale, **others}.items():
		(disc / name).write_bytes(data)
	if os.name == "nt":
		# the second of the old tracks is open: the first, already taken out, goes back
		before = place.made()
		with open(disc / "TestGame-02.bin", "rb"):
			refused(place, "an old track another program has open", ["TestGame-02.bin"], before)
	r = place.run()
	check(r.returncode == 0, "over a disc of before: made", r.stdout + r.stderr)
	check(place.made() == {**first, **others} and not (disc / "TestGame.audio").exists(),
		"over a disc of before: none of its old tracks, and the other files as they were", repr(sorted(place.made())))
	for name in others:
		(disc / name).unlink()


def player_refusals(place, text, first):
	"""A packed file and a track of the player's that are missing, empty or cut (#1101), and a kit that has another of them"""
	kit = place.folder / "saturn"
	refused(place, "a packed file that isn't written", ["PACKED.BIN can't be written"], first, NOTHING="PACKED.BIN")
	refused(place, "an empty packed file", ["PACKED.BIN can't be packed", "empty"], first, EMPTY="PACKED.BIN")
	refused(place, "a track that isn't written", ["SONG.RAW can't be written"], first, NOTHING="SONG.RAW")
	refused(place, "an empty track", ["02.raw", "can't be empty"], first, EMPTY="SONG.RAW")
	refused(place, "a track cut in a sample", ["02.raw", "not whole stereo samples"], first, CUT="SONG.RAW")
	lines = text.decode().splitlines()[:-1]
	for old, new, what in (("player packed/PACKED.BIN", "player PACKED.BIN", "a kit whose packed file the list doesn't pack"),
			("player audio/02.raw SONG.RAW", "player audio/02.raw OTHER.RAW", "a kit with another track of the player's")):
		(kit / "image.txt").write_bytes(stamped([new if x == old else x for x in lines]))
		refused(place, what, ["another version"], first)
	(kit / "image.txt").write_bytes(text)


def zip_files(maker, game, work):
	"""The disc from .zip files, and then every refusal: each starts from that disc and must leave it"""
	# (a folder with a space, a letter past ASCII and some no one ANSI code page has with it, as a player's, #1094)
	zips = Place(work / "Juego se\u00f1al \u30bb\u30fc\u30d6", maker, game)
	r = zips.run()
	check(r.returncode == 0, "from .zip files: made", r.stdout + r.stderr)
	first = same_disc("from .zip files", zips, game.disc())
	check(not zips.left(), "from .zip files: nothing left")
	if not first:
		return
	other = Place(work / "other", maker, game, plain=True)
	other.run()
	check(other.made() == first, "from the files as they are: the same disc, byte for byte")

	zips.zip("game.zip", {"game.rom": game.rom[:-1] + bytes([game.rom[-1] ^ 1])})
	refused(zips, "a ROM with a byte changed", ["Game ROM", "game.rom"], first)
	(zips.folder / "game.zip").unlink()
	refused(zips, "no ROM", ["Game ROM", "not found", "Put game.rom beside"], first)
	zips.zip("game.zip", {"game.rom": game.rom})
	zips.zip("set.zip", {n: d for n, d in game.set.items() if n != "b.ic2"})
	refused(zips, "a set without a file", ["Sound ROMs", "b.ic2"], first)
	zips.zip("set.zip", game.set)
	kit = zips.folder / "saturn"
	kit_damage(zips, first)
	text = (kit / "image.txt").read_bytes()
	lines = [line for line in text.decode().splitlines()[:-1] if line != "player S4.BIN"]
	(kit / "image.txt").write_bytes(stamped(lines))
	refused(zips, "a kit of another version", ["another version"], first)
	(kit / "image.txt").write_bytes(text)
	refused(zips, "a file whose run fails", ["S2.BIN", "the test asked it to fail"], first, FAIL=12)
	player_refusals(zips, text, first)
	cut(zips, first, work / "mark.txt")
	check(zips.made() == first, "and makes the same disc")
	if os.name == "nt":
		# (what another program has open Windows doesn't move: the new disc has other bytes, and none may be left there)
		other_bytes = xor(game.kit["A.BIN"], 1)
		(kit / "cd" / "A.BIN").write_bytes(other_bytes)
		lines = [line for line in text.decode().splitlines()[:-1] if not line.endswith(" cd/A.BIN")]
		(kit / "image.txt").write_bytes(stamped([*lines, f"file {len(other_bytes)} {zlib.crc32(other_bytes):08x} cd/A.BIN"]))
		with open(zips.folder / "TestGame" / "TestGame-01.bin", "rb"):
			refused(zips, "an audio track another program has open", ["TestGame-01.bin"], first)
		(kit / "cd" / "A.BIN").write_bytes(game.kit["A.BIN"])
		(kit / "image.txt").write_bytes(text)
	old_layout(zips, first, kit)
	r = zips.run("--rom", "x" * 1200)
	check(r.returncode == 2 and "too long" in r.stderr, "a path longer than it can hold: said")
	r = zips.run("--help")
	check(r.returncode == 0 and "--rom" in r.stdout, "--help: its options")
	r = zips.run("--nothing")
	check(r.returncode == 2 and "--rom" in r.stderr and "--saturn" in r.stderr, "an option it hasn't: its options are said")


def package(maker, game, work):
	"""The .zip that is given: the maker and the kit, and never a file of the player's, however its line names it"""
	place = Place(work / "package", maker, game)
	kit, out = place.folder / "saturn", work / "package" / "dist" / "test-1.0.zip"
	(work / "package" / "README.txt").write_text("the test's\n")

	def pack():
		out.unlink(missing_ok=True)
		return subprocess.run([sys.executable, str(MAKER / "pack_disc_maker.py"), "--title", "Test Saturn", "--kit", str(kit),
			"--readme", str(work / "package" / "README.txt"), "--linux", str(maker), "--out", str(out)], capture_output=True, text=True,
			errors="replace")

	r = pack()
	if check(r.returncode == 0 and out.exists(), "the package: made", r.stdout + r.stderr):
		with zipfile.ZipFile(out) as f:
			names = {n.removeprefix("test-1.0/") for n in f.namelist()}
		want = {"README.txt", "Test Saturn (Linux)"} | {"saturn/" + p.relative_to(kit).as_posix() for p in kit.rglob("*") if p.is_file()}
		check(names == want, "the package: the maker, the kit and nothing else", repr(names ^ want))
	text = (kit / "image.txt").read_bytes()
	for held, told in (("cd/PACKED.BIN", ["PACKED.BIN"]), ("audio/02.raw", ["audio/02.raw", "SONG.RAW"]),
			("audio/03.RAW", ["TUNE.RAW"])):
		(kit / held).write_bytes(b"of the player's")
		r = pack()
		check(r.returncode != 0 and all(t in r.stderr for t in told) and not out.exists(),
			f"the package: {held}, the player's, stops it", r.stderr)
		(kit / held).unlink()
	for name in ("cd/ZONES.OVL", "audio/01.raw"):
		data = (kit / name).read_bytes()
		(kit / name).write_bytes(data[:-1])
		r = pack()
		check(r.returncode != 0 and name in r.stderr and not out.exists(), f"the package: {name} cut stops it", r.stderr)
		(kit / name).unlink()
		r = pack()
		check(r.returncode != 0 and name in r.stderr and not out.exists(), f"the package: no {name} stops it", r.stderr)
		(kit / name).write_bytes(data)
	(kit / "image.txt").write_bytes(text[:len(text) // 2])
	r = pack()
	check(r.returncode != 0 and "image.txt" in r.stderr and not out.exists(), "the package: image.txt cut stops it", r.stderr)
	for line, name in ((b"player MY MAP.BIN\n", "MY MAP.BIN"), (b"player map.bin\r\n", "MAP.BIN"), (b"\nplayer LAST.BIN", "LAST.BIN")):
		(kit / "image.txt").write_bytes(text + line)
		(kit / "cd" / name).write_bytes(b"rom")
		r = pack()
		check(r.returncode != 0 and name in r.stderr and not out.exists(), f"the package: {name}, the player's, stops it", r.stderr)
		(kit / "cd" / name).unlink()
	(kit / "image.txt").write_bytes(text + b"players MAP.BIN\n")
	r = pack()
	check(r.returncode != 0 and "players MAP.BIN" in r.stderr and not out.exists(), "the package: a line it doesn't know stops it", r.stderr)


def main():
	parser = argparse.ArgumentParser(description="The disc maker's own test (#1099)")
	parser.add_argument("--cmake", default=os.environ.get("CMAKE", "cmake"))
	parser.add_argument("--generator", default=None)
	parser.add_argument("--sdl", default=None, help="SDL 3's source: the maker has its window")
	parser.add_argument("--maker", default=None, help="the maker's sources")
	parser.add_argument("--work", default=None, help="a folder of the test's own, kept")
	args = parser.parse_args()
	failed = 0
	work = Path(args.work).resolve() if args.work else Path(tempfile.mkdtemp(prefix="disc_maker_"))
	work.mkdir(parents=True, exist_ok=True)
	game = Game()
	try:
		maker, states = build(args, work, game)
		groups = [(zip_files, maker, game, work), (plain_files, maker, game, work), (no_music, maker, game, work),
			(prepare_runs, maker, game, work), (package, maker, game, work)]
		if states:
			groups += [(window, name, states, game, work) for name in ("ready", "missing", "wrong")]
		else:
			print("skip the window: no --sdl", flush=True)
		with ThreadPoolExecutor(3) as pool:
			for lines, wrong in pool.map(lambda each: group(*each), groups):
				print("\n".join(lines), flush=True)
				failed += wrong
	finally:
		if not args.work:
			shutil.rmtree(work, ignore_errors=True)
	print(f"{failed} failed" if failed else "all right")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
