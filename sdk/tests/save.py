#!/usr/bin/env python3
"""
Name:         save.py
Description:  The save test (#35): builds sdk/tests/save and runs its disc on the native emulator with the console's
              backup memory and a 4 Mbit and a 32 Mbit backup cartridge: run 1 formats, writes, fills, verifies,
              reads and deletes through the save API; save_image.py reads the images the run left without the BIOS;
              one byte of B is flipped in them; run 2 lists, verifies and reads what run 1 left; C held deletes
              the test's own files and run 1 passes again. Then the controls:
              memories nobody formatted, an empty cartridge slot, and the name one character too long with
              libjanus's asserts and without them. Every run must also end with the program's own count of
              unexpected steps at 0 and "SAVE TEST DONE: ALL AS EXPECTED" on its screen, what a console shows.
Version:      0.1.1
Created:      29-11-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              29-11-2026
Author:       Sebastian Toyos

Why it is built this way (issue #35): what the program reports comes from the BIOS's own backup library, so it is
not its own reference. The reference is save_image.py, which reads the images after the community's description of
the format (SegaXtreme, "backup memory structure", 2010) and never calls the BIOS: names, comments, dates, sizes and
every byte of every file must be what save_test.h says was written. The program leaves its record in VDP2 VRAM
(save_test.h has the layout) and the emulator's --dump writes VDP2 VRAM; the expected values are worked out here from
save_test.h and the clock the program read, never taken from a previous run.

The emulator starts with the memories nobody formatted (--unformatted), so formatting them is the BIOS's own work,
done only because the pad says a player agreed: A pressed from SAVE_TEST_PAD_FROM_FRAME, after the BIOS has handed
over (a button held from power-on changes the BIOS's own boot, save_test.h). B pressed instead runs only the name one
character too long through save_write. X, with A or C, runs the whole test, which fills the memories: without it
the program writes only A and B, as on a console, whose memories hold the player's saves (docs/decisions.md says
what the whole test risks on a SAROO). The runs without X check that nothing else is written, that C deletes the
test's B and not another program's file of the same name (its comment changed in the image), and, with Y, that the
result is still on the screen's 28 rows after more lines than they hold. Z stops the
program after the format: what the BIOS's format leaves in each memory must be, byte for byte, what the emulator
gives already formatted (#340). With B: with libjanus's asserts (its default build) the assert's message must be on
the screen and nothing written; with LIBJANUS_DEBUG_RELEASE=0 save_write must return SAVE_BAD_NAME.

htmlsaturn has no --cart nor --backup (#150): with it no case runs.

    py sdk/tests/save.py <repository's build of the sdk> [--emulator native|htmlsaturn|PATH] [--config INI]
        [--bios us|eur|jp|PATH] [--bios-dir DIR] [--keep <folder>]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, as cart_intback.py takes
them; CMAKE in the environment overrides the cmake that configured it. The first draft of this script was the local
worker's, reworked after the first measurements.
"""

import argparse
import json
import re
import shutil
import sys
import tempfile
from pathlib import Path

import framecheck
import save_image
from cart_intback import build_disc
from chipcheck import dbgio_text
from smem_intback import read_cache

# Frames per run. SDK discs reach main() near frame 855 with the US BIOS; run 1 on the 32 Mbit cartridge writes
# about 4 MB through the BIOS's library, the longest of the runs.
FRAMES = 3180
FRAMES_32M = 7180

# save.h's save_status_t (save_test.h does not hold it): the library's statuses, then the API's own.
STATUS = {
	"OK": 0, "NOT_CONNECTED": 1, "UNFORMATTED": 2, "WRITE_PROTECTED": 3, "NO_SPACE": 4, "NOT_FOUND": 5,
	"EXISTS": 6, "NO_MATCH": 7, "BROKEN": 8,
	"NOT_STARTED": 16, "BAD_NAME": 17, "BAD_COMMENT": 18, "TOO_SMALL": 19, "NO_CLOCK": 20, "BAD_DEVICE": 21,
}

# save_device_t / bup_device_t.
INTERNAL = 0
CARTRIDGE = 1
SERIAL = 2
DEVICE_NAMES = {INTERNAL: "internal", CARTRIDGE: "cartridge"}
NONE = 0xFFFFFFFF  # bup_device_t's -1, as the record's 32 bits hold it

# The pad's first byte, active low: B is bit 0, A bit 2 (the native's --input, as the BIOS reads a digital pad).
PAD_A = 0xFF & ~0x04
PAD_B = 0xFF & ~0x01
PAD_C = 0xFF & ~0x02
# The second byte, active low too: X is bit 6, Y bit 5, Z bit 4.
PAD_X = 0xFF & ~0x40
PAD_Y = 0xFF & ~0x20
PAD_Z = 0xFF & ~0x10

# Every backup cartridge of the native's --cart.
CARTS = ("backup-4m", "backup-8m", "backup-16m", "backup-32m")

# What the screen shows of dbgio's page: 224 lines of 8 (28 rows) and 320 dots of 8 (40 columns).
VISIBLE_ROWS = 28
VISIBLE_COLUMNS = 40

# The comment a player's file has in the "other program's file" control: the same length as B's.
OTHER_COMMENT = "PLAYER"

# The emulator's memories nobody formatted (emu: Bus::blankBackup, Cartridge::blankBackup): the internal one all 0,
# the cartridge's odd bytes 0. A control run must leave them so.
BLANK_INTERNAL = 0x00
BLANK_CART_ODD = 0x00


def read_header(path):
	"""Every #define NAME value in save_test.h whose value is a decimal or 0x number, or a "string"."""
	result = {}
	for match in re.finditer(r"^#define\s+(\w+)\s+(\"[^\"]*\"|0x[0-9A-Fa-f]+|\d+)(?!\w)", Path(path).read_text(), re.M):
		value = match.group(2)
		result[match.group(1)] = value[1:-1] if value.startswith('"') else int(value, 0)
	return result


def test_byte(i, seed):
	# Mirrors SAVE_TEST_BYTE in save_test.h.
	return (i * 7 + (i >> 8) * 13 + (i >> 16) * 29 + seed) & 0xFF


def test_data(n, seed):
	return bytes(test_byte(i, seed) for i in range(n))


def tag(h, name):
	return h["SAVE_TEST_TAG_" + name]


def read_record(vram, h):
	"""The record's entries up to and with END: (entries, ended). An all-0 entry ends a record cut short."""
	entries = []
	for k in range(h["SAVE_TEST_RECORD_MAX"]):
		raw = vram[h["SAVE_TEST_RECORD_OFFSET"] + 16 * k:h["SAVE_TEST_RECORD_OFFSET"] + 16 * k + 16]
		if len(raw) < 16 or raw == bytes(16):
			break
		e = {"tag": int.from_bytes(raw[0:2], "big"), "device": raw[2], "status": raw[3], "raw": raw[4:16]}
		e["a"], e["b"], e["c"] = (int.from_bytes(raw[i:i + 4], "big") for i in (4, 8, 12))
		entries.append(e)
		if e["tag"] == tag(h, "END"):
			return entries, True
	return entries, False


def data_image_index(file, index, block_size):
	"""Where data byte `index` of a file save_image.py read sits in the image (save_image.py's stream: the fixed
	fields to 0x1E, the list of the other blocks and its 0, then the data; each block's first 4 bytes are its
	header; only the odd bytes of the image carry the memory)."""
	s = 0x1E + 2 * len(file["blocks"]) + index
	per = block_size - 4
	return 2 * (file["blocks"][s // per] * block_size + 4 + s % per) + 1


def text(raw):
	return raw.split(b"\0")[0].decode("latin-1")


def lists(devs, h):
	"""Each LIST entry of one device, with the files that follow it: [(position, entry, [file...])]."""
	out = []
	for i, e in enumerate(devs):
		if e["tag"] != tag(h, "LIST"):
			continue
		files = []
		j = i + 1
		while j + 2 < len(devs) and devs[j]["tag"] == tag(h, "ENTRY"):
			e2, e3 = devs[j + 1], devs[j + 2]
			files.append({"name": text(devs[j]["raw"]), "comment": text(e2["raw"][:11]), "language": e2["c"] & 0xFF,
				"date": e3["a"], "size": e3["b"], "blocks": e3["c"]})
			j += 3
		out.append((i, e, files))
	return out


def first(devs, h, name, a=None):
	for e in devs:
		if e["tag"] == tag(h, name) and (a is None or e["a"] == a):
			return e
	return None


def clock_minutes(entries, h):
	"""The program's clock read (BCD), as the community's minutes since 1980-01-01 00:00."""
	c = next((e for e in entries if e["tag"] == tag(h, "CLOCK")), None)
	if c is None:
		return None
	bcd = lambda v: (v >> 4) * 10 + (v & 0xF)
	b = c["b"]
	return save_image.minutes_1980(bcd(c["a"] >> 8) * 100 + bcd(c["a"] & 0xFF), bcd(b >> 24), bcd((b >> 16) & 0xFF),
		bcd((b >> 8) & 0xFF), bcd(b & 0xFF))


def ranges(values):
	out = []
	for v in sorted(values):
		if out and out[-1][1] == v - 1:
			out[-1][1] = v
		else:
			out.append([v, v])
	return ", ".join(f"0x{a:02X}" if a == b else f"0x{a:02X}-0x{b:02X}" for a, b in out) or "none"


def files_expected(h, n, pads):
	"""What run 1 leaves on a device: B, the pad files and the fill file, by name -> (comment, size, seed)."""
	want = {h["SAVE_TEST_B_NAME"]: (h["SAVE_TEST_B_COMMENT"], h["SAVE_TEST_B_BYTES"], h["SAVE_TEST_B_SEED"]),
		h["SAVE_TEST_FILL_NAME"]: (h["SAVE_TEST_FILL_COMMENT"], n, h["SAVE_TEST_FILL_SEED"])}
	for k in pads:
		want[h["SAVE_TEST_PAD_NAME"] + f"{k:02d}"] = (h["SAVE_TEST_PAD_COMMENT"], h["SAVE_TEST_PAD_BYTES"],
			h["SAVE_TEST_PAD_SEED"] + k)
	return want


def check_devices_table(case, entries, h, cart_connected):
	"""bup_init's table, as the program recorded it (bup_devices_t: three {32-bit device, 16-bit count, 2 bytes
	bup_init leaves}): the internal memory is device 0 with one partition, the cartridge 1 with one or none, the
	serial port none."""
	fails = []
	raw = b"".join(e["raw"] for e in entries if e["tag"] == tag(h, "RAW") and e["device"] == h["SAVE_TEST_RAW_DEVICES"])
	if len(raw) < 24:
		return [f"FAIL: {case}: bup_init's table not in the record"]
	got = [(int.from_bytes(raw[8 * i:8 * i + 4], "big"), int.from_bytes(raw[8 * i + 4:8 * i + 6], "big")) for i in range(3)]
	# The partition count of a device that is not there is not compared: the BIOS gives the empty slot 1 and the
	# serial port 0 (bup.c has the measurement).
	want = [(INTERNAL, 1), (CARTRIDGE, 1) if cart_connected else (NONE, None), (NONE, None)]
	got = [(dev, None if dev == NONE else count) for dev, count in got]
	if got != want:
		fails.append(f"FAIL: {case}: bup_init's table (device, partitions) {got}, not {want}")
	return fails


def check_run1(case, entries, h, dev, fresh=True):
	"""Run 1's record for one device: (fails, n, block bytes, pads, last listing). fresh: the memory started as
	nobody formatted it, and A was pressed."""
	name = DEVICE_NAMES[dev]
	fails = []
	bad = lambda what: fails.append(f"FAIL: {case}: {name}: {what}")
	devs = [e for e in entries if e["device"] == dev]
	minutes = clock_minutes(entries, h)

	d = first(devs, h, "DEVICE")
	if not d or d["a"] != 1:
		bad("not connected")
		return fails, 0, 0, [], []
	spaces = [e for e in devs if e["tag"] == tag(h, "SPACE")]
	if fresh:
		if not spaces or spaces[0]["status"] != STATUS["UNFORMATTED"]:
			bad("the memory did not start unformatted")
		u, f = first(devs, h, "UNFORMAT"), first(devs, h, "FORMAT")
		if not u or u["status"] != STATUS["UNFORMATTED"]:
			bad("a write before the format was not refused as unformatted")
		if not f or f["status"] != STATUS["OK"]:
			bad("the format with A pressed did not pass")
	ok = next((e for e in spaces if e["status"] == STATUS["OK"]), None)
	if not ok or ok["c"] < 1:
		bad("no free space")
		return fails, 0, 0, [], []
	block = ok["b"]
	r = first(devs, h, "RUN")
	if not r or r["a"] != 1:
		bad("not run 1")
	for a, st in ((1, "BAD_NAME"), (0, "OK")):
		e = first(devs, h, "NAME", a)
		if not e or e["status"] != STATUS[st]:
			bad(f"save_name_check of the {'name one character too long' if a else 'longest name'} not {st}")
	for fid, size in ((h["SAVE_TEST_FILE_A"], h["SAVE_TEST_A_BYTES"]), (h["SAVE_TEST_FILE_B"], h["SAVE_TEST_B_BYTES"])):
		w = first(devs, h, "WRITE", fid)
		if not w or w["status"] != STATUS["OK"] or w["b"] != size:
			bad(f"write of file {fid} not OK with {size} bytes")

	ls = lists(devs, h)
	want_ab = {h["SAVE_TEST_A_NAME"]: (h["SAVE_TEST_A_COMMENT"], h["SAVE_TEST_A_BYTES"]),
		h["SAVE_TEST_B_NAME"]: (h["SAVE_TEST_B_COMMENT"], h["SAVE_TEST_B_BYTES"])}
	listed = ls[1] if len(ls) > 1 else (0, None, [])
	got_ab = {x["name"]: (x["comment"], x["size"]) for x in listed[2]}
	if not listed[1] or listed[1]["status"] != STATUS["OK"] or got_ab != want_ab:
		bad(f"the listing after A and B: {got_ab}, not {want_ab}")
	for x in listed[2]:
		if x["language"] != h["SAVE_TEST_LANGUAGE"] or x["date"] != minutes:
			bad(f"{x['name']} listed with language {x['language']} and date {x['date']}, not "
				f"{h['SAVE_TEST_LANGUAGE']} and {minutes} (the clock the program read)")

	pads = []
	for e in devs:
		if e["tag"] == tag(h, "WRITE") and e["a"] == h["SAVE_TEST_FILE_PAD"]:
			if e["status"] != STATUS["OK"]:
				bad(f"pad file {e['c']} not written")
			else:
				pads.append(e["c"])
	fits = first(devs, h, "FITS")
	if not fits or fits["status"] != STATUS["OK"]:
		bad("the fill file does not fit the program's buffer")
		return fails, 0, block, pads, ls[-1][2] if ls else []
	n = fits["a"]
	if fits["b"] < 1 or fits["c"] != 0:
		bad(f"the library's status says {n} bytes fit {fits['b']} times and {n + 1} fit {fits['c']}, not >= 1 and 0")

	over = first(devs, h, "WRITE", h["SAVE_TEST_FILE_OVER"])
	if not over or over["status"] != STATUS["NO_SPACE"] or over["b"] != n + block:
		bad(f"one block more than the free space ({n + block} bytes) was not refused as no space")
	else:
		i = devs.index(over)
		before = [l for l in ls if l[0] < i][-1][2]
		after = next((l for l in ls if l[0] > i), (0, None, None))[2]
		if before != after:
			bad("the listing changed after the write refused as no space")
	for tg in ("WRITE", "VERIFY", "DELETE"):
		e = first(devs, h, tg, h["SAVE_TEST_FILE_LESS"])
		if not e or e["status"] != STATUS["OK"]:
			bad(f"one block less than the free space: {tg.lower()} not OK")
	fw = first(devs, h, "WRITE", h["SAVE_TEST_FILE_FILL"])
	if not fw or fw["status"] != STATUS["OK"] or fw["b"] != n:
		bad(f"the fill file of {n} bytes not written")
	else:
		sp = next((e for e in devs[devs.index(fw):] if e["tag"] == tag(h, "SPACE")), None)
		if not sp or sp["c"] != 0:
			bad("free blocks after the fill file not 0")
	sizes = {h["SAVE_TEST_FILE_A"]: h["SAVE_TEST_A_BYTES"], h["SAVE_TEST_FILE_B"]: h["SAVE_TEST_B_BYTES"],
		h["SAVE_TEST_FILE_FILL"]: n}
	for fid, size in sizes.items():
		v, r = first(devs, h, "VERIFY", fid), first(devs, h, "READ", fid)
		if not v or v["status"] != STATUS["OK"]:
			bad(f"verify of file {fid} not OK")
		if not r or r["status"] != STATUS["OK"] or r["b"] != size or r["c"] != 0:
			bad(f"read of file {fid} not {size} bytes with none different")
	dl = first(devs, h, "DELETE", h["SAVE_TEST_FILE_A"])
	if not dl or dl["status"] != STATUS["OK"]:
		bad("delete of A not OK")
	last = ls[-1][2] if ls else []
	want_last = files_expected(h, n, pads)
	got_last = {x["name"]: (x["comment"], x["size"]) for x in last}
	if got_last != {k: v[:2] for k, v in want_last.items()}:
		bad(f"the last listing {got_last}, not {dict((k, v[:2]) for k, v in want_last.items())}")
	return fails, n, block, pads, last


def check_reference(case, image, block, h, n, pads, last, minutes, dev):
	"""save_image.py's reading of the image against what was written and what the last listing said."""
	name = DEVICE_NAMES[dev]
	fails = []
	r = save_image.read_image(image, block)
	if not r["formatted"]:
		return [f"FAIL: {case}: {name} image: not formatted"], r
	if dev == INTERNAL and block != save_image.INTERNAL_BLOCK:
		fails.append(f"FAIL: {case}: internal: the library's block is {block} bytes, the community's description "
			f"{save_image.INTERNAL_BLOCK}")
	if r["signature_bytes"] != block:
		fails.append(f"FAIL: {case}: {name} image: the format signature fills {r['signature_bytes']} bytes, the "
			f"library's block is {block}")
	got = {f["name"]: f for f in r["files"]}
	want = files_expected(h, n, pads)
	if set(got) != set(want):
		fails.append(f"FAIL: {case}: {name} image: files {sorted(got)}, not {sorted(want)}")
	listed = {x["name"]: x for x in last}
	for fname, (comment, size, seed) in want.items():
		f = got.get(fname)
		if not f:
			continue
		if f["error"]:
			fails.append(f"FAIL: {case}: {name} image: {fname}: {f['error']}")
			continue
		for what, have, should in (("comment", f["comment"], comment), ("language", f["language"], h["SAVE_TEST_LANGUAGE"]),
				("size", f["size"], size), ("date", f["date"], minutes)):
			if have != should:
				fails.append(f"FAIL: {case}: {name} image: {fname}: {what} {have!r}, not {should!r}")
		if f["data"] != test_data(size, seed):
			fails.append(f"FAIL: {case}: {name} image: {fname}: the data is not what was written")
		x = listed.get(fname)
		if x and (x["date"] != f["date"] or x["size"] != f["size"] or x["blocks"] != len(f["blocks"])):
			fails.append(f"FAIL: {case}: {name} image: {fname}: date, size or blocks differ from the BIOS's listing "
				f"({f['date']}, {f['size']}, {len(f['blocks'])} vs {x['date']}, {x['size']}, {x['blocks']})")
	return fails, r


def check_run2(case, entries, h, dev, n):
	name = DEVICE_NAMES[dev]
	fails = []
	bad = lambda what: fails.append(f"FAIL: {case}: {name}: {what}")
	devs = [e for e in entries if e["device"] == dev]
	r = first(devs, h, "RUN")
	if not r or r["a"] != 2:
		bad("not run 2 (B not found where run 1 left it)")
		return fails
	vb, vf = first(devs, h, "VERIFY", h["SAVE_TEST_FILE_B"]), first(devs, h, "VERIFY", h["SAVE_TEST_FILE_FILL"])
	if not vb or vb["status"] != STATUS["NO_MATCH"]:
		bad("verify of B with a byte flipped not NO_MATCH")
	if not vf or vf["status"] != STATUS["OK"]:
		bad("verify of the fill file not OK")
	rb, rf = first(devs, h, "READ", h["SAVE_TEST_FILE_B"]), first(devs, h, "READ", h["SAVE_TEST_FILE_FILL"])
	if not rb or rb["status"] != STATUS["OK"] or rb["b"] != h["SAVE_TEST_B_BYTES"] or rb["c"] != 1:
		bad("read of B not one byte different")
	idx = h["SAVE_TEST_FLIP_INDEX"]
	want = test_byte(idx, h["SAVE_TEST_B_SEED"]) ^ h["SAVE_TEST_FLIP_MASK"]
	fd = first(devs, h, "FIRSTDIFF", h["SAVE_TEST_FILE_B"])
	if not fd or fd["b"] != idx or fd["c"] != want:
		bad(f"B's different byte not {idx} with 0x{want:02X}")
	if not rf or rf["status"] != STATUS["OK"] or rf["b"] != n or rf["c"] != 0:
		bad(f"read of the fill file not {n} bytes with none different")
	return fails


def program_says(case, entries, h, vram):
	"""What the program itself counted and put on the screen for the console: no step other than it expected, and
	the run's last line."""
	fails = []
	end = first(entries, h, "END")
	if end and end["b"] != 0:
		fails.append(f"FAIL: {case}: the program counted {end['b']} steps that did not give what it expected")
	shown = [l[:VISIBLE_COLUMNS].rstrip() for l in dbgio_text(vram)[:VISIBLE_ROWS]]
	if "SAVE TEST DONE: ALL AS EXPECTED" not in shown:
		fails.append(f"FAIL: {case}: SAVE TEST DONE: ALL AS EXPECTED is not a line the screen shows: "
			f"{[l for l in shown if l]!r}")
	return fails


def check_light(case, entries, h, dev):
	"""A run 1 without X: A and B written, verified and read, A deleted, and nothing else touched."""
	fails = []
	bad = lambda what: fails.append(f"FAIL: {case}: {DEVICE_NAMES[dev]}: {what}")
	devs = [e for e in entries if e["device"] == dev]
	r = first(devs, h, "RUN")
	if not r or r["a"] != 1:
		bad("not run 1")
	for name in ("SWEEP", "FITS", "SIZED", "FORMAT", "UNFORMAT"):
		if first(devs, h, name):
			bad(f"a run without X has a {name} step")
	files = {h["SAVE_TEST_FILE_A"], h["SAVE_TEST_FILE_B"]}
	for name in ("WRITE", "VERIFY", "READ"):
		got = [(e["a"], e["status"]) for e in devs if e["tag"] == tag(h, name)]
		if sorted(got) != sorted((f, STATUS["OK"]) for f in files):
			bad(f"{name} steps (file, status) {got}, not A and B, OK")
	deleted = [(e["a"], e["status"]) for e in devs if e["tag"] == tag(h, "DELETE")]
	if deleted != [(h["SAVE_TEST_FILE_A"], STATUS["OK"])]:
		bad(f"DELETE steps {deleted}, not A alone, OK")
	return fails


def check_same_format(case, name, bios, emulator):
	"""The image the BIOS's format left against the one the emulator gives already formatted, byte for byte (#340)."""
	if len(bios) != len(emulator):
		return [f"FAIL: {case}: {name}: {len(bios)} bytes formatted by the BIOS, {len(emulator)} by the emulator"]
	differ = [i for i in range(len(bios)) if bios[i] != emulator[i]]
	if not differ:
		return []
	i = differ[0]
	return [f"FAIL: {case}: {name}: {len(differ)} bytes of the emulator's format ({sum(1 for d in differ if d & 1)} at "
		f"odd addresses) differ from the BIOS's, from 0x{i:X} (0x{bios[i]:02X} by the BIOS, 0x{emulator[i]:02X}) to "
		f"0x{differ[-1]:X}; signature {save_image.read_image(bios)['signature_bytes']} bytes by the BIOS, "
		f"{save_image.read_image(emulator)['signature_bytes']} by the emulator"]


def only_b(case, path, block, h, dev, comment):
	"""The image holds B alone, with that comment and the bytes written: (fails, its reading). block: the library's
	own, not one read from the signature."""
	r = save_image.read_image(path.read_bytes(), block)
	got = [(f["name"], f["comment"], f["error"], f["data"] == test_data(h["SAVE_TEST_B_BYTES"], h["SAVE_TEST_B_SEED"]))
		for f in r["files"]]
	want = [(h["SAVE_TEST_B_NAME"], comment, None, True)]
	if got != want:
		return [f"FAIL: {case}: {DEVICE_NAMES[dev]} image: (name, comment, error, data as written) {got}, not {want}"], r
	return [], r


def fresh(*images):
	"""A run that must start from memories nobody used: an image a kept folder still has is removed first."""
	for image in images:
		image.unlink(missing_ok=True)


def run_case(run, cue, out, frames, extra):
	"""Runs one case: (FAIL text or None, record entries, ended, vdp2 vram)."""
	out.mkdir(parents=True, exist_ok=True)
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, out / "frame.png", None, out / "dump",
		extra_args=[str(a) for a in extra])
	if code not in (0, 1):
		return f"FAIL: {out.name}: {run.kind} on {cue.name}, {frames} frames (exit {code})\n" + "\n".join(lines) + \
			f"\n{stderr[-2000:]}", [], False, b""
	vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
	entries, ended = read_record(vram, h_global)
	return None, entries, ended, vram


h_global = None


def main():
	global h_global
	parser = argparse.ArgumentParser(description="The save test (#35)")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"save: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print(f"{run.kind}: --cart and --backup are the native emulator's (#150); no case runs")
		return 0

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	project = Path(entries["CMAKE_HOME_DIRECTORY"]) / "tests" / "save"
	h = h_global = read_header(project / "save_test.h")

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-save-"))
	base.mkdir(parents=True, exist_ok=True)
	fails = []
	passed = []
	try:
		for build, extra in (("build", ()), ("build-noassert", ("-DLIBJANUS_DEBUG_RELEASE=0",))):
			failure = build_disc(entries, project, base / build, extra)
			if failure:
				print(failure)
				return 1
		cue = base / "build" / "save_test.cue"
		cue_noassert = base / "build-noassert" / "save_test.cue"

		def pad(name, value, second=0xFF):
			path = base / f"pad-{name}.json"
			path.write_text(json.dumps([{"frame": h["SAVE_TEST_PAD_FROM_FRAME"], "set": {"peripheral1": "pad",
				"pad1a": value, "pad1b": second}}]))
			return path

		pad_a, pad_b, pad_c = pad("ax", PAD_A, PAD_X), pad("b", PAD_B), pad("cx", PAD_C, PAD_X)
		pad_c_alone, pad_y = pad("c", PAD_C), pad("y", 0xFF, PAD_Y)
		pad_az, pad_z = pad("az", PAD_A, PAD_Z), pad("z", 0xFF, PAD_Z)
		sweep_line = prefix_line = None

		for cart, frames in (("backup-4m", FRAMES), ("backup-32m", FRAMES_32M)):
			internal, cartridge = base / f"internal-{cart}.bin", base / f"cart-{cart}.bin"
			memories = ["--cart", cart, "--backup", internal, "--cart-backup", cartridge]
			fresh(internal, cartridge)
			case = f"run1-{cart}"
			failure, rec, ended, vram = run_case(run, cue, base / case, frames, memories + ["--unformatted", "--input", pad_a])
			if failure or not ended:
				fails.append(failure or f"FAIL: {case}: the record has no END: the program never got there")
				continue
			case_fails = check_devices_table(case, rec, h, True) + program_says(case, rec, h, vram)
			minutes = clock_minutes(rec, h)
			start = first(rec, h, "START")
			if not start or start["a"] != 1:
				case_fails.append(f"FAIL: {case}: the program did not see A pressed")
			result = {}
			for dev in (INTERNAL, CARTRIDGE):
				f, n, block, pads, last = check_run1(case, rec, h, dev)
				case_fails += f
				result[dev] = (n, block, pads, last)
			sw = [e for e in rec if e["tag"] == tag(h, "SWEEP")]
			name_ok = [e["a"] for e in sw if e["b"] == STATUS["OK"] and e["c"] & 1 and e["status"] == STATUS["OK"]]
			comment_ok = [e["a"] for e in sw if e["b"] == STATUS["OK"] and e["c"] & 2]
			sweep_line = f"the BIOS's library took and gave back in a name: {ranges(name_ok)}; in a comment: {ranges(comment_ok)}"
			if len(sw) != h["SAVE_TEST_SWEEP_LAST"] - h["SAVE_TEST_SWEEP_FIRST"] + 1:
				case_fails.append(f"FAIL: {case}: the sweep has {len(sw)} entries")
			px = [(e["device"], e["a"]) for e in rec if e["tag"] == tag(h, "PREFIX")]
			prefix_line = f"bup_dir for {h['SAVE_TEST_PREFIX']!r} with A and B written counts (device, matched): {px}"
			fails += case_fails
			if case_fails:
				continue
			passed.append(case)

			# The reference, then the flip for run 2.
			case = f"reference-{cart}"
			ref_fails = []
			images = {INTERNAL: internal, CARTRIDGE: cartridge}
			readings = {}
			for dev, path in images.items():
				n, block, pads, last = result[dev]
				shutil.copy(path, path.with_name(path.stem + "-run1.bin"))
				f, readings[dev] = check_reference(case, path.read_bytes(), block, h, n, pads, last, minutes, dev)
				ref_fails += f
			fails += ref_fails
			if ref_fails:
				continue
			passed.append(case)
			for dev, path in images.items():
				b = next(f for f in readings[dev]["files"] if f["name"] == h["SAVE_TEST_B_NAME"])
				data = bytearray(path.read_bytes())
				data[data_image_index(b, h["SAVE_TEST_FLIP_INDEX"], result[dev][1])] ^= h["SAVE_TEST_FLIP_MASK"]
				path.write_bytes(data)

			case = f"run2-{cart}"
			failure, rec, ended, vram = run_case(run, cue, base / case, FRAMES, memories)
			if failure or not ended:
				fails.append(failure or f"FAIL: {case}: the record has no END: the program never got there")
				continue
			case_fails = program_says(case, rec, h, vram)
			for dev in (INTERNAL, CARTRIDGE):
				case_fails += check_run2(case, rec, h, dev, result[dev][0])
			fails += case_fails
			if case_fails:
				continue
			passed.append(case)

			# C held on what run 2 left: the test's own files are deleted by name, and run 1 passes again.
			case = f"clean-{cart}"
			failure, rec, ended, vram = run_case(run, cue, base / case, frames, memories + ["--input", pad_c])
			if failure or not ended:
				fails.append(failure or f"FAIL: {case}: the record has no END: the program never got there")
				continue
			case_fails = program_says(case, rec, h, vram)
			for dev in (INTERNAL, CARTRIDGE):
				devs = [e for e in rec if e["device"] == dev]
				c = first(devs, h, "CLEAN")
				want = len(files_expected(h, *result[dev][:1], result[dev][2]))
				if not c or c["a"] != want:
					case_fails.append(f"FAIL: {case}: {DEVICE_NAMES[dev]}: {c['a'] if c else 'no'} of the test's files "
						f"deleted, not {want}")
				case_fails += check_run1(case, rec, h, dev, fresh=False)[0]
			fails += case_fails
			if not case_fails:
				passed.append(case)

		# Memories nobody formatted and no A: reported unformatted, not formatted, nothing written.
		case = "unformatted"
		internal, cartridge = base / "internal-unf.bin", base / "cart-unf.bin"
		fresh(internal, cartridge)
		failure, rec, ended, vram = run_case(run, cue, base / case, FRAMES, ["--cart", "backup-4m", "--backup", internal,
			"--cart-backup", cartridge, "--unformatted"])
		case_fails = [failure] if failure else program_says(case, rec, h, vram) if ended else 			[f"FAIL: {case}: the record has no END"]
		for dev in (INTERNAL, CARTRIDGE) if not case_fails else ():
			devs = [e for e in rec if e["device"] == dev]
			sp, u = first(devs, h, "SPACE"), first(devs, h, "UNFORMAT")
			if not sp or sp["status"] != STATUS["UNFORMATTED"] or not u or u["status"] != STATUS["UNFORMATTED"]:
				case_fails.append(f"FAIL: {case}: {DEVICE_NAMES[dev]}: not reported unformatted")
			if first(devs, h, "FORMAT") or first(devs, h, "WRITE"):
				case_fails.append(f"FAIL: {case}: {DEVICE_NAMES[dev]}: formatted or written without A")
		if not case_fails:
			mem_i, mem_c = internal.read_bytes(), cartridge.read_bytes()
			if any(b != BLANK_INTERNAL for b in mem_i):
				case_fails.append(f"FAIL: {case}: internal: the image is not as nobody formatted it")
			if any(b != BLANK_CART_ODD for b in mem_c[1::2]):
				case_fails.append(f"FAIL: {case}: cartridge: the image is not as nobody formatted it")
		fails += case_fails
		if not case_fails:
			passed.append(case)

		# The memories the emulator gives already formatted are the ones the BIOS's own format leaves (#340): Z stops
		# the program after the format, so the images hold nothing else.
		for cart in CARTS:
			case = f"format-{cart}"
			case_fails, got = [], {}
			for who, extra in (("bios", ["--unformatted", "--input", pad_az]), ("emulator", ["--input", pad_z])):
				paths = [base / f"{memory}-{case}-{who}.bin" for memory in ("internal", "cart")]
				fresh(*paths)
				failure, rec, ended, vram = run_case(run, cue, base / f"{case}-{who}", FRAMES,
					["--cart", cart, "--backup", paths[0], "--cart-backup", paths[1]] + extra)
				case_fails += [failure] if failure else program_says(f"{case}, {who}", rec, h, vram) if ended else \
					[f"FAIL: {case}, {who}: the record has no END"]
				if case_fails:
					break
				for dev in (INTERNAL, CARTRIDGE):
					devs = [e for e in rec if e["device"] == dev]
					f = first(devs, h, "FORMAT")
					if (who == "bios") != bool(f and f["status"] == STATUS["OK"]):
						case_fails.append(f"FAIL: {case}, {who}: {DEVICE_NAMES[dev]}: "
							f"{'not formatted' if who == 'bios' else 'formatted by the BIOS too'}")
					if first(devs, h, "WRITE"):
						case_fails.append(f"FAIL: {case}, {who}: {DEVICE_NAMES[dev]}: a file was written")
				got[who] = [path.read_bytes() for path in paths]
			if not case_fails:
				for dev in (INTERNAL, CARTRIDGE):
					case_fails += check_same_format(case, DEVICE_NAMES[dev], got["bios"][dev], got["emulator"][dev])
			fails += case_fails
			if not case_fails:
				passed.append(case)

		# Without X, on memories already formatted (the emulator's default), as on a console; with Y the same run has
		# more lines than the screen shows.
		images = {INTERNAL: base / "internal-light.bin", CARTRIDGE: base / "cart-light.bin"}
		light = ["--cart", "backup-4m", "--backup", images[INTERNAL], "--cart-backup", images[CARTRIDGE]]
		readings, blocks = {}, {}
		for case, buttons in (("screen-full", ["--input", pad_y]), ("light", [])):
			fresh(*images.values())
			failure, rec, ended, vram = run_case(run, cue, base / case, FRAMES, light + buttons)
			case_fails = [failure] if failure else program_says(case, rec, h, vram) if ended else \
				[f"FAIL: {case}: the record has no END"]
			if not case_fails:
				if buttons and not any("MORE" in l for l in dbgio_text(vram)[:VISIBLE_ROWS]):
					case_fails.append(f"FAIL: {case}: the log did not go past its last row: the control did nothing")
				for dev, path in images.items():
					case_fails += check_light(case, rec, h, dev)
					sp = first([e for e in rec if e["device"] == dev], h, "SPACE")
					blocks[dev] = sp["b"] if sp else 0
					f, readings[dev] = only_b(case, path, blocks[dev], h, dev, h["SAVE_TEST_B_COMMENT"])
					case_fails += f
			fails += case_fails
			if not case_fails:
				passed.append(case)

		# C without X on what that run left: first with B's comment another program's, which must stay as it is, then
		# on the test's own B, which must go.
		if "light" in passed:
			own = {dev: path.read_bytes() for dev, path in images.items()}
			comment = OTHER_COMMENT.encode()
			for case, other in (("other-program", True), ("clean-own", False)):
				case_fails = []
				for dev, path in images.items():
					data = bytearray(own[dev])
					if other:
						b, size = readings[dev]["files"][0], blocks[dev]
						for i, c in enumerate(comment):
							data[2 * (b["blocks"][0] * size + 4 + 0x0C + i) + 1] = c
					path.write_bytes(data)
					if other:
						case_fails += only_b(case, path, blocks[dev], h, dev, OTHER_COMMENT)[0]
				failure, rec, ended, vram = run_case(run, cue, base / case, FRAMES, light + ["--input", pad_c_alone])
				case_fails += [failure] if failure else program_says(case, rec, h, vram) if ended else \
					[f"FAIL: {case}: the record has no END"]
				for dev, path in images.items() if not case_fails else ():
					devs = [e for e in rec if e["device"] == dev]
					c = first(devs, h, "CLEAN")
					if not c or c["a"] != (0 if other else 1):
						case_fails.append(f"FAIL: {case}: {DEVICE_NAMES[dev]}: {c['a'] if c else 'no'} files deleted, not "
							f"{0 if other else 1}")
					if other:
						if first(devs, h, "WRITE") or first(devs, h, "DELETE"):
							case_fails.append(f"FAIL: {case}: {DEVICE_NAMES[dev]}: something was written or deleted")
						case_fails += only_b(case, path, blocks[dev], h, dev, OTHER_COMMENT)[0]
					else:
						case_fails += check_light(case, rec, h, dev)
						case_fails += only_b(case, path, blocks[dev], h, dev, h["SAVE_TEST_B_COMMENT"])[0]
				fails += case_fails
				if not case_fails:
					passed.append(case)

		# An empty slot: the library's table gives the cartridge none.
		case = "empty-slot"
		fresh(base / "internal-empty.bin")
		failure, rec, ended, vram = run_case(run, cue, base / case, FRAMES, ["--cart", "none", "--backup",
			base / "internal-empty.bin"])
		case_fails = [failure] if failure else program_says(case, rec, h, vram) if ended else 			[f"FAIL: {case}: the record has no END"]
		if not case_fails:
			case_fails += check_devices_table(case, rec, h, False)
			d = first([e for e in rec if e["device"] == CARTRIDGE], h, "DEVICE")
			if not d or d["a"] != 0:
				case_fails.append(f"FAIL: {case}: the empty slot reported connected")
		fails += case_fails
		if not case_fails:
			passed.append(case)

		# The name one character too long through save_write, with libjanus's asserts and without them.
		for case, disc in (("long-name-assert", cue), ("long-name-noassert", cue_noassert)):
			image = base / f"internal-{case}.bin"
			fresh(image)
			failure, rec, ended, vram = run_case(run, disc, base / case, FRAMES, ["--backup", image, "--input", pad_b])
			case_fails = [failure] if failure else []
			if not failure:
				w = first(rec, h, "WRITE", h["SAVE_TEST_FILE_LONG"])
				if case == "long-name-assert":
					# dbgio wraps the message at the line's end, so the lines are joined and spaces left out.
					screen = "".join(dbgio_text(vram)).replace(" ", "")
					if "save_write:thenameisrefusedbysave_name_check" not in screen:
						case_fails.append(f"FAIL: {case}: the assert's message is not on the screen: {screen.strip()!r}")
				elif not ended or not w or w["status"] != STATUS["BAD_NAME"]:
					case_fails.append(f"FAIL: {case}: save_write of the name one character too long not SAVE_BAD_NAME")
				else:
					case_fails += program_says(case, rec, h, vram)
				r = save_image.read_image(image.read_bytes())
				if any(f["name"].startswith(h["SAVE_TEST_A_NAME"]) for f in r["files"]):
					case_fails.append(f"FAIL: {case}: something was written under the name")
			fails += case_fails
			if not case_fails:
				passed.append(case)

		for line in (sweep_line, prefix_line):
			if line:
				print(line)
		for case in passed:
			print(f"{case}: passed")
		for f in fails:
			print(f)
		if fails:
			return 1
		print("save: formats only when asked, fills the memories only when asked, writes, fills to the last block, verifies, reads and deletes on the "
			"console's memory and on 4 and 32 Mbit cartridges, as save_image.py reads the images (#35)")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
