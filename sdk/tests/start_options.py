#!/usr/bin/env python3
"""
Name:         start_options.py
Description:  The test of Janus's start's description (#583) on the native emulator: builds sdk/tests/start_options,
              runs each disc with --sci-out and checks, against the description the disc was built with, R15, SR,
              GBR and VBR at main, main's arguments, the master's exception vectors and user break channel A, its
              on-chip vector numbers and levels, the thread-local block, the heap's end and the chips' memory
Version:      0.2.2
Created:      09-12-2026
Modified:     25-12-2026 (0.2.2: libsgl leaves the on-chip numbers and levels, #536),
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026
              13-12-2026 (0.2.0: the control of main's arguments on the sgl disc, #567)
Author:       Sebastian Toyos

Why it is built this way (#583): every expected value comes from outside the emulator's output.
- What each option gives: sys/init.h, Janus's start's description; Janus's numbers and levels are its own choice,
  written in cpu/intc.h, cpu_frt.c, cpu_dmac.c and cpu_sci.c, its handlers the program's symbols.
- The registers and fields: the SH7604 hardware manual (SR loaded whole, figure 2.2, p. 16; the exception vectors,
  table 4.3, pp. 67-68; the VCRs' 7-bit fields and the IPRs' 4-bit levels, 5.3, pp. 88-95; channel A, 6.2).
- SGL's start, for libsgl's description: spec/sgl/system.md ("What SGL's start does before main": R15 and GBR
  060FFC00, SR 000000F0, no chip register accessed; "The exception vectors": none changed; "The memory map": the
  heap to SYSTEM_START, 060FB800).
- What the BIOS left: the program's own reads in user_early_init, before the start writes any chip register, and the
  bios disc's dump (no start file) for color RAM and VDP1 VRAM.
The control, --control default, builds every disc with another description (CMakeLists.txt's START_OPTIONS_CONTROL):
every check whose option the swap changed must FAIL and every other one pass, and each disc's link map must show
the other start.c taken, so the control changed what it says. The control's sgl disc also reads main's arguments from
registers no start sets (entry.sx's START_OPTIONS_ARGS_UNSET, #567), as libsgl's start.sx left them before #583:
its args check must fail. main's arguments: argc 0 and argv a null pointer's array (C17 5.1.2.2.1, Janus's start
since #499), the same under libsgl, whose start is Janus's (#583) and spec/sgl/system.md records no arguments for.

    py sdk/tests/start_options.py <repository's build of the sdk> [--control default] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys

import framecheck
import sci_project


# The program prints its lines in about two seconds at 9600 bit/s once the BIOS hands over, near frame 855.
FRAMES = 1980

MASK32 = 0xFFFFFFFF

# Janus's heap's end without a description's: high work RAM's end (scu/map.h's HWRAM(HWRAM_SIZE)).
HWRAM_END = 0x06100000

# Work RAM, where argv's array can be (map.h's HWRAM, LWRAM and their sizes); a pointer is a longword.
WORK_RAM = ((0x06000000, 0x00100000), (0x00200000, 0x00100000))
POINTER_ALIGNMENT = 4

# main.c's TLS_PROBE, the thread-local variable's initializer.
TLS_PROBE = 0x5A17C0DE

# FNV-1a, 32 bits (draft-eastlake-fnv), as main.c's _fnv_words.
FNV_BASIS = 0x811C9DC5
FNV_PRIME = 0x01000193

# The chips' memories in the native's --dump, and their sizes (scu/map.h's VDP2 color RAM, vdp1/vram.h).
CRAM_DUMP = "cram.bin"
CRAM_SIZE = 0x1000
VDP1_DUMP = "vdp1-vram.bin"
VDP1_SIZE = 0x80000

# The master's exceptions Janus's screen takes (table 4.3): the vector and the handler main.c prints for it.
JANUS_HANDLERS = {"v4": "ill", "v6": "slot", "v9": "cpu_addr", "v10": "dma_addr", "v11": "nmi", "v12": "ubc"}
# Vectors 5, 7 and 8 are reserved (table 4.3): no start writes them.
RESERVED_VECTORS = ("v5", "v7", "v8")
VECTORS = tuple(f"v{n}" for n in range(4, 13))

# The on-chip modules' registers (5.3) and channel A's (6.2), as main.c names them.
INTC_REGISTERS = ("iprb", "vcra", "vcrb", "vcrc", "vcrd", "ipra", "vcrwdt", "vcrdiv", "vcrdma0", "vcrdma1")
UBC_REGISTERS = ("barah", "baral", "bbra")
BARA_HIGH_SHIFT = 16
# BBRA with no break (cpu_ubc.c's BBR_OFF, 6.3.1 item 1, p. 120): the guard is any other value.
BBR_OFF = 0x0000

# A VCR field's 7 bits and an IPR level's 4 (5.3, pp. 88-95), and where each sits.
VCR_FIELD = 0x7F
IPR_LEVEL = 0xF
VCR_HIGH = 8
VCR_LOW = 0
IPRA_DMAC = 8
IPRB_SCI = 12
IPRB_FRT = 8

# Janus's on-chip vector numbers (cpu/intc.h) and the levels its start sets (cpu_dmac.c and cpu_frt.c 15, cpu_sci.c 0):
# (register, field's shift, field's mask, value).
JANUS_INTC = (
	("vcra", VCR_HIGH, VCR_FIELD, 0x60), ("vcra", VCR_LOW, VCR_FIELD, 0x61),
	("vcrb", VCR_HIGH, VCR_FIELD, 0x62), ("vcrb", VCR_LOW, VCR_FIELD, 0x63),
	("vcrc", VCR_HIGH, VCR_FIELD, 0x64), ("vcrc", VCR_LOW, VCR_FIELD, 0x65),
	("vcrd", VCR_HIGH, VCR_FIELD, 0x66),
	("vcrwdt", VCR_HIGH, VCR_FIELD, 0x68), ("vcrwdt", VCR_LOW, VCR_FIELD, 0x69),
	("vcrdiv", VCR_LOW, VCR_FIELD, 0x6E),
	("vcrdma0", VCR_LOW, VCR_FIELD, 0x6C), ("vcrdma1", VCR_LOW, VCR_FIELD, 0x6D),
	("ipra", IPRA_DMAC, IPR_LEVEL, 15),
	("iprb", IPRB_SCI, IPR_LEVEL, 0), ("iprb", IPRB_FRT, IPR_LEVEL, 15),
)

# The descriptions (sys/init.h): None is the field's NULL, the start's own.
JANUS = {"chips": "started", "exceptions": "screen", "intc": "janus", "stack": None, "gbr": None, "sr": 0x00000000,
	"heap_end": None}
# main.c's given description: every field other than its default (GIVEN_*).
GIVEN = {"chips": "left", "exceptions": "bios", "intc": "bios", "stack": 0x060F0000, "gbr": 0x060D8000,
	"sr": 0x000003F1, "heap_end": 0x060D0000}
STARTED_BIOS = dict(JANUS, exceptions="bios", intc="bios")
LEFT_JANUS = dict(JANUS, chips="left")
# SGL's start (spec/sgl/system.md, above, and "The on-chip modules' vectors and levels": none written, #536).
SGL = {"chips": "left", "exceptions": "bios", "intc": "bios", "stack": 0x060FFC00, "gbr": 0x060FFC00,
	"sr": 0x000000F0, "heap_end": 0x060FB800}
OPTIONS = ("chips", "exceptions", "intc", "stack", "gbr", "sr", "heap_end")

# Each disc: its description, the control's (CMakeLists.txt), and the archive whose start.c the link takes in the
# test and in the control (None: the program's own).
DISCS = {
	"janus": (JANUS, GIVEN, "libjanus.a", None),
	"given": (GIVEN, JANUS, None, "libjanus.a"),
	"started_bios": (STARTED_BIOS, JANUS, None, "libjanus.a"),
	"left_janus": (LEFT_JANUS, JANUS, None, "libjanus.a"),
	"sgl": (SGL, JANUS, "libsgl.a", "libjanus.a"),
}

# The checks the control changes beside the description's options: the sgl disc's main arguments (#567).
CONTROL_ALSO = {"sgl": {"args"}}

FIELD = re.compile(r'(\w+)=([0-9a-f]+|unread)')
START_MEMBER = re.compile(r'(lib\w+\.a)\(start\.c\.obj\)')
DONE = "start_options: done"


def fnv(data):
	h = FNV_BASIS
	for b in data:
		h = ((h ^ b) * FNV_PRIME) & MASK32
	return h


def parse(lines):
	"""main.c's lines: each line's fields by its first word ('state' with its point)."""
	got = {}
	for line in lines:
		words = line.split(" ")
		key = f"state {words[1]}" if words[0] == "state" and len(words) > 1 else words[0]
		fields = {k: (None if v == "unread" else int(v, 16)) for (k, v) in FIELD.findall(line)}
		if fields:
			got[key] = fields
	got["done"] = DONE in lines
	return got


def differ(a, b, names):
	return [n for n in names if a.get(n) != b.get(n)]


def check_chips(want, got, bios):
	memory = got["memory"]
	if want == "started":
		return (memory["cram"] == bios["zero_cram"],
			f"color RAM's hash {memory['cram']:08x}, cleared {bios['zero_cram']:08x}")
	changed = differ(got["state main"], got["state early"], VECTORS + INTC_REGISTERS + UBC_REGISTERS)
	same = (memory["cram"] == bios["cram"]) and (memory["vdp1"] == bios["vdp1"])
	return (not changed and same, f"written before main: {changed or 'none'}; color RAM {memory['cram']:08x} "
		f"(BIOS {bios['cram']:08x}), VDP1 VRAM {memory['vdp1']:08x} (BIOS {bios['vdp1']:08x})")


def check_exceptions(want, got):
	started, early = got["state started"], got["state early"]
	if want == "screen":
		handlers, symbols = got["handlers"], got["symbols"]
		wrong = [v for (v, h) in JANUS_HANDLERS.items() if started[v] != handlers[h]]
		wrong += differ(started, early, RESERVED_VECTORS)
		bara = (started["barah"] << BARA_HIGH_SHIFT) | started["baral"]
		guard = (bara == symbols["master_stack_end"]) and (started["bbra"] != BBR_OFF)
		return (not wrong and guard, f"not Janus's: {wrong or 'none'}; channel A at {bara:08x}, BBRA "
			f"{started['bbra']:04x}, the stack's end {symbols['master_stack_end']:08x}")
	changed = differ(started, early, VECTORS + UBC_REGISTERS)
	return not changed, f"changed from the BIOS's: {changed or 'none'}"


def check_intc(want, got):
	started, early = got["state started"], got["state early"]
	if want == "janus":
		wrong = [f"{r}>>{s}" for (r, s, m, v) in JANUS_INTC if ((started[r] >> s) & m) != v]
		return not wrong, f"fields not Janus's: {wrong or 'none'}"
	changed = differ(started, early, INTC_REGISTERS)
	return not changed, f"changed from the BIOS's: {changed or 'none'}"


def check_stack(want, got):
	r15, symbols = got["regs"]["r15"], got["symbols"]
	if want is None:
		end, top = symbols["master_stack_end"], symbols["master_stack"]
		return end < r15 <= top, f"R15 {r15:08x}, the IP's master stack {end:08x} to {top:08x}"
	return r15 == want, f"R15 {r15:08x}, the description's {want:08x}"


def check_gbr(want, got):
	gbr, symbols, tls = got["regs"]["gbr"], got["symbols"], got["tls"]["value"]
	expected = want if want is not None else (symbols["master_tls"] - symbols["tcb_offset"]) & MASK32
	return (gbr == expected and tls == TLS_PROBE,
		f"GBR {gbr:08x}, expected {expected:08x}; the thread-local variable {tls:08x}, its initializer {TLS_PROBE:08x}")


def check_sr(want, got):
	sr = got["regs"]["sr"]
	return sr == want, f"SR {sr:08x}, the description's {want:08x}"


def check_heap_end(want, got):
	end = got["heap"]["end"]
	expected = want if want is not None else HWRAM_END
	return end == expected, f"the heap's end {end:08x}, expected {expected:08x}"


def in_work_ram(address):
	return address % POINTER_ALIGNMENT == 0 and any(base <= address < base + size for (base, size) in WORK_RAM)


def check_args(got):
	regs = got["regs"]
	ok = regs["argc"] == 0 and in_work_ram(regs["argv"]) and regs["argv0"] == 0
	return ok, f"argc {regs['argc']:08x}, argv {regs['argv']:08x}, argv[0] {regs['argv0']}"


def check_vbr(got):
	vbr = got["regs"]["vbr"]
	early = got["state early"]["vbr"]
	return vbr == early, f"VBR {vbr:08x} at main, {early:08x} as the BIOS left it"


def check(description, got, bios):
	"""Every option's check and the two every start gives: [(name, passed, detail)]."""
	if not got["done"] or any(k not in got for k in ("regs", "symbols", "handlers", "state early", "state main",
			"state started", "tls", "heap", "memory")):
		return [("lines", False, "the program's lines are missing or cut")]
	checkers = {"chips": lambda w: check_chips(w, got, bios), "exceptions": lambda w: check_exceptions(w, got),
		"intc": lambda w: check_intc(w, got), "stack": lambda w: check_stack(w, got),
		"gbr": lambda w: check_gbr(w, got), "sr": lambda w: check_sr(w, got),
		"heap_end": lambda w: check_heap_end(w, got)}
	results = [(option, *checkers[option](description[option])) for option in OPTIONS]
	results.append(("args", *check_args(got)))
	results.append(("vbr", *check_vbr(got)))
	return results


def start_member(base, disc):
	"""The archives whose start.c.obj the disc's link took, from its map."""
	path = base / "build" / f"start_options_{disc}.map"
	if not path.is_file():
		raise sci_project.ProjectError(f"FAIL {disc}: {path} not found")
	return set(START_MEMBER.findall(path.read_text(errors="replace")))


def bios_state(run, base):
	"""The BIOS's color RAM and VDP1 VRAM hashes, from the bios disc's dump."""
	dump = base / "dump_bios"
	dump.mkdir(parents=True, exist_ok=True)
	sci_project.run_disc(run, base, "start_options_bios", FRAMES, ("--dump", str(dump)))
	cram = (dump / CRAM_DUMP).read_bytes()
	vdp1 = (dump / VDP1_DUMP).read_bytes()
	if len(cram) != CRAM_SIZE or len(vdp1) != VDP1_SIZE:
		raise sci_project.ProjectError(f"FAIL bios: dump sizes {len(cram)} and {len(vdp1)}, not {CRAM_SIZE} and "
			f"{VDP1_SIZE}")
	if cram == bytes(CRAM_SIZE):
		# Then a start that clears color RAM and one that leaves it can't be told apart by it.
		raise sci_project.ProjectError("FAIL bios: the BIOS left color RAM all 0: the chips' check proves nothing")
	return {"cram": fnv(cram), "vdp1": fnv(vdp1), "zero_cram": fnv(bytes(CRAM_SIZE))}


def main():
	parser = argparse.ArgumentParser(description="The test of Janus's start's description (#583) on the native "
		"emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["default"],
		help="default: the control, every disc with another description; every check of an option the swap "
		"changed must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"start_options: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("start_options: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	control = bool(args.control)
	base = None
	outcome = {}
	members = {}
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-start-options-")
		extra = ["-DSTART_OPTIONS_CONTROL=ON"] if control else []
		sci_project.build(entries, sdk / "tests" / "start_options", base, extra)
		bios = bios_state(run, base)
		print(f"bios: color RAM {bios['cram']:08x}, VDP1 VRAM {bios['vdp1']:08x}")
		for disc in DISCS:
			members[disc] = start_member(base, disc)
			outcome[disc] = parse(sci_project.run_disc(run, base, f"start_options_{disc}", FRAMES))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	checks = 0
	for disc, (description, control_description, member, control_member) in DISCS.items():
		want_member = control_member if control else member
		got_member = members[disc]
		member_ok = got_member == ({want_member} if want_member else set())
		print(f"{'ok  ' if member_ok else 'FAIL'} {disc}: start.c from {want_member or 'the program'}" +
			("" if member_ok else f": the map has {sorted(got_member) or 'none'}"))
		failed += not member_ok
		checks += 1
		swapped = ({o for o in OPTIONS if description[o] != control_description[o]} | CONTROL_ALSO.get(disc, set())) \
			if control else set()
		for name, passed, detail in check(description, outcome[disc], bios):
			checks += 1
			if control:
				# The swap changed this option: its check must fail. Every other one must pass, so a check that
				# fails on its own is not counted as the control's.
				right = (not passed) if name in swapped else passed
				said = ("fails, as the swap must make it" if name in swapped else "passes, unswapped") if right \
					else ("passed with the other description: the check sees nothing" if name in swapped
					else "failed though the swap left it")
				print(f"{'ok  ' if right else 'FAIL'} control {disc}: {name} {said}: {detail}")
				failed += not right
			else:
				print(f"{'ok  ' if passed else 'FAIL'} {disc}: {name}" + ("" if passed else f": {detail}"))
				failed += not passed

	what = "control" if control else "checks"
	if failed:
		print(f"start_options: {what}: {failed} of {checks} wrong")
		return 1
	print(f"start_options: {what}: {checks} of {checks} right")
	return 0


if __name__ == "__main__":
	sys.exit(main())
