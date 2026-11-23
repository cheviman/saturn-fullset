#!/usr/bin/env python3
"""
Name:         satdisc_test.py
Description:  Test satdisc against an independent ISO 9660 reader (xorriso/osirrox).
Version:      0.1.0
Created:      17-11-2026
Modified:     23-11-2026
Author:       Sebastian Toyos

Why the reference is xorriso: an independent reader. A test written against satdisc's own output
would fossilize its bugs.
"""

import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def windows_stack():
	"""Gives satdisc Windows' default 1 MB stack (POSIX only, run before exec). On 18-11-2026 MSVC's
	satdisc died with a stack overflow (0xC00000FD) on hello's disc, while Linux's 8 MB stack hid it:
	this way the Linux and macOS CI catch it too."""
	import resource
	resource.setrlimit(resource.RLIMIT_STACK, (1024 * 1024, resource.getrlimit(resource.RLIMIT_STACK)[1]))


SATDISC_PREEXEC = windows_stack if os.name == "posix" else None

# An audio track's sector: 2352 bytes, 588 stereo samples of 16 bits (#177).
AUDIO_SECTOR = 2352
# The pregap satdisc's cue gives every audio track: INDEX 00 at 00:00:00 and INDEX 01 at 00:02:00 of its
# file, 2 seconds of 75 sectors (#177).
PREGAP_SECTORS = 150


def run_satdisc(satdisc_path, *args):
	return subprocess.run([satdisc_path, *args], preexec_fn=SATDISC_PREEXEC, capture_output=True, text=True)


def check_tracks(satdisc_path, tmp):
	"""satdisc track and the cue of its files (#177): no ISO reader needed, so it runs everywhere. The
	reference is the rule written here: the pregap's silence, the file as it is, the last sector padded
	with silence; and the cue's lines for each track, in its files' order."""
	failures = []
	tracks = tmp / "tracks"
	tracks.mkdir()
	# A file with a partial last sector, and one of whole sectors; the bytes are random so a shift shows.
	cases = [("01.bin", os.urandom(AUDIO_SECTOR * 3 + 100)), ("02.bin", os.urandom(AUDIO_SECTOR * 2))]
	for name, data in cases:
		source = tmp / (name + ".raw")
		source.write_bytes(data)
		res = run_satdisc(satdisc_path, "track", str(source), str(tracks / name))
		if res.returncode != 0:
			failures.append(f"satdisc track {name} exited {res.returncode}: {res.stderr.strip()}")
			continue
		padding = (-len(data)) % AUDIO_SECTOR
		want = bytes(PREGAP_SECTORS * AUDIO_SECTOR) + data + bytes(padding)
		got = (tracks / name).read_bytes()
		if got != want:
			failures.append(f"satdisc track {name}: {len(got)} bytes, want {len(want)} (the pregap, the file, "
				f"{padding} bytes of padding), first difference at {next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))}")

	# What a track can't be: an empty file, and one that isn't whole stereo samples of 16 bits (4 bytes).
	for name, data in [("empty.raw", b""), ("odd.raw", bytes(AUDIO_SECTOR + 2))]:
		source = tmp / name
		source.write_bytes(data)
		out = tmp / (name + ".bin")
		res = run_satdisc(satdisc_path, "track", str(source), str(out))
		if res.returncode == 0:
			failures.append(f"satdisc track {name} ({len(data)} bytes) must be refused (exit 1)")
		if out.exists():
			failures.append(f"satdisc track {name}: refused, but it left {out.name} behind")

	# The cue of the two tracks: the data track, then each file of the folder in order, with its pregap.
	iso = tmp / "tracks.iso"
	iso.write_bytes(bytes(2048 * 16))
	res = run_satdisc(satdisc_path, "cue", str(tracks), str(iso))
	if res.returncode != 0:
		failures.append(f"satdisc cue of the tracks exited {res.returncode}: {res.stderr.strip()}")
	else:
		want_cue = (b'FILE "tracks.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
			b'FILE "tracks/01.bin" BINARY\n  TRACK 02 AUDIO\n    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n'
			b'FILE "tracks/02.bin" BINARY\n  TRACK 03 AUDIO\n    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n')
		got_cue = (tmp / "tracks.cue").read_bytes()
		if got_cue != want_cue:
			failures.append(f"the cue of the tracks is not the expected text: got [{got_cue!r}]")
	return failures


def main():
	# The audio tracks first: they need no ISO reader, so they are checked on every system (#177).
	if len(sys.argv) == 2 and os.path.isfile(sys.argv[1]):
		with tempfile.TemporaryDirectory() as tmpdir:
			# Absolute: Windows' CreateProcess doesn't find a relative path written with '/'.
			failures = check_tracks(str(Path(sys.argv[1]).resolve()), Path(tmpdir))
		if failures:
			for f in failures:
				print(f)
			return 1
		print("ok: satdisc track writes the pregap, the file and its padding; the cue lists the tracks in order")

	# Check for xorriso/osirrox first: on Windows CI there is no ISO reader,
	# and 77 is ctest's SKIP_RETURN_CODE regardless of the satdisc path.
	if shutil.which("xorriso") is None or shutil.which("osirrox") is None:
		print("skip: xorriso/osirrox not installed")
		return 77

	if len(sys.argv) != 2:
		print(f"usage: {sys.argv[0]} <path to satdisc>")
		return 1

	satdisc_path = sys.argv[1]
	if not os.path.isfile(satdisc_path):
		print(f"satdisc not found at {satdisc_path}")
		return 1

	failures = []

	def fail(msg):
		failures.append(msg)

	with tempfile.TemporaryDirectory() as tmpdir:
		tmp = Path(tmpdir)
		cd_dir = tmp / "cd"
		out_dir = tmp / "out"
		extract_dir = tmp / "x"
		audio_dir = tmp / "audio"
		bad_dir = tmp / "bad"

		for d in [cd_dir, out_dir, extract_dir, audio_dir, bad_dir]:
			d.mkdir(parents=True, exist_ok=True)

		# Create test files
		ip_bin = os.urandom(4352)
		ip_bin_path = tmp / "IP.BIN"
		ip_bin_path.write_bytes(ip_bin)

		(cd_dir / "A.BIN").write_bytes(os.urandom(200000))
		(cd_dir / "DATA.DAT").write_bytes(os.urandom(2048))
		(cd_dir / "ONE.BIN").write_bytes(os.urandom(1))
		(cd_dir / "Z_LAST.BIN").write_bytes(os.urandom(6000))
		(cd_dir / "ABS.TXT").write_bytes(b"empty\n")
		(cd_dir / "BIB.TXT").write_bytes(b"empty\n")
		(cd_dir / "CPY.TXT").write_bytes(b"empty\n")
		(cd_dir / ".hidden").touch()

		env = os.environ.copy()
		env["SOURCE_DATE_EPOCH"] = "820497600"

		# Run satdisc iso: last arg is the base name, satdisc appends .iso
		iso_path = out_dir / "test.iso"
		res = subprocess.run(
			[satdisc_path, "iso", str(cd_dir), str(ip_bin_path), str(out_dir), "test"],
			preexec_fn=SATDISC_PREEXEC,
			env=env,
			capture_output=True,
			text=True
		)
		if res.returncode != 0:
			print(f"satdisc iso exited {res.returncode} (a negative code is the signal that killed it): {res.stdout} {res.stderr}")
			return 1

		if not iso_path.exists():
			print(f"no {iso_path} written")
			return 1

		image = iso_path.read_bytes()
		size = len(image)

		# Check size
		if size % 2048 != 0:
			fail(f"the image is {size} bytes, not a whole number of 2048-byte sectors")

		# Check system area
		if image[:4352] != ip_bin:
			fail("sectors 0-15 don't start with the IP.BIN")

		system_area_tail = image[4352:32768]
		if any(b != 0 for b in system_area_tail):
			fail("the system area after the IP.BIN is not zero")

		# PVD is in sector 16 (offset 32768)
		pvd_offset = 32768
		pvd = image[pvd_offset:pvd_offset + 2048]

		def pvd_read(offset, length):
			return pvd[offset:offset + length]

		def u32le(offset):
			return struct.unpack('<I', pvd[offset:offset + 4])[0]

		def u32be(offset):
			return struct.unpack('>I', pvd[offset:offset + 4])[0]

		# PVD checks
		if pvd_read(0, 1)[0] != 1:
			fail("PVD byte 0 (type) must be 1")

		if pvd_read(1, 5) != b"CD001":
			fail("PVD bytes 1-5 must be CD001")

		if pvd_read(8, 32) != b"SEGA SEGASATURN                 ":
			fail("PVD 8-39 system id must be 'SEGA SEGASATURN' padded with spaces to 32")

		expected_sectors = size // 2048
		if u32le(80) != expected_sectors:
			fail(f"PVD 80 volume space size (LE) is {u32le(80)}, the image has {expected_sectors} sectors")

		if u32be(84) != expected_sectors:
			fail(f"PVD 84 volume space size (BE) is {u32be(84)}, the image has {expected_sectors} sectors")

		if u32le(132) != 10:
			fail(f"PVD 132 path table size (LE) is {u32le(132)}, one root entry is 10 bytes")

		if u32be(136) != 10:
			fail(f"PVD 136 path table size (BE) is {u32be(136)}, must be 10")

		if pvd_read(156, 1)[0] != 34:
			fail("PVD 156: the root directory record must be 34 bytes long")

		root_len_le = u32le(166)
		root_len_be = u32be(170)
		if root_len_le != root_len_be:
			fail(f"root record data length: LE at PVD 166 ({root_len_le}) and BE at 170 ({root_len_be}) differ")
		elif root_len_le <= 0 or root_len_le % 2048 != 0:
			fail(f"root record data length at PVD 166 is {root_len_le}: it must be a positive multiple of 2048")

		root_ext_le = u32le(158)
		root_ext_be = u32be(162)
		if root_ext_le != root_ext_be:
			fail(f"root record extent: LE at PVD 158 ({root_ext_le}) and BE at 162 ({root_ext_be}) differ")

		if pvd_read(318, 22) != b"SEGA ENTERPRISES, LTD.":
			fail("PVD 318 publisher must be 'SEGA ENTERPRISES, LTD.'")

		if pvd_read(702, 7) != b"CPY.TXT":
			fail("PVD 702 copyright file id must be CPY.TXT")

		if pvd_read(739, 7) != b"ABS.TXT":
			fail("PVD 739 abstract file id must be ABS.TXT")

		if pvd_read(776, 7) != b"BIB.TXT":
			fail("PVD 776 bibliographic file id must be BIB.TXT")

		if pvd_read(813, 16) != b"1996010112000000":
			fail(f"PVD 813 creation date must be 1996010112000000 for SOURCE_DATE_EPOCH=820497600, it is '{pvd_read(813, 16).decode('ascii', errors='replace')}'")

		if pvd_read(881, 1)[0] != 1:
			fail("PVD 881 file structure version must be 1")

		# Sector 17 terminator
		term_offset = 17 * 2048
		term = image[term_offset:term_offset + 6]
		if term != b"\xff" + b"CD001":
			fail("sector 17 must be the terminator: 255 CD001")

		# xorriso check
		res = subprocess.run(
			["xorriso", "-indev", str(iso_path), "-find", "/", "-type", "f"],
			capture_output=True,
			text=True
		)
		if res.returncode != 0:
			fail(f"xorriso failed: {res.stderr}")
		else:
			files = []
			for line in res.stdout.splitlines():
				line = line.strip()
				if line.startswith("'") and line.endswith("'"):
					line = line[1:-1]
				files.append(line)
			files.sort()
			want = ["/A.BIN", "/ABS.TXT", "/BIB.TXT", "/CPY.TXT", "/DATA.DAT", "/ONE.BIN", "/Z_LAST.BIN"]
			if files != want:
				fail(f"xorriso reads these files: '{' '.join(files)}'; it must read: '{' '.join(want)}' (hidden files skipped)")

		# osirrox check
		res = subprocess.run(
			["osirrox", "-indev", str(iso_path), "-extract", "/", str(extract_dir)],
			capture_output=True,
			text=True
		)
		if res.returncode != 0:
			fail(f"osirrox failed: {res.stderr}")
		else:
			for f in ["A.BIN", "ABS.TXT", "BIB.TXT", "CPY.TXT", "DATA.DAT", "ONE.BIN", "Z_LAST.BIN"]:
				src = cd_dir / f
				dst = extract_dir / f
				if not dst.exists():
					fail(f"osirrox did not extract {f}")
				else:
					if src.read_bytes() != dst.read_bytes():
						fail(f"{f} extracted by osirrox differs from its source")

		# cue check
		cue_path = out_dir / "test.cue"
		res = subprocess.run(
			[satdisc_path, "cue", str(audio_dir), str(iso_path)],
			preexec_fn=SATDISC_PREEXEC,
			env=env,
			capture_output=True,
			text=True
		)
		if res.returncode != 0:
			fail(f"satdisc cue exited non-zero: {res.stdout} {res.stderr}")
		else:
			want_cue = b'FILE "test.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
			if not cue_path.exists():
				fail("test.cue was not written")
			else:
				got_cue = cue_path.read_bytes()
				if got_cue != want_cue:
					fail(f"test.cue is not make-cue's text: got [{got_cue!r}]")

		# bad name check
		(bad_dir / "TOOLONGNAME.BIN").touch()
		res = subprocess.run(
			[satdisc_path, "iso", str(bad_dir), str(ip_bin_path), str(out_dir), "bad"],
			preexec_fn=SATDISC_PREEXEC,
			env=env,
			capture_output=True,
			text=True
		)
		if res.returncode == 0:
			fail("a name that is not 8.3 must be an error (exit 1)")

	if failures:
		for f in failures:
			print(f)
		return 1

	print("ok: xorriso reads every file identical to its source; PVD, system area and cue as specified")
	return 0


if __name__ == "__main__":
	sys.exit(main())
