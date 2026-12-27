#!/usr/bin/env python3
"""
Name:         sound_ca.py
Description:  Builds sdk/tests/sound_ca, the CA probe (#403), runs its two discs in the native emulator and reads
              what the 68000 read: how many reads of CA, right after a slot that played is keyed on again, still give
              the last play's value, beside a slot that never played. --build-only leaves the disc for the console.
Version:      0.3.1
Created:      05-12-2026
Modified:     26-12-2026 (0.3.1: the native's first read after MSLC changes is the old slot's,
              cheviman/saturn-chevoz#332), 23-12-2026 (0.3.0: CA after a write to MSLC, #990),
              16-12-2026 (0.2.2: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.1: the tree's Janus, buildtree.janus_args, #622), 08-12-2026 (0.2.0)
Author:       Sebastian Toyos

Why it is built this way (issue #403): the sound driver finds where a slot reads by its CA (ST-077-R2 p. 88-89), and
after a key on it waits for CA to give 0 before it believes it (driver.c's ca_is_new()), because neither page says
when, after KYONEX (p. 35), CA gives the new play's. The native's key on puts CA at 0 at once, so only the console
can answer; this disc asks it. Its 68000 program (probe.c) plays a slot until CA is 2, keys it off and on again (once
after the release is over, once at once, as the driver's two ways), and reads the word at $408 as fast as its loop
goes for 6,144 samples, keeping every change of CA and the read it came at; a slot that never played is keyed on and
read the same way first. It also keeps the read its first tick came at, so its reads over its 23 ticks give a read's time.

What the check holds the native to is the manual and the probe's own frame, not the native's answer: the 68000 ran to
the end; each replayed slot was at CA 2 before its key off; the slot that never played gives 0 from its first read
(a play starts at SA, p. 89); and every slot's CA goes from 0 to 1 within a tick of 4096 samples after its key on
(p. 89, the unit), which says the probe reads CA's bits and counts its ticks right. What it reports is the answer:
the reads, and the samples, that each replayed slot's CA kept its old value.

0.2.0: the console's answer (08-12-2026, US Model 2, SAROO folder "E-403 soundca 904837a", the disc built from
904837ad; docs/decisions.md): in all three cases the first read after the key on gave CA 0 and CA went to 1 at tick
16, so no read kept an old CA (#403); and the slot replayed after its release read CA 0 in the read before its key on,
the release over, where the native gave the 2 its phase stopped at (#517). The plain disc is held to both: no stale
read in any case, and CA_KEY_ON 0 in the replayed case (the model's disc too: its model only acts after a key on).
The case keyed off and on at once doesn't read CA before its key on: its "at key on" is the CA before its key off.

Its control is the second disc, sound_ca_model, whose probe gives the last play's CA for the first 4 reads after a
key on (probe.c's SCA_MODEL_STALE, as driver.c's model): the check must find exactly 4 stale reads where the read
before the key on gave a CA other than 0, and none where it gave 0 (the slot that never played, and since 0.2.0 the
slot replayed after its release, whose old CA is 0 as on the console). So the reading of the record is seen to find a
stale CA when there is one.

0.3.0 (#990): the disc also writes MSLC with another playing slot, 48 times, and reads $408 at once: the read from which
CA is the new slot's. The console's sound driver lost the music's slots when a third was fed, as if it weren't at once;
the console's answer (23-12-2026): the first read gives the old slot's in the 48, and the second, 0.29 samples later,
the new one's. The native's is the same (cheviman/saturn-chevoz#332), and the model's disc
gives the old one for its first 4 reads, which the check must find.

    py sdk/tests/sound_ca.py <repository's build of the sdk> [--build-only] [--keep <folder>] [--frames N]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt, as song.py takes them; CMAKE
in the environment overrides its CMAKE_COMMAND.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildlog
import buildtree
import framecheck
from audio_codecs import read_header
from frt_perf import read_cache

# The program reaches main() near frame 855; the probe takes about a second after that.
RUN_FRAMES = 1480

DISCS = ("sound_ca", "sound_ca_model")
# The control's stale reads: CMakeLists.txt's SCA_MODEL_STALE.
MODEL_STALE = 4
# The console's answer, 08-12-2026 (SAROO folder "E-403 soundca 904837a"): the reads after a key on that kept an old CA
# (#403), and the CA of the slot replayed after its release, read before its key on with its release over (#517).
CONSOLE_STALE = 0
CONSOLE_CA_RELEASED = 0
# The read from which CA is the new slot's after a write to MSLC, on the native, as the console's (#990,
# cheviman/saturn-chevoz#332).
NATIVE_MSLC_READS = 1


class Record:
	"""What the probe wrote in sound RAM, by sound_ca.h's layout."""
	def __init__(self, ram, h):
		self.h = h
		self.words = struct.unpack_from(f">{h['RESULTS_WORDS']}H", ram, h["RESULTS"])

	def word(self, w):
		return self.words[w]

	def long(self, w):
		return (self.words[w] << 16) | self.words[w + 1]

	def case(self, c):
		h = self.h
		base = h["W_CASES"] + c * h["CASE_WORDS"]
		w = lambda i: self.words[base + i]  # noqa: E731
		changes = []
		for i in range(min(w(h["C_CHANGES"]), h["CHANGES_MAX"])):
			at = base + h["C_CHANGE"] + i * h["CHANGE_WORDS"]
			changes.append((self.words[at], self.long(at + 1), self.words[at + 3]))
		reads = self.long(base + h["C_READS"])
		per_tick = (reads - self.long(base + h["C_TICK_READ"])) / (h["READ_TICKS"] - 1)
		return {"slot": w(h["C_SLOT"]), "ca_before": w(h["C_CA_BEFORE"]), "ca_key_on": w(h["C_CA_KEY_ON"]),
			"first": w(h["C_FIRST"]), "reads": reads, "per_tick": per_tick, "lost": w(h["C_LOST"]),
			"changes": changes}


def stale_reads(case):
	"""The reads right after the key on that gave a CA other than 0, before the first that gave 0; None if none gave 0."""
	for ca, read, _ in case["changes"]:
		if ca == 0:
			return read
	return None


def check(record, h, model):
	"""The disc's run against the manual and the probe's frame; returns (failures, the stale reads of each case)."""
	fails = []
	if record.word(h["W_MAGIC"]) != h["MAGIC"]:
		return [f"the 68000 never ran: magic {record.word(h['W_MAGIC']):04X}"], None
	if record.word(h["W_STATE"]) != h["STATE_DONE"]:
		fails.append(f"the probe didn't finish: state {record.word(h['W_STATE']):04X}")
	if record.word(h["W_MODEL"]) != (MODEL_STALE if model else 0):
		fails.append(f"the disc's model is {record.word(h['W_MODEL'])}, not {MODEL_STALE if model else 0}")
	ticks_per_block = h["BLOCK"] // h["TICK"]
	stale = []
	names = {h["CASE_CONTROL"]: "never played", h["CASE_RELEASED"]: "replayed after its release",
		h["CASE_AT_ONCE"]: "replayed at once"}
	for c in range(h["CASES"]):
		case = record.case(c)
		name = f"{names[c]} (slot {case['slot']})"
		if case["per_tick"] <= 0:
			fails.append(f"{name}: its reads after its first tick are {case['per_tick']:.1f} a tick")
		if not case["changes"] or case["lost"]:
			fails.append(f"{name}: {len(case['changes'])} changes kept, {case['lost']} lost")
			stale.append(None)
			continue
		if c != h["CASE_CONTROL"] and case["ca_before"] != h["CA_PLAYED"]:
			fails.append(f"{name}: CA was {case['ca_before']} before the key off, not {h['CA_PLAYED']}")
		n = stale_reads(case)
		stale.append(n)
		if n is None:
			fails.append(f"{name}: CA never gave 0 after the key on: {case['changes']}")
			continue
		# The probe's frame: CA's first change to 1 comes in the block's last tick or the one after (p. 89: 4096
		# samples a unit; the key on comes right after a tick, so the 4096th sample is in tick 15 or 16).
		to_one = next((t for ca, _, t in case["changes"] if ca == 1), None)
		if to_one is None or not ticks_per_block - 1 <= to_one <= ticks_per_block:
			fails.append(f"{name}: CA went to 1 at tick {to_one}, not at {ticks_per_block - 1} or {ticks_per_block}: "
				f"{case['changes']}")
		if c == h["CASE_CONTROL"] and n != 0:
			fails.append(f"{name}: its first {n} reads gave {case['changes'][0][0]}, not 0 (a play starts at SA)")
		# The model gives the read before the key on for its first reads (probe.c): stale only if that wasn't 0. The
		# case at once has no such read: its copy is the CA before the key off, the model's last read.
		expected = MODEL_STALE if case["ca_key_on"] != 0 else 0
		if model and c != h["CASE_CONTROL"] and n != expected:
			fails.append(f"{name}: the model's {expected} stale reads were read as {n}")
		if not model and n != CONSOLE_STALE:
			fails.append(f"{name}: {n} reads kept the old CA, the console's {CONSOLE_STALE}")
		if c == h["CASE_RELEASED"] and case["ca_key_on"] != CONSOLE_CA_RELEASED:
			fails.append(f"{name}: CA {case['ca_key_on']} with its release over, the console's {CONSOLE_CA_RELEASED}")
	mslc = [record.word(h["W_MSLC"] + i) for i in range(h["MSLC_WORDS"])]
	expected = MODEL_STALE if model else NATIVE_MSLC_READS
	if (mslc[h["M_MIN"]], mslc[h["M_MAX"]]) != (expected, expected) or mslc[h["M_NEVER"]] or mslc[h["M_BACK"]]:
		fails.append(f"MSLC changed: the new CA from read {mslc[h['M_MIN']]} to {mslc[h['M_MAX']]}, not {expected}; never "
			f"{mslc[h['M_NEVER']]}, back {mslc[h['M_BACK']]}")
	return fails, stale


def report(record, h, stale):
	for c in range(h["CASES"]):
		case = record.case(c)
		n = stale[c] if stale else None
		per_tick = case["per_tick"]
		time = f", {n / per_tick * h['TICK']:.2f} samples" if n and per_tick > 0 else ""
		# The case keyed off and on at once doesn't read CA between the two: its word is a copy of the one before.
		key_on = "not read" if c == h["CASE_AT_ONCE"] else case["ca_key_on"]
		print(f"  case {c}, slot {case['slot']}: CA {case['ca_before']} before, {key_on} at the key on; "
			f"first word {case['first']:04X}; {case['reads']} reads, {per_tick:.1f} a tick "
			f"({per_tick / h['TICK']:.2f} a sample); stale reads {n}{time}; changes (CA, read, tick) "
			f"{case['changes'][:6]}")
	mslc = [record.word(h["W_MSLC"] + i) for i in range(h["MSLC_WORDS"])]
	rate = mslc[h["M_PASSES"]] * h["MSLC_READS"] / (h["M_TICKS"] * h["TICK"])
	print(f"  MSLC changed {h['MSLC_TRIALS']} times: the new CA from read {mslc[h['M_MIN']]} to {mslc[h['M_MAX']]}, mean "
		f"{mslc[h['M_SUM']] / h['MSLC_TRIALS']:.2f}, {rate:.2f} reads a sample; never {mslc[h['M_NEVER']]}, back "
		f"{mslc[h['M_BACK']]}")


def main():
	parser = argparse.ArgumentParser(description="The CA probe (issue #403) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--build-only", action="store_true", help="build the discs and stop, for the console")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=RUN_FRAMES, help=f"the frames to run (default {RUN_FRAMES})")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	run = None
	if not args.build_only:
		try:
			run = framecheck.resolve_run(args)
		except ValueError as e:
			print(f"sound_ca: {e}")
			return 2
		if run.kind != "native":
			print("sound_ca: the check reads the native's dump of sound RAM")
			return 2
		print(f"emulator: {run}")

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "sound_ca"
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	h = read_header(project / "sound_ca.h", "SCA")

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-sound-ca-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		configure = [cmake, "-S", str(project), "-B", str(base / "build"), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR",
				"SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", str(base / "build")]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		if args.build_only:
			for disc in DISCS:
				print(f"sound_ca: {base / 'build' / (disc + '.cue')}")
			return 0

		def one(disc):
			out = base / f"run-{disc}"
			out.mkdir(parents=True, exist_ok=True)
			cue = base / "build" / f"{disc}.cue"
			code, lines, stderr = framecheck.run_emulator(run, cue, args.frames, out / "frame.png", None, out / "dump")
			ram = out / "dump" / "sound-ram.bin"
			if code not in (0, 1) or not ram.is_file():
				return None, f"{cue.name}, {args.frames} frames (exit {code}): " + "\n".join(lines) + stderr[-2000:]
			return Record(ram.read_bytes(), h), None

		failures = 0
		with ThreadPoolExecutor(max_workers=2) as executor:
			for disc, future in zip(DISCS, [executor.submit(one, d) for d in DISCS]):
				record, err = future.result()
				print(f"{disc}:")
				if err:
					print(f"FAIL {disc}: {err}")
					failures += 1
					continue
				fails, stale = check(record, h, disc == "sound_ca_model")
				report(record, h, stale)
				for f in fails:
					print(f"FAIL {disc}: {f}")
				failures += len(fails)
				if disc == "sound_ca_model" and not fails:
					print(f"control: the model's {MODEL_STALE} stale reads are found where the CA before the key on "
						"wasn't 0, and none where it was")
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)
	print("sound_ca: " + ("FAIL" if failures else "passed"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
