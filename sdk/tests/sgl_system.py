"""
Name:         sgl_system.py
Description:  libsgl's base state test on the native emulator (#18, #255): builds sdk/tests/sgl_system from a reference
              build of the sdk, runs each disc with --dump, and compares the chips' state with the records
              spec/sgl/system.md gives for that mode, and with what the BIOS left (#269); of VDP1's command
              tables, the words slInitSystem writes and the ones it leaves (#319).
Version:      0.15.0
Created:      28-11-2026
Modified:     24-12-2026 (0.15.0: how long after the V-blank-in slIntFunction's function starts, #1001),
              24-12-2026 (0.14.0: every SMPC write of a frame and of slInitSystem's call, and their control, #486),
              24-12-2026 (0.13.2: the V-blank-out's interrupt where the console raises it, #551),
              16-12-2026 (0.12.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.9.1: the tree's Janus, buildtree.janus_args, #622)
              07-12-2026 (0.8.0: the clock change's order with TV_704x480, and its control, #514)
              08-12-2026 (0.9.0: slIntFunction against records/intf.txt, and its two controls, #547)
              09-12-2026 (0.9.2: the cell set is Janus's, first-state-cells.bin, #584)
              14-12-2026 (0.10.0: the first VDP2 write, TVMD with the display off, and its control, #568)
              14-12-2026 (0.11.0: the frame's INTBACK and slCheckIntBackSet, and their control, #486, #561)
              15-12-2026 (0.12.0: intf_f1_6400's margin from the IST write to the V-blank-out, #804)
              16-12-2026 (0.13.0: the frame's INTBACK with slIntFunction's function set, #835)
              17-12-2026 (0.13.1: main's 0.12.1 merged, frames counted from power on, #832)
Author:       Sebastian Toyos

The expected values are read from spec/sgl/system.md at run time, never copied into this script, because the
spec is the reference (the clean room, docs/cleanroom.md).

    py sdk/tests/sgl_system.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]

What the BIOS left (#269) is two more discs' dumps: bios, a program with no start file that stops at its first
instruction, and pre, the test's program stopped at main. libsgl's start clears nothing, so pre holds bios's bytes
in every memory the judge compares; and the modes hold pre's in VDP1 VRAM and color RAM wherever slInitSystem
doesn't write, the command table words it leaves among them (#319); m224's whole VDP1 VRAM, with the record's values
put in those words, must hash as system.md gives it. Color RAM's BIOS bytes follow the
IP the disc boots with (system.md, #260), and system.md's reference booted with SaturnRingLib's: its hash is only
shown (the verdict compares both with Janus's IP, decisions.md). The start disc reads SR and GBR at main and a
thread-local variable, against system.md's "What SGL's start does before main". The fill disc fills VDP1's four
command tables with a mark before slInitSystem: the words slInitSystem writes hold system.md's values, the others
the mark (#319). Which words slInitSystem writes is read from system.md ("Which of those words SGL writes", #350): of
table 3, END, its CMDCTRL is system.md's, the longwords at 0x62 and 0x66 the addresses of the disc's own SortList and
Zbuffer variables (read from its ELF), and the five after them, SGL's link's, are only checked written (the mark gone):
a verdict doesn't compare them (spec/README.md, #412). The whole VDP1 VRAM's hash system.md gives for m224 is only shown
since then: no bytes put back can make it, those longwords being the record's own program's.

SGL's own cells (#362): the two 9664-byte regions system.md gives only by hash hold Janus's cell set,
sdk/janus/libjanus/kernel/sys/first-state-cells.bin (#584), after slInitSystem, and every mode's disc holds that block
exactly once, the one the judge finds and replaces with SGL's (#362).

The controls, each of which must fail: --control twice builds the discs with a second copy of the block in the
program, --control empty clears the region at 0x25E60040 after slInitSystem (#362), --control word writes after
slInitSystem one word more than system.md's (#319, #350: table 0's CMDXA, which libsgl wrote before #350's answer),
--control whole every command table word libsgl leaves (#319).

    py sdk/tests/sgl_system.py <reference> --control twice
    py sdk/tests/sgl_system.py <reference> --control empty
    py sdk/tests/sgl_system.py <reference> --control whole
    py sdk/tests/sgl_system.py <reference> --control word
    py sdk/tests/sgl_system.py <reference> --control order

The clock change's order (#514): m704 runs again with --events over the frames around slInitSystem, which the
program marks with a read of the SCU's version register right before the call. From the mark, the writes to the
SMPC's COMREG must be system.md's ("TV_704x480: the clock change"), each from the code system.md names, told by
where the master's program counter is (the boot ROM's area, the BIOS's code below the program, or the program):
RESDISA, CKCHG352 and MSHON from the boot ROM's, RESENAB from the BIOS's, and then the program's own commands,
RESENAB, SSHOFF and SSHON; and the program writes no chip register between the mark and RESDISA. The sentences the
order is taken from are checked in system.md word for word. Its control, --control order, sends RESENAB between the
mark and slInitSystem, libsgl's order before #514, and must fail this part.

The first VDP2 write (#568): m224 and m704 run with --events over the same frames, and from the mark the
program's first write to a VDP2 register must be TVMD with the value system.md's "The first VDP2 write" gives
for the run (the call's mode, DISP 0), with no V-blank-in between the mark and it; the program's first TVMD write
with DISP 1 must be that value with DISP, after a V-blank-in that follows the first. Its control, --control tvmd,
writes TVMD 0000 between the mark and slInitSystem, as Janus's kept start did before #568, and must fail this
part.

The frame's INTBACK (#486, #561): m224 runs with --events again, and in each of the first FRAME_INTBACKS frames
after the mark that follows slInitSystem, from one V-blank-in to the next, COMREG gets INTBACK once, with the
IREG0 to IREG2 system.md's "One frame with nothing drawn" gives (the last value each had before the command),
and the system manager's interrupt comes. Right after that mark the program writes what slCheckIntBackSet
returns to the SCU's version register, which is read-only (SCU User's Manual: VER), so the native's events show
it: 1, as slInitSystem leaves it. Its control, --control intback, calls slIntBackCancel before the mark: no
frame has an INTBACK and slCheckIntBackSet gives 0, and this part must fail.
The same trace gives every write to the SMPC's registers (#486). In a frame they must be the five of "One frame with
nothing drawn" and no other (the parameters' order aside: the SMPC takes them at COMREG's write, ST-169-R1 section
2.2), so no BREAK, which Janus wrote after each collection until 0.14.0. From the first mark on, the writes before the
first command must be the ports' ones of "What slInitSystem writes to the chips' registers", and the first INTBACK must
have its IREGs, the status's bit 0 set, and the continue after it; between the two, RESENAB, SSHOFF and SSHON. Its
control, --control smpc, writes DDR1 01 after the first mark and the BREAK (IREG0 40) after each slSynch, and must fail
the frames' line and the ports'.

The field's length in the 352 family (#269): m224 and m704 also run with --audio to frame 1380 and to frame 1680, and
the samples between the two, 300 fields after slInitSystem, must be as many in m704 as in m224, within a tenth of a
field's. NTSC's field is the same time in both families when each runs on its own clock (the 320 mode's 26.8741 MHz
and the 352 mode's 28.6364 MHz, ST-169-R1 Table 1.1; 449,204 and 478,660 cycles a field, measured on the console,
sdk/tests/field_length, #197): 16.7151 ms both, half a sample apart over 300 fields. On the 320 mode's clock, which
libsgl left before #269, each field of m704 lasted 6.6% longer, about 14,500 samples more over the 300. The totals
are not compared: right after the clock change VDP2 is at its power-on values (ST-169-R1, CKCHG352 p.30), so its
fields are the 320 family's on the 352 clock until slInitSystem writes TVMD. Its control is a build of the commit
before #269's, given with --discs: its m704 must fail this part.

slIntFunction (#547): records/intf.txt's runs are made again, one disc each (sgl_system/intf.c), and what each
printed (into VDP2 VRAM, read in its dump at frame 1380) must be the record's line by line: the calls each step's
function counted, and where the program stopped.
The record's functions loop a number of turns; intf.c's last what the record measured from the function's start
mark to its end mark (its first call in the step), read here and written into intf_runs.h in the build folder,
never into the repository. A length the record doesn't give (a step it never reached) is 0, and a run that reaches
it differs anyway. Its controls must fail this part: --control intf_once links a system.c that calls the function
once less (not the first time), --control intf_null one that still calls the last function after
slIntFunction(NULL), --control intf_ist one that doesn't write 0080 to the SCU's IST after the function. With one
of them, or with --intf-only, only this part runs.
Then, with no control, intf_f1_6400's margin (#804): its mid step's function ends some hundreds of cycles before the
V-blank-out, so what Janus does between the V-blank-in and the function decides whether it fits. Its disc runs again
with --events, and every frame whose function call lasts the record's mid length gives the cycles from the IST write
after it to the V-blank-out; the least must be INTF_MARGIN_MIN or more, so that a code move that eats the margin
fails here and not by chance in the printed lines. The same frames give the cycles from the V-blank-in to the
function's start mark (#1001), whose median must be INTF_START_MAX or less.
Then the frame's INTBACK with the function set (#835), on intf_f1_6400 and intf_f1_6800's events over the same
frames: every field whose function was called has one INTBACK, after the function's end and after 300 us from the
V-blank-in (ST-169-R1 p.56, acquisition time optimized): before the V-blank-out where the function ended before it,
and after it where the function ran past it, as SGL sends it there (libsgl's SGL exception). Where the function ends
in the last 50 us before the V-blank-out, Janus sends none (its send would go past it) and the exception sends it:
either side of it. intf_f1_6400's late fields end there, and their INTBACK goes past it, as SGL's does (#835: 12
fields before the V-blank-out, 6 after it).

    py sdk/tests/sgl_system.py <reference> --intf-only
    py sdk/tests/sgl_system.py <reference> --control intf_once
    py sdk/tests/sgl_system.py <reference> --control intf_null
    py sdk/tests/sgl_system.py <reference> --control intf_ist

After the clock change VRAM is "not retained" (ST-169-R1, CKCHG352 p.30), so in the 352 family (m704) the BIOS's
bytes in VDP1 VRAM and color RAM are only shown, not expected (system.md's m704 keeps them: measured on a native
whose clock change reset nothing, before #279).
"""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache

FRAMES = 1380

# libsgl's own cells (#362), the block slInitSystem copies to both regions, as the repository holds it.
CELLS_BIN = Path(__file__).resolve().parent.parent / "janus" / "libjanus" / "kernel" / "sys" / "first-state-cells.bin"
# The controls (#362, #319): the CMake project's SGL_SYSTEM_CONTROL (sgl_system/CMakeLists.txt).
CONTROLS = ("twice", "empty", "whole", "word", "order", "tvmd", "intback", "smpc", "intf_once", "intf_null", "intf_ist")

# slIntFunction's record (#547) and its parts: a run's head, its printed line, and its events' STEP and mark lines
# (records/intf.txt's head: the program reads PPAF between steps, the function VER at its start and its end).
INTF_RECORD = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "records" / "intf.txt"
INTF_HEAD = (r"^## (intf_\w+): slInitSystem's third argument (\d+), LOOPS_MID (\d+), LOOPS_LONG (\d+)$")
INTF_PRINTED = r"^printed: (.*)$"
INTF_EVENT = r"^  \d+ \+(\d+) (STEP|mark)$"
# The steps, in the order the program makes them: STEP n starts step n (records/intf.txt's head).
INTF_STEPS = ("quick", "mid", "long", "NULL")
# Where intf.c leaves the lines it printed: VDP2 VRAM from 0x25E7FE00 (intf.c's TEST_LINES_*), in the dump.
INTF_LINES_OFFSET = 0x7FE00
INTF_LINES_BYTES = 256
# The record's native (1129befd) raised the V-blank-out's interrupt with line 0, 66,612 cycles after the V-blank-in
# (39 lines). The console raises it in the blank's last line: a handler reads VCNT 511 there (#604), and the native does
# since cheviman/saturn-chevoz#297: 64,904, a line sooner (1,708 cycles, system clock 26.8741 MHz, 263 lines a field).
# So a function that ended before the record's V-blank-out by less than a line ends past today's, SGL's own too (64,908
# in intf_f1_6400), and is another run. Each mid or long function longer than a line lasts a line less here, and ends
# as far from the V-blank-out as the record's (#551). //? The record taken again on such a native, on the spec side.
INTF_RECORD_EARLIER = 1708
# intf_f1_6400's margin (#804): the run whose mid step's function ends nearest the V-blank-out (the record: +297 to
# its start, +66612 to the V-blank-out).
INTF_MARGIN_RUN = "intf_f1_6400"
# The frames --events covers: the program reaches main near frame 855 and its mid step started at frame 688
# on the native (15-12-2026, with the ODE); the window takes the whole program with room on both sides.
INTF_MARGIN_FRAMES = (780, 1080)
# The least margin, in master cycles: about three times the most a code move alone took from it, 107 (114 to 7, a
# variant of callback_set with the same work, sdk01-r6's s06 session on 61aa7bf7).
INTF_MARGIN_MIN = 300
# The most the median start may be, in master cycles (#1001). On intf_f1_6400 the handler that set the registers'
# transfer up whole every field gave 1,566 to 1,876, its median 1,637; one that keeps the transfer's tables and doesn't
# fetch the steps a field doesn't have, 845 to 1,285, its median 949. The record's SGL is 297: docs/decisions.md says
# what the rest is.
INTF_START_MAX = 1100
# A frame belongs to the mid step when its function's first call, start mark to end mark, lasts the record's mid
# length within this share: the quick and long steps' calls are far shorter in this run.
INTF_MID_SHARE = 0.01
# chevoz_headless --events lines: an interrupt (l= level, v= vector) or a register access (a= address, v= value),
# m= the PC, mc= the master's cycle.
EVENT_LINE = re.compile(r"^ev (\S+) (?:l=(\d+) v=(\w+)|a=(\w+) v=(\w+)) m=(\w+) mc=(\d+)")
# The V-blank-in's and V-blank-out's vectors (SCU interrupts 0 and 1, vectors 40H and 41H, as Janus's scu/ic.h and
# vdp_frame.py), the VER mark and the IST register (records/intf.txt's head).
VECTOR_VBLANK_IN = "40"
VECTOR_VBLANK_OUT = "41"
ADDR_VER = "05fe00c8"
ADDR_IST = "05fe00a4"

# The field's length (#269): the system clocks (SMPC User's Manual ST-169-R1, Table 1.1, NTSC) and the cycles a field
# takes in each family, measured on the console (sdk/tests/field_length, #197), and --audio's rate (the native's
# help: a 32-bit float stereo WAV at 44,100 Hz).
CLOCK_320_HZ = 26874100
CLOCK_352_HZ = 28636400
FIELD_CYCLES_320 = 449204
FIELD_CYCLES_352 = 478660
AUDIO_HZ = 44100
AUDIO_FRAME_BYTES = 8
# One field's samples at NTSC's field rate, in each family on its own clock (737.1 both).
FIELD_SAMPLES = AUDIO_HZ * FIELD_CYCLES_320 / CLOCK_320_HZ
FIELD_SAMPLES_352 = AUDIO_HZ * FIELD_CYCLES_352 / CLOCK_352_HZ
# The second run's frame: the fields from FRAMES to it are compared, all of them well after slInitSystem.
AUDIO_LATE_FRAMES = 1680
# A tenth of a field over the 300: the two families' fields differ by half a sample there, the field's boundaries
# fall on a sample either way, and the 352 family on the 320 mode's clock gains 48 samples in every field.
FIELD_TOLERANCE = FIELD_SAMPLES / 10
# The runs compared: the 352 family (m704) against the 320 one (m224).
AUDIO_RUNS = ("224", "704")
# The runs in the 352 family, which changes the clock: VRAM is not retained (ST-169-R1, CKCHG352 p.30).
CLOCK_352_RUNS = ("m704",)

# The clock change's order (#514): system.md's sentences, checked there word for word, and the order they give, in
# COMREG writes from the mark before slInitSystem: (whose code, command). The commands' codes are ST-169-R1's
# Table 2.2 (Janus's smpc/smc.h): RESDISA 1A, CKCHG352 0E, MSHON 00, RESENAB 19, SSHOFF 03, SSHON 02.
ORDER_SAID = (
	"changes the system clock to the 352 mode's first, before its own code writes any chip register",
	"the boot ROM's code: RESDISA (at 197); then the SCU's AIACK and AREF written with 0, and CKCHG352 (at 14290);",
	"the boot ROM's code again: 00, MSHON in Table 2.2",
	"code the BIOS keeps in low work RAM (below the program's 0x06004000): IMS FFFFFFFF, IST FFFFFFFF, then RESENAB",
	"Its SMPC commands are m224's: RESENAB, SSHOFF, SSHON and the three INTBACKs.",
)
SMC_NAMES = {0x1A: "RESDISA", 0x0E: "CKCHG352", 0x00: "MSHON", 0x19: "RESENAB", 0x03: "SSHOFF", 0x02: "SSHON",
	0x10: "INTBACK"}
BOOT_ROM, BIOS_CODE, PROGRAM = "the boot ROM's code", "the BIOS's code below the program", "the program's code"
ORDER = (
	(BOOT_ROM, "RESDISA"),
	(BOOT_ROM, "CKCHG352"),
	(BOOT_ROM, "MSHON"),
	(BIOS_CODE, "RESENAB"),
	(PROGRAM, "RESENAB"),
	(PROGRAM, "SSHOFF"),
	(PROGRAM, "SSHON"),
)
# Where each code is (system.md: "told by the region the program counter was in"), in the 27 bits the native's
# --events prints: the boot ROM's area runs up to the SMPC's registers at 00100000H (Janus's smpc/map.h, SMPC() at
# 20100000H through the cache), the BIOS keeps code in high work RAM below 06004000H, where the IP's first read address
# puts the program (make_ip.py's IP_1ST_READ_ADDR), and the program runs from there to the end of high work RAM
# (Janus's scu/map.h: HWRAM at 06000000H, 1 MiB).
ADDRESS_BITS = 0x07FFFFFF
SMPC_BASE = 0x00100000
HWRAM_BASE = 0x06000000
PROGRAM_BASE = 0x06004000
HWRAM_END = 0x06100000
# The registers: COMREG, 01FH from the SMPC's base (Janus's smpc/map.h), and the mark, the SCU's VER (scu/map.h).
COMREG_ADDRESS = SMPC_BASE + 0x01F
MARK_ADDRESS = 0x05FE00C8
# The frames the --events window covers in m704: the program reaches main near frame 855 (sgl_math.py, SDK discs)
# and slInitSystem lasts some 14 fields with TV_704x480 (system.md: 6,213,083 master cycles, 8 V-blank-ins); the
# window's lines are read as they come. //? The start frame moves with the BIOS's boot of the disc: a mark that isn't
# in the window fails the part, it isn't missed.
ORDER_EVENTS_FROM = 780
ORDER_EVENTS_TO = 940
ORDER_RUN = "704"
# The first VDP2 write (#568): system.md's sentence, which gives TVMD's value in m704 and in m224. VDP2's registers
# are at 05F80000H in the 27 bits --events prints (Janus's scu/map.h: VDP2() at 25F80000H), TVMD the first of them
# (vdp2/map.h) and DISP its bit 15 (ST-058-R2 TVMD, p. 17); the V-blank-in is the master's vector 40H (the SCU's
# interrupt sources, Janus's scu/ic.h).
TVMD_SAID = re.compile(r"SGL's first write to a VDP2 register in the call is TVMD with the call's mode and DISP "
	r"\(bit 15\) at 0: ([0-9A-F]{4}) in m704, .*?; ([0-9A-F]{4}) in m224, .*? DISP comes on after a V-blank-in")
VDP2_REGS_BASE = 0x05F80000
VDP2_REGS_END = VDP2_REGS_BASE + 0x120
TVMD_OFFSET = 0x000
TVMD_DISP = 0x8000
VBLANK_IN_VECTOR = 0x40
TVMD_RUNS = ("224", "704")
# The frame's INTBACK (#486, #561): system.md's SMPC writes in a frame, read from its "One frame with nothing drawn";
# the SMPC's registers in --events' 27 bits (Janus's smpc/map.h: IREG(x) at 20100001H + 2x, COMREG at 2010001FH),
# INTBACK's code 10H (ST-169-R1 Table 2.2, Janus's smpc/smc.h), and the system manager's interrupt, vector 47H
# (Janus's scu/ic.h). The frames checked: as many as the record's last 6, and 2 more.
FRAME_SMPC_SAID = re.compile(r"^- at \d+: SMPC: (SMPC SF 01, SMPC IREG2 ([0-9A-F]{2}), SMPC IREG1 ([0-9A-F]{2}), "
	r"SMPC IREG0 ([0-9A-F]{2}), SMPC COMREG 10)$", re.M)
IREG_ADDRESSES = {SMPC_BASE + 0x01 + 2 * k: k for k in range(3)}
SMC_INTBACK = 0x10
# IREG0's bit 0 in INTBACK: the SMPC's status too (ST-169-R1 figure 3.9).
SMC_INTBACK_STATUS = 0x01
# Every SMPC register a frame and slInitSystem's call write (#486), by its offset (Janus's smpc/map.h), and system.md's
# line of the call: each write "SMPC <register> <value>", in the order made.
SMPC_REGISTERS = {
	0x01: "IREG0", 0x03: "IREG1", 0x05: "IREG2", 0x07: "IREG3", 0x09: "IREG4", 0x0B: "IREG5", 0x0D: "IREG6", 0x1F: "COMREG",
	0x63: "SF", 0x75: "PDR1", 0x77: "PDR2", 0x79: "DDR1", 0x7B: "DDR2", 0x7D: "IOSEL", 0x7F: "EXLE",
}
CALL_SMPC_SAID = re.compile(r"^- SMPC: (SMPC DDR1 00, .*)$", re.M)
SYSTEM_MANAGER_VECTOR = 0x47
# The frame's INTBACK with slIntFunction's function set (#835): the runs, and the classes of the function's end each
# must have. In master cycles from the V-blank-in: INTF_HOLD is 300 us (ST-169-R1 p.56) at CLOCK_320_HZ,
# INTF_VBLANK_OUT the V-blank-out in TV_320x224 (INTF_RECORD_EARLIER, above), INTF_SEND Janus's time for the
# send itself (INTBACK_SEND_US, smpc_peripheral.c): a function that ends that near the V-blank-out is "edge".
INTF_INTBACK_RUNS = {"intf_f1_6400": ("short", "late"), "intf_f1_6800": ("short", "past")}
INTF_HOLD = 300 * CLOCK_320_HZ // 1000000
INTF_VBLANK_OUT = 66612 - INTF_RECORD_EARLIER
INTF_SEND = 50 * CLOCK_320_HZ // 1000000
FRAME_INTBACKS = 8
FRAME_RUN = "224"

MODES = (
	("224", "m224"),
	("240", "m240tex"),
	("256", "m256"),
	("704", "m704"),
)

VDP2_VRAM_BASE = 0x25E00000
CROM_BASE = 0x25F00000
VDP1_VRAM_BASE = 0x25C00000

CMD_FIELDS = (
	"CMDCTRL",
	"CMDLINK",
	"CMDPMOD",
	"CMDCOLR",
	"CMDSRCA",
	"CMDSIZE",
	"CMDXA",
	"CMDYA",
	"CMDXB",
	"CMDYB",
	"CMDXC",
	"CMDYC",
	"CMDXD",
	"CMDYD",
	"CMDGRDA",
)

# A command table is 16 words, 32 bytes (ST-013-R3 chapter 6): the 15 above and a last one system.md doesn't give.
TABLE_WORDS = 16
TABLE_COUNT = 4

# The words of each table slInitSystem writes are read from system.md ("VDP1 VRAM", "Which of those words SGL
# writes", #350) when the script starts, into TABLE_WRITTEN; the others keep what was in VDP1 VRAM, every table's
# 16th word among them.
WRITTEN_HEAD = "- slInitSystem writes these, and no other word"
TABLE_BYTES = 2 * TABLE_WORDS
TABLE_WRITTEN = None
# Table 3 is END: its CMDCTRL is the value system.md gives, and of the seven longwords after it, two are the addresses
# of program variables system.md names (read into END_ADDRESSES: their byte offset in VDP1 VRAM and the variable),
# and the rest are addresses of SGL's own link, which a verdict doesn't compare (spec/README.md, "Asking for a
# verdict", #412): only that they are written.
END_TABLE = 3
END_ADDRESSES = None
# The symbols' prefix in an SH ELF (GCC's __USER_LABEL_PREFIX__ for sh-elf).
SYMBOL_PREFIX = "_"


def read_written(system_md_path):
	"""TABLE_WRITTEN and END_ADDRESSES from system.md: for each table, the fields slInitSystem writes, each line's byte
	ranges checked against its fields; and the two longwords after END that are a program's variables."""
	global TABLE_WRITTEN, END_ADDRESSES
	text = Path(system_md_path).read_text(encoding="utf-8")
	sec = text[text.index("### VDP1 VRAM"):text.index("### VDP2 VRAM")]
	found = {}
	for k, names, ranges in re.findall(r"\n  - table (\d): ([^\n(]+?) \(([^)]+)\)[;.]", sec[sec.index(WRITTEN_HEAD):]):
		span = re.fullmatch(r"its (\d+) words, (CMD[A-Z]+) to (CMD[A-Z]+)", names.strip())
		if span:
			fields = CMD_FIELDS[CMD_FIELDS.index(span.group(2)):CMD_FIELDS.index(span.group(3)) + 1]
			if len(fields) != int(span.group(1)):
				raise ValueError(f"table {k}: {names} isn't {span.group(1)} words")
		else:
			fields = tuple(names.strip().split(", "))
		got = set()
		for r in ranges.split(", "):
			a, b = (int(x, 16) for x in r.split("-"))
			got |= set(range(a, b + 1))
		want = {int(k) * TABLE_BYTES + 2 * CMD_FIELDS.index(f) + i for f in fields for i in range(2)}
		if got != want:
			raise ValueError(f"table {k}: the fields {names} aren't the bytes ({ranges})")
		found[int(k)] = tuple(fields)
	if sorted(found) != list(range(TABLE_COUNT)):
		raise ValueError(f"the list of the words slInitSystem writes has tables {sorted(found)}")
	TABLE_WRITTEN = tuple(found[k] for k in range(TABLE_COUNT))
	m = re.search(r"The ones at 0x([0-9A-F]+) and 0x([0-9A-F]+) are the addresses of the program's `(\w+)` and "
		r"`(\w+)` variables", sec)
	if not m:
		raise ValueError("system.md names no program variables after END")
	END_ADDRESSES = ((int(m.group(1), 16), m.group(3)), (int(m.group(2), 16), m.group(4)))


def written(table, word):
	return word < len(CMD_FIELDS) and CMD_FIELDS[word] in TABLE_WRITTEN[table]


def elf_symbols(path, names):
	"""The addresses of the named symbols in a 32-bit big-endian ELF (the SH-2's), from its symbol table."""
	data = Path(path).read_bytes()
	if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 2:
		raise ValueError(f"{path}: not a 32-bit big-endian ELF")
	def u(fmt_size, at):
		return int.from_bytes(data[at:at + fmt_size], "big")
	shoff, shentsize, shnum = u(4, 0x20), u(2, 0x2E), u(2, 0x30)
	sections = [(u(4, shoff + i * shentsize + 4), u(4, shoff + i * shentsize + 16), u(4, shoff + i * shentsize + 20),
		u(4, shoff + i * shentsize + 24), u(4, shoff + i * shentsize + 36)) for i in range(shnum)]
	found = {}
	for kind, offset, size, link, entsize in sections:
		if kind != 2:		# SHT_SYMTAB
			continue
		strtab = sections[link][1]
		for at in range(offset, offset + size, entsize):
			name_at = strtab + u(4, at)
			name = data[name_at:data.index(b"\0", name_at)].decode("ascii", "replace")
			if name in names:
				found[name] = u(4, at + 4)
	missing = [n for n in names if n not in found]
	if missing:
		raise ValueError(f"{path}: no symbol {', '.join(missing)}")
	return found


def end_expected(elf):
	"""{word index of table 3: value} for the longwords after END that system.md names, from the disc's ELF."""
	names = [SYMBOL_PREFIX + name for _at, name in END_ADDRESSES]
	symbols = elf_symbols(elf, names)
	out = {}
	for (at, name), symbol in zip(END_ADDRESSES, names):
		w = (at - END_TABLE * TABLE_BYTES) // 2
		out[w] = symbols[symbol] >> 16
		out[w + 1] = symbols[symbol] & 0xFFFF
	return out


def left_words():
	"""(table, word) of the words, among the 15 a table system.md gives, that slInitSystem leaves."""
	return [(t, w) for t in range(TABLE_COUNT) for w in range(len(CMD_FIELDS)) if not written(t, w)]


# The fill disc's mark (main.c, TEST_FILL_*): the 64 words of the four tables, word k holding FILL_MARK | k.
FILL_MARK = 0xA500


def register_offsets(map_h_path):
	offsets = {}
	for line in Path(map_h_path).read_text(encoding="utf-8").splitlines():
		m = re.match(r"#define\s+(\w+)\s+(0x[0-9A-Fa-f]+)", line)
		if m:
			offsets[m.group(1)] = int(m.group(2), 16)
	return offsets


def expected_state(system_md_path, map_h_path, run):
	text = Path(system_md_path).read_text(encoding="utf-8")
	lines = text.splitlines()
	start = None
	for i, line in enumerate(lines):
		if line.startswith("## The state slInitSystem"):
			start = i
			break
	if start is None:
		raise ValueError("section not found")
	end = len(lines)
	for i in range(start + 1, len(lines)):
		if lines[i].startswith("## "):
			end = i
			break
	section = "\n".join(lines[start:end])

	offsets = register_offsets(map_h_path)
	inverted = {v: k for k, v in offsets.items()}

	regs = {}
	sec_start = section.index("### VDP2 registers")
	sec_end = section.index("Right after slInitSystem")
	sec = section[sec_start:sec_end]
	for line in sec.splitlines():
		for m in re.finditer(r"(\w+)\s+([0-9A-Fa-f]{4})\*?", line):
			name = m.group(1)
			if name in ("HCNT", "VCNT", "TVSTAT"):
				continue
			if name in offsets:
				regs[offsets[name]] = int(m.group(2), 16)

	if run != "m224":
		m = re.search(rf"With slInitSystem\(.*\) \({re.escape(run)}\), the registers that differ from m224: (.*)", section)
		if m:
			for rm in re.finditer(r"(\w+)\s+([0-9A-Fa-f]{4})", m.group(1)):
				name = rm.group(1)
				if name in offsets:
					regs[offsets[name]] = int(rm.group(2), 16)

	tables = []
	sec_start = section.index("### VDP1 VRAM")
	sec_end = section.index("### VDP2 VRAM")
	sec = section[sec_start:sec_end]
	for k in range(4):
		# The table's name, then its words up to the line's end: table 3's line goes on past END's word with prose.
		m = re.search(rf"- table {k} \(0x[0-9A-Fa-f]+\): [^:\n]+: (.*)", sec)
		if m:
			vals = []
			for field in CMD_FIELDS:
				fm = re.search(rf"{field}\s+([0-9A-Fa-f]{{4}})", m.group(1))
				if fm:
					vals.append(int(fm.group(1), 16))
				else:
					vals.append(0)
			tables.append(vals)
		else:
			tables.append([0] * 15)

	if run != "m224":
		m = re.search(rf"- {re.escape(run)}: (.*)", sec)
		if m:
			last_table = None
			for part in m.group(1).split("; "):
				tm = re.match(r"table (\d+): (.*)", part)
				if tm:
					last_table = int(tm.group(1))
					fields = tm.group(2)
				else:
					fields = part
				if last_table is not None:
					for fm in re.finditer(r"(\w+) [0-9A-Fa-f]{4} to ([0-9A-Fa-f]{4})", fields):
						field = fm.group(1)
						if field in CMD_FIELDS:
							idx = CMD_FIELDS.index(field)
							tables[last_table][idx] = int(fm.group(2), 16)

	grey = (0, 0)
	m = re.search(r"group k holding k times ([0-9A-Fa-f]{4}) \(k = 0 to (\d+)", sec)
	if m:
		grey = (int(m.group(1), 16), int(m.group(2)) + 1)

	cram = cram_rule(section)

	vram = []
	sgl_data = []
	sec_start = section.index("### VDP2 VRAM")
	sec_end = section.index("### Color RAM")
	sec = section[sec_start:sec_end]
	for line in sec.splitlines():
		if line.startswith("- 0x25E"):
			m = re.match(r"- (0x25E[0-9A-Fa-f]{5})-(0x25E[0-9A-Fa-f]{5}), (\d+) bytes", line)
			if m:
				start_addr = int(m.group(1), 16)
				size = int(m.group(3))
				offset = start_addr - VDP2_VRAM_BASE
				if "SHA-256" in line or "the same bytes as" in line:
					sgl_data.append((offset, size))
				else:
					data = bytearray(size)
					for rm in re.finditer(r"\+([0-9A-Fa-f]{2}) ([0-9A-Fa-f]{32})", line):
						row_off = int(rm.group(1), 16)
						row_data = bytes.fromhex(rm.group(2))
						if row_off < size:
							data[row_off:row_off + len(row_data)] = row_data
					vram.append((offset, bytes(data)))

	if run != "m224":
		m = re.search(rf"- {re.escape(run)}: (.*)", sec)
		if m:
			for rm in re.finditer(r"(0x25E[0-9A-Fa-f]{5}): ([0-9A-Fa-f]+) to ([0-9A-Fa-f]+)", m.group(1)):
				addr = int(rm.group(1), 16)
				new_val = rm.group(3)
				new_bytes = bytes.fromhex(new_val)
				offset = addr - VDP2_VRAM_BASE
				found = False
				for i, (v_off, v_data) in enumerate(vram):
					if v_off <= offset < v_off + len(v_data):
						rel = offset - v_off
						new_data = bytearray(v_data)
						new_data[rel:rel + len(new_bytes)] = new_bytes
						vram[i] = (v_off, bytes(new_data))
						found = True
						break
				if not found:
					vram.append((offset, new_bytes))

	return {
		"regs": regs,
		"tables": tables,
		"grey": grey,
		"cram": cram,
		"vram": vram,
		"sgl_data": sgl_data,
	}


def table_expected(table, word, tables, end_words):
	"""What a written word must hold: system.md's value, or for table 3 past END a variable's address from the ELF;
	None for the longwords of SGL's link, which aren't compared."""
	if table != END_TABLE or word == 0:
		return tables[table][word]
	return end_words.get(word)


# system.md's color RAM rule (#412): white, a grey of one level in each of blue, green and red, a row of blues with
# green and red 0, white; each word RGB 5:5:5 with bit 15 (ST-058-R2, color RAM modes 0 and 1).
CRAM_RULE = (r"slInitSystem wrote color RAM only at 0x([0-9A-F]+), (\d+) bytes, the (\d+) words after the first one: "
	r"([0-9A-F]{4}); a grey, bit (\d+) and (\d+) in each of blue \(bits 14 to 10\), green \(bits 9 to 5\) and red "
	r"\(bits 4 to 0\); (\d+) blues, bit (\d+) and blue (\d+), (\d+), (\d+) and so on up to (\d+), green and red 0; "
	r"([0-9A-F]{4})\.")
CRAM_BLUE_SHIFT = 10
CRAM_GREEN_SHIFT = 5


def cram_rule(section):
	"""(offset in color RAM, bytes) of the words system.md's rule makes."""
	m = re.search(CRAM_RULE, section)
	if not m:
		raise ValueError("system.md's color RAM rule can't be read")
	address, size, count = int(m.group(1), 16), int(m.group(2)), int(m.group(3))
	first, grey_bit, level, blues, blue_bit, b0, b1, b2, last_blue, last = (m.group(k) for k in range(4, 14))
	level = int(level)
	grey = (1 << int(grey_bit)) | (level << CRAM_BLUE_SHIFT) | (level << CRAM_GREEN_SHIFT) | level
	step = int(b1) - int(b0)
	levels = list(range(int(b0), int(last_blue) + 1, step))
	if int(b2) - int(b1) != step or len(levels) != int(blues):
		raise ValueError("system.md's blues aren't a row of one step")
	words = [int(first, 16), grey] + [(1 << int(blue_bit)) | (b << CRAM_BLUE_SHIFT) for b in levels] + [int(last, 16)]
	if len(words) != count or 2 * count != size:
		raise ValueError(f"the color RAM rule makes {len(words)} words, system.md says {count}")
	return address - CROM_BASE, b"".join(w.to_bytes(2, "big") for w in words)


def compare(dump_dir, expected, cells, end_words):
	results = []
	dump_dir = Path(dump_dir)

	vdp2_regs = (dump_dir / "vdp2-regs.bin").read_bytes()
	offsets = expected.get("_offsets", {})
	inverted = {v: k for k, v in offsets.items()}
	diffs = []
	for offset, val in sorted(expected["regs"].items()):
		if offset + 1 < len(vdp2_regs):
			got = (vdp2_regs[offset] << 8) | vdp2_regs[offset + 1]
			if got != val:
				name = inverted.get(offset, "???")
				diffs.append(f"{name} {got:04X} where system.md has {val:04X}")
		if len(diffs) >= 8:
			break
	if diffs:
		results.append(("VDP2 registers", "DIFF", "; ".join(diffs)))
	else:
		results.append(("VDP2 registers", "ok", ""))

	# Only the words slInitSystem writes (TABLE_WRITTEN, #319, #350): the others hold what was there, which the BIOS's
	# bytes check below compares with pre's.
	vdp1_vram = (dump_dir / "vdp1-vram.bin").read_bytes()
	for k in range(TABLE_COUNT):
		base = TABLE_BYTES * k
		diffs = []
		compared = 0
		for i, field in enumerate(CMD_FIELDS):
			exp = table_expected(k, i, expected["tables"], end_words) if written(k, i) else None
			if exp is None:
				continue
			compared += 1
			got = (vdp1_vram[base + 2 * i] << 8) | vdp1_vram[base + 2 * i + 1]
			if got != exp:
				diffs.append(f"{field} {got:04X} where it must be {exp:04X}")
		if diffs:
			results.append((f"VDP1 table {k}", "DIFF", "; ".join(diffs)))
		else:
			results.append((f"VDP1 table {k}", "ok", f"{compared} words"))

	step, count = expected["grey"]
	diffs = []
	for k in range(count):
		base = 0x7FF00 + 8 * k
		for i in range(4):
			got = (vdp1_vram[base + 2 * i] << 8) | vdp1_vram[base + 2 * i + 1]
			if got != k * step:
				diffs.append(f"group {k} word {i}: {got:04X} where system.md has {k * step:04X}")
				break
		if len(diffs) >= 8:
			break
	if diffs:
		results.append(("VDP1 grey ramp", "DIFF", "; ".join(diffs)))
	else:
		results.append(("VDP1 grey ramp", "ok", ""))

	cram = (dump_dir / "cram.bin").read_bytes()
	cram_off, cram_bytes = expected["cram"]
	got = cram[cram_off:cram_off + len(cram_bytes)]
	if got != cram_bytes:
		results.append(("color RAM", "DIFF", f"bytes at {cram_off:04X} differ"))
	else:
		results.append(("color RAM", "ok", f"{len(cram_bytes)} bytes at {cram_off:04X}"))

	vdp2_vram = (dump_dir / "vdp2-vram.bin").read_bytes()
	diffs = []
	for offset, data in expected["vram"]:
		got = vdp2_vram[offset:offset + len(data)]
		if got != data:
			diffs.append(f"region at {offset:05X} differs")
		if len(diffs) >= 8:
			break
	if diffs:
		results.append(("VDP2 VRAM regions", "DIFF", "; ".join(diffs)))
	else:
		results.append(("VDP2 VRAM regions", "ok", ""))

	region_ranges = [(off, off + len(data)) for off, data in expected["vram"]]
	sgl_ranges = [(off, off + size) for off, size in expected["sgl_data"]]
	all_regions = region_ranges + sgl_ranges
	non_zero = []
	for i in range(len(vdp2_vram)):
		if vdp2_vram[i] != 0:
			in_region = False
			for start, end in all_regions:
				if start <= i < end:
					in_region = True
					break
			if not in_region:
				non_zero.append(i)
		if len(non_zero) >= 4:
			break
	if non_zero:
		results.append(("VDP2 VRAM elsewhere", "DIFF", f"{len(non_zero)}+ non-zero bytes, first at {[hex(x) for x in non_zero]}"))
	else:
		results.append(("VDP2 VRAM elsewhere", "ok", ""))

	# SGL's own data, which system.md gives only by hash: libsgl's own cells in each region (#362).
	diffs = []
	for off, size in expected["sgl_data"]:
		if size != len(cells):
			diffs.append(f"region at {off:05X} is {size} bytes in system.md, the block {len(cells)}")
			continue
		got = vdp2_vram[off:off + size]
		if got != cells:
			count = sum(1 for a, b in zip(got, cells) if a != b)
			diffs.append(f"region at {off:05X}: {count} bytes differ from cells.bin")
	if not expected["sgl_data"]:
		diffs.append("system.md gives no region by hash")
	if diffs:
		results.append(("VDP2 VRAM cells", "DIFF", "; ".join(diffs)))
	else:
		results.append(("VDP2 VRAM cells", "ok", f"{len(expected['sgl_data'])} regions hold cells.bin"))

	return results


def bios_hashes(system_md_path):
	"""The SHA-256 prefixes system.md gives for what the BIOS left: VDP1 VRAM before slInitSystem (pre224) and
	in m224, color RAM in m224 (the other resolutions leave the same)."""
	text = Path(system_md_path).read_text(encoding="utf-8")
	hashes = {}
	m = re.search(r"SHA-256 of the whole 512 KB ([0-9a-f]+)\.\.\. before, ([0-9a-f]+)\.\.\. in m224", text)
	if m:
		hashes["vdp1-vram pre224"] = m.group(1)
		hashes["vdp1-vram m224"] = m.group(2)
	m = re.search(r"SHA-256 of the 4 KB ([0-9a-f]+)\.\.\. in m224", text)
	if m:
		hashes["cram m224"] = m.group(1)
	return hashes


def differing_runs(a, b, skip=()):
	"""The offsets where a and b differ, outside the [start, end) ranges in skip: (count, first offsets)."""
	count = 0
	first = []
	for i in range(min(len(a), len(b))):
		if a[i] != b[i] and not any(start <= i < end for start, end in skip):
			count += 1
			if len(first) < 4:
				first.append(i)
	return count, first


# What slInitSystem writes in VDP1 VRAM and color RAM (system.md): the command tables' words it writes
# (TABLE_WRITTEN, #319), the grey ramp at 0x7FF00, and color RAM's 30 bytes at 0x002. The rest is what the BIOS left.
def vdp1_sgl_writes():
	return tuple((2 * (TABLE_WORDS * t + w), 2 * (TABLE_WORDS * t + w) + 2)
		for t in range(TABLE_COUNT) for w in range(TABLE_WORDS) if written(t, w)) + ((0x7FF00, 0x80000),)


CRAM_SGL_WRITES = ((0x002, 0x020),)

def with_record(vdp1, tables):
	"""VDP1 VRAM with system.md's values put in the words slInitSystem leaves, and how many bytes that changed."""
	data = bytearray(vdp1)
	count = 0
	for t, w in left_words():
		at = 2 * (TABLE_WORDS * t + w)
		word = tables[t][w].to_bytes(2, "big")
		count += sum(1 for i in range(2) if data[at + i] != word[i])
		data[at:at + 2] = word
	return bytes(data), count


def start_registers(system_md_path):
	"""SR and GBR at main as system.md gives them (\"What SGL's start does before main\")."""
	text = Path(system_md_path).read_text(encoding="utf-8")
	regs = {}
	m = re.search(r"SR: [0-9A-F]{8} before, ([0-9A-F]{8}) at main", text)
	if m:
		regs["SR"] = int(m.group(1), 16)
	m = re.search(r"GBR: [0-9A-F]{8} before, ([0-9A-F]{8}) at main", text)
	if m:
		regs["GBR"] = int(m.group(1), 16)
	return regs


# The start disc's probe (main.c, SGL_SYSTEM_START): SR, GBR, the thread-local variable and its address, four
# big-endian words at VDP2 VRAM's last 16 bytes; the variable's initializer is main.c's TEST_TLS_VALUE.
PROBE_OFFSET = 0x7FFF0
PROBE_TLS_VALUE = 0x1234ABCD

# The memories the judge compares (spec/README.md, "Asking for a verdict"), as the native's --dump names them.
JUDGED = ("vdp1-vram.bin", "vdp2-vram.bin", "cram.bin", "sound-ram.bin")


def wav_samples(path):
	# The sample frames of --audio's WAV: its data chunk's size over one frame's bytes (two 32-bit floats).
	if not path.is_file():
		return None
	data = path.read_bytes()
	if data[0:4] != b"RIFF" or data[8:12] != b"WAVE":
		return None
	at = 12
	while at + 8 <= len(data):
		size = int.from_bytes(data[at + 4:at + 8], "little")
		if data[at:at + 4] == b"data":
			return size // AUDIO_FRAME_BYTES
		at += 8 + size + (size & 1)
	return None


def code_of(pc):
	"""Whose code a master program counter is in (ORDER's names), or None for anywhere else."""
	pc &= ADDRESS_BITS
	if pc < SMPC_BASE:
		return BOOT_ROM
	if HWRAM_BASE <= pc < PROGRAM_BASE:
		return BIOS_CODE
	if PROGRAM_BASE <= pc < HWRAM_END:
		return PROGRAM
	return None


def clock_order(run, cue, out):
	"""m704's chip writes from the mark before slInitSystem (#514), from the native's --events: the COMREG writes in
	order as (whose code, command name, master cycles from the mark), up to len(ORDER) of them, and the program's
	chip writes before the first COMREG write, as (address, value). None when the mark isn't in the window."""
	out.mkdir(parents=True, exist_ok=True)
	cmd = [str(run.path), str(cue), str(ORDER_EVENTS_TO), run.bios, f"--events={ORDER_EVENTS_FROM}-{ORDER_EVENTS_TO}"]
	access = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) m=([0-9a-f]+) mc=(\d+)")
	mark = None
	commands, before = [], []
	with open(out / "stderr.txt", "w", encoding="utf-8") as err:
		proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=err, text=True, cwd=out)
		for line in proc.stdout:
			if len(commands) >= len(ORDER) or not line.startswith("ev "):
				continue
			m = access.match(line)
			if m is None:
				continue
			kind, address, value, pc, mc = m.group(1), int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16), \
				int(m.group(5))
			if mark is None:
				if kind == "r" and address == MARK_ADDRESS and code_of(pc) == PROGRAM:
					mark = mc
				continue
			if kind != "w":
				continue
			if address == COMREG_ADDRESS:
				commands.append((code_of(pc), SMC_NAMES.get(value & 0xFF, f"{value & 0xFF:02X}"), mc - mark))
			elif not commands and code_of(pc) == PROGRAM:
				before.append((address, value))
		code = proc.wait()
	if code != 0:
		raise RuntimeError(f"the emulator exited {code}: see {out / 'stderr.txt'}")
	if mark is None:
		return None
	return commands, before


def first_tvmd(run, cue, out):
	"""The program's VDP2 register writes and the V-blank-ins from the mark before slInitSystem (#568), from the
	native's --events over the clock order's window, up to the program's first TVMD write with DISP 1: in order,
	("w", offset, value, cycles from the mark) and ("vblank-in", cycles from the mark). None when the mark isn't in
	the window."""
	out.mkdir(parents=True, exist_ok=True)
	cmd = [str(run.path), str(cue), str(ORDER_EVENTS_TO), run.bios, f"--events={ORDER_EVENTS_FROM}-{ORDER_EVENTS_TO}"]
	access = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) m=([0-9a-f]+) mc=(\d+)")
	interrupt = re.compile(r"ev \w+(?: l=\d+)? v=([0-9a-f]+) m=[0-9a-f]+ mc=(\d+)")
	mark = None
	events = []
	done = False
	with open(out / "stderr.txt", "w", encoding="utf-8") as err:
		proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=err, text=True, cwd=out)
		for line in proc.stdout:
			if not line.startswith("ev "):
				continue
			m = access.match(line)
			if m is not None:
				kind, address, value, pc, mc = m.group(1), int(m.group(2), 16), int(m.group(3), 16), \
					int(m.group(4), 16), int(m.group(5))
				if mark is None:
					if kind == "r" and address == MARK_ADDRESS and code_of(pc) == PROGRAM:
						mark = mc
					continue
				if kind == "w" and VDP2_REGS_BASE <= address < VDP2_REGS_END and code_of(pc) == PROGRAM:
					events.append(("w", address - VDP2_REGS_BASE, value, mc - mark))
					if address - VDP2_REGS_BASE == TVMD_OFFSET and (value & TVMD_DISP) != 0:
						done = True
						break
				continue
			m = interrupt.match(line)
			if m is not None and mark is not None and int(m.group(1), 16) == VBLANK_IN_VECTOR:
				events.append(("vblank-in", int(m.group(2)) - mark))
		if done:
			proc.kill()
		code = proc.wait()
	if not done and code != 0:
		raise RuntimeError(f"the emulator exited {code}: see {out / 'stderr.txt'}")
	if mark is None:
		return None
	return events


def tvmd_verdict(events, want):
	"""#568's order in first_tvmd's events, as (ok, line): the first VDP2 write is TVMD with want, DISP 0, and no
	V-blank-in comes before it; the first TVMD write with DISP 1 is want with DISP, after a V-blank-in that follows
	the first."""
	writes = [k for k, e in enumerate(events) if e[0] == "w"]
	if not writes:
		return False, "no VDP2 register write of the program's from the mark"
	first = writes[0]
	_, offset, value, mc = events[first]
	before = sum(1 for e in events[:first] if e[0] == "vblank-in")
	if offset != TVMD_OFFSET or value != want:
		return False, f"the first VDP2 write is {offset:03X} = {value:04X} (+{mc}), not TVMD = {want:04X}"
	if before:
		return False, f"TVMD = {want:04X} comes at +{mc}, after {before} V-blank-ins from the mark"
	on = next((k for k in writes if events[k][1] == TVMD_OFFSET and (events[k][2] & TVMD_DISP) != 0), None)
	if on is None:
		return False, f"TVMD = {want:04X} first (+{mc}), and DISP doesn't come on in the window"
	between = sum(1 for e in events[first:on] if e[0] == "vblank-in")
	_, _, on_value, on_mc = events[on]
	if on_value != (want | TVMD_DISP):
		return False, f"DISP comes on with TVMD = {on_value:04X} (+{on_mc}), not {want | TVMD_DISP:04X}"
	if between == 0:
		return False, f"DISP comes on at +{on_mc} with no V-blank-in after TVMD = {want:04X} (+{mc})"
	return True, (f"TVMD = {want:04X} the first VDP2 write, +{mc} master cycles from the mark, before any V-blank-in; "
		f"{on_value:04X} at +{on_mc}, after {between} V-blank-ins")


def frame_intbacks(run, cue, out):
	"""The frames after slInitSystem (#486, #561), from the native's --events over the clock order's window: what
	the program writes to the SCU's VER right after the second mark (slCheckIntBackSet's result), and for each of
	the first FRAME_INTBACKS whole frames after it, a list of its INTBACKs, each the IREG0 to IREG2 last written
	before it, and the count of system manager interrupts; and every SMPC write (#486), (register, value): the
	program's from the first mark to the first whole frame, and each frame's. None when the second mark isn't in the
	window."""
	out.mkdir(parents=True, exist_ok=True)
	cmd = [str(run.path), str(cue), str(ORDER_EVENTS_TO), run.bios, f"--events={ORDER_EVENTS_FROM}-{ORDER_EVENTS_TO}"]
	access = re.compile(r"ev ([rw])\d a=([0-9a-f]+) v=([0-9a-f]+) m=([0-9a-f]+) mc=(\d+)")
	interrupt = re.compile(r"ev irq(?: l=\d+)? v=([0-9a-f]+) m=[0-9a-f]+ mc=(\d+)")
	marks = 0
	checked = None
	ireg = [None, None, None]
	frames = []
	frame = None
	call_writes = []
	frames_writes = []
	writes = call_writes
	done = False
	with open(out / "stderr.txt", "w", encoding="utf-8") as err:
		proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=err, text=True, cwd=out)
		for line in proc.stdout:
			if not line.startswith("ev "):
				continue
			m = access.match(line)
			if m is not None:
				kind, address, value, pc = m.group(1), int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16)
				if address == MARK_ADDRESS and code_of(pc) == PROGRAM:
					if kind == "r":
						marks += 1
					elif marks == 2 and checked is None:
						checked = value
					continue
				if kind == "w" and marks and code_of(pc) == PROGRAM and address - SMPC_BASE in SMPC_REGISTERS:
					writes.append((SMPC_REGISTERS[address - SMPC_BASE], value & 0xFF))
				if kind == "w" and address in IREG_ADDRESSES:
					ireg[IREG_ADDRESSES[address]] = value & 0xFF
				elif kind == "w" and address == COMREG_ADDRESS and frame is not None and (value & 0xFF) == SMC_INTBACK:
					frame[0].append(tuple(ireg))
				continue
			m = interrupt.match(line)
			if m is None or marks < 2:
				continue
			vector = int(m.group(1), 16)
			if vector == VBLANK_IN_VECTOR:
				if frame is not None and not frames and frame[0] and (frame[0][0][0] & SMC_INTBACK_STATUS):
					# The call's own first INTBACK, with the status, goes out at the V-blank-in after libsgl's
					# returns: SGL's call lasts 5 of them (system.md) and has it inside.
					call_writes += frames_writes.pop()
				elif frame is not None:
					frames.append(frame)
					if len(frames) >= FRAME_INTBACKS:
						done = True
						break
				frame = ([], 0)
				writes = []
				frames_writes.append(writes)
			elif vector == SYSTEM_MANAGER_VECTOR and frame is not None:
				frame = (frame[0], frame[1] + 1)
		if done:
			proc.kill()
		code = proc.wait()
	if not done and code != 0:
		raise RuntimeError(f"the emulator exited {code}: see {out / 'stderr.txt'}")
	if marks < 2:
		return None
	return checked, frames, call_writes, frames_writes


def smpc_said(line):
	"""system.md's "SMPC <register> <value>, ..." as a list of (register, value)."""
	return [(name, int(value, 16)) for name, value in re.findall(r"SMPC (\w+) ([0-9A-F]{2})(?=,|$)", line)]


def smpc_verdicts(call_writes, frames_writes, call_said, frame_said):
	"""#486's verdicts on every SMPC write, as a list of (ok, line): a frame has the record's and no other, whatever
	order the parameters go in; the call's ports before its first command, its commands before its first INTBACK, and
	that one's parameters and continue are the record's."""
	def shown(writes):
		return ", ".join(f"{name} {value:02X}" for name, value in writes) or "none"

	verdicts = []
	bad = [k for k, writes in enumerate(frames_writes) if sorted(writes) != sorted(frame_said)]
	if bad:
		verdicts.append((False, f"{len(bad)} of {len(frames_writes)} frames' SMPC writes aren't the record's "
			f"({shown(frame_said)}); frame {bad[0] + 1}: {shown(frames_writes[bad[0]])}"))
	else:
		verdicts.append((True, f"{len(frames_writes)} of {len(frames_writes)} frames: the record's SMPC writes and no "
			f"other ({shown(frame_said)})"))

	def parts(writes):
		"""The ports' writes before the first command, the commands before the first INTBACK, the first INTBACK's
		parameters by register, and IREG0's writes after it up to the next command: the continue."""
		first = next((k for k, (name, _v) in enumerate(writes) if name in ("SF", "COMREG")), len(writes))
		command = next((k for k, w in enumerate(writes) if w == ("COMREG", SMC_INTBACK)), len(writes))
		names = [value for name, value in writes[:command] if name == "COMREG"]
		iregs = {name: value for name, value in writes[:command] if name.startswith("IREG")}
		after = []
		for name, value in writes[command + 1:]:
			if name == "SF":
				break
			after.append((name, value))
		return writes[:first], names, iregs, after

	ours = parts(call_writes + [w for writes in frames_writes for w in writes])
	said = parts(call_said)
	texts = ("the ports before the first command: {}", "the commands before the first INTBACK: {}",
		"the first INTBACK's parameters: {}", "what follows it: {}")
	shows = (shown, lambda v: " ".join(f"{c:02X}" for c in v), lambda v: shown(sorted(v.items())), shown)
	for text, show, got, want in zip(texts, shows, ours, said):
		line = "slInitSystem's SMPC writes, " + text.format(show(got))
		verdicts.append((got == want, line if got == want else f"{line}; the record's {show(want)}"))
	return verdicts


def intback_verdicts(checked, frames, want):
	"""#486's and #561's verdicts on frame_intbacks' result, as a list of (ok, line): slCheckIntBackSet gave 1, and
	each of FRAME_INTBACKS frames has one INTBACK with want's IREG0 to IREG2 and a system manager interrupt."""
	verdicts = []
	if checked is None:
		verdicts.append((False, "slCheckIntBackSet's result isn't written after the mark"))
	else:
		verdicts.append((checked == 1, f"slCheckIntBackSet after slInitSystem: {checked:X} (1 wanted)"))
	shown = "IREG0 {:02X}, IREG1 {:02X}, IREG2 {:02X}".format(*want)
	if len(frames) < FRAME_INTBACKS:
		verdicts.append((False, f"{len(frames)} whole frames after the mark in the window, {FRAME_INTBACKS} wanted"))
		return verdicts
	bad = []
	for k, (intbacks, manager) in enumerate(frames):
		if len(intbacks) != 1 or intbacks[0] != tuple(want) or manager == 0:
			got = "; ".join("IREG0 {}, IREG1 {}, IREG2 {}".format(*(f"{v:02X}" if v is not None else "-" for v in i))
				for i in intbacks) or "no INTBACK"
			bad.append(f"frame {k + 1}: {got}, {manager} system manager interrupts")
	if bad:
		verdicts.append((False, f"{len(bad)} of {len(frames)} frames differ from INTBACK with {shown} and the system "
			f"manager's interrupt; {bad[0]}"))
	else:
		verdicts.append((True, f"{len(frames)} of {len(frames)} frames: INTBACK with {shown}, and the system manager's "
			f"interrupt"))
	return verdicts


def intf_length(cycles):
	"""A record's function length as this native needs it: INTF_RECORD_EARLIER says why (#551)."""
	return cycles - INTF_RECORD_EARLIER if cycles > INTF_RECORD_EARLIER else cycles


def read_intf(path):
	"""records/intf.txt's runs: [{name, frames, loops_mid, loops_long, printed, mid, long}], mid and long the lengths
	in master cycles of the step's function, from its first call's start mark to its end mark, as intf_length() gives
	it; a loop count the record never measured gives 0 (#547)."""
	runs, run, step, marks = [], None, 0, []
	for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
		m = re.match(INTF_HEAD, line)
		if m:
			run = {"name": m.group(1), "frames": int(m.group(2)), "loops_mid": int(m.group(3)),
				"loops_long": int(m.group(4)), "printed": None, "lengths": {}}
			runs.append(run)
			step, marks = 0, []
			continue
		if run is None:
			continue
		m = re.match(INTF_PRINTED, line)
		if m:
			run["printed"] = m.group(1).split(" | ")
			continue
		m = re.match(INTF_EVENT, line)
		if not m:
			continue
		if m.group(2) == "STEP":
			step, marks = step + 1, []
		elif step and len(marks) < 2:
			marks.append(int(m.group(1)))
			if len(marks) == 2 and INTF_STEPS[step - 1] not in run["lengths"]:
				run["lengths"][INTF_STEPS[step - 1]] = marks[1] - marks[0]
	if not runs or any(r["printed"] is None or "mid" not in r["lengths"] for r in runs):
		raise ValueError(f"{path.name}: a run without its printed line or its mid step's marks")
	measured = {}
	for r in runs:
		measured.setdefault(r["loops_mid"], r["lengths"]["mid"])
	for r in runs:
		r["mid"] = intf_length(r["lengths"]["mid"])
		r["long"] = intf_length(measured.get(r["loops_long"], 0))
	return runs


def write_intf_header(folder, runs):
	"""intf_runs.h, which sgl_system/intf.c includes: the record's runs, in the build folder only."""
	folder.mkdir(parents=True, exist_ok=True)
	lines = ["/* sgl_system.py's, from spec/sgl/records/intf.txt (#547): not in the repository. */",
		"typedef struct {", "\tint8_t frames;\t\t/* slInitSystem's third argument */",
		"\tuint32_t mid_cycles;\t/* the mid step's function, start mark to end mark, master cycles */",
		"\tuint32_t long_cycles;", "} intf_run_t;", "", "static const intf_run_t intf_runs[] = {"]
	lines += [f"\t{{ {r['frames']}, {r['mid']}, {r['long']} }},\t/* {r['name']} */" for r in runs]
	lines += ["};", ""]
	(folder / "intf_runs.h").write_text("\n".join(lines), encoding="utf-8", newline="\n")


def check_intf(run, dirs, base, runs):
	"""Each intf disc's printed lines against its run's in the record (#547). The number of runs that differ."""
	failed = 0
	for k, r in enumerate(runs):
		cue = dirs / f"sgl_system_intf_{k}.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			failed += 1
			continue
		out = base / f"dump_intf_{k}"
		out.mkdir(parents=True, exist_ok=True)
		p = subprocess.run([str(run.path), str(cue), str(FRAMES), run.bios, "--dump", str(out)],
			capture_output=True, text=True)
		vram = out / "vdp2-vram.bin"
		if p.returncode or not vram.is_file():
			print(f"FAIL {r['name']}: the emulator ended with code {p.returncode}\n{p.stderr[-1000:]}")
			failed += 1
			continue
		block = vram.read_bytes()[INTF_LINES_OFFSET:INTF_LINES_OFFSET + INTF_LINES_BYTES]
		text = block.split(b"\0", 1)[0].decode("ascii", "replace")
		got = [line for line in text.splitlines() if line]
		shown = " | ".join(got)
		if got != r["printed"]:
			failed += 1
			print(f"DIFF {r['name']} (mid {r['mid']} cycles, long {r['long']}): printed {shown}; the record's "
				f"{' | '.join(r['printed'])}")
		else:
			print(f"ok   {r['name']} (mid {r['mid']} cycles, long {r['long']}): {shown}")
	return failed


def intf_margins(lines, mid):
	"""The mid step's frames in --events lines: for each V-blank-in whose function's first call lasts mid cycles (within
	INTF_MID_SHARE), the cycles from the IST write after the call to the V-blank-out (#804)."""
	margins = []
	vbi, marks, ist = None, [], None
	for line in lines:
		m = EVENT_LINE.match(line)
		if not m:
			continue
		kind, _level, vector, addr, _value, _pc, mc = m.groups()
		mc = int(mc)
		if kind == "irq" and vector == VECTOR_VBLANK_IN:
			vbi, marks, ist = mc, [], None
		elif kind == "irq" and vector == VECTOR_VBLANK_OUT:
			if vbi is not None and len(marks) >= 2 and ist is not None and \
					abs((marks[1] - marks[0]) - mid) <= mid * INTF_MID_SHARE:
				margins.append(mc - ist)
			vbi = None
		elif vbi is not None and addr == ADDR_VER and kind.startswith("r"):
			marks.append(mc)
		elif vbi is not None and addr == ADDR_IST and kind.startswith("w") and len(marks) >= 2 and ist is None:
			ist = mc
	return margins


def intf_starts(lines):
	"""The cycles from each V-blank-in in --events lines to its function's start mark (#1001)."""
	starts, vbi = [], None
	for line in lines:
		m = EVENT_LINE.match(line)
		if not m:
			continue
		kind, _level, vector, addr, _value, _pc, mc = m.groups()
		if kind == "irq" and vector == VECTOR_VBLANK_IN:
			vbi = int(mc)
		elif vbi is not None and addr == ADDR_VER and kind.startswith("r"):
			starts.append(int(mc) - vbi)
			vbi = None
	return starts


def intf_intbacks(lines):
	"""The fields in which slIntFunction's function was called, in --events lines: for each V-blank-in whose function
	made its start and end marks, (end, [intbacks]), both in cycles from that V-blank-in: end the end mark's, intbacks
	every INTBACK (COMREG 10H) written before the next V-blank-in (#835)."""
	fields = []
	vbi, marks, intbacks = None, [], []
	for line in lines:
		m = EVENT_LINE.match(line)
		if not m:
			continue
		kind, _level, vector, addr, value, _pc, mc = m.groups()
		mc = int(mc)
		if kind == "irq":
			if vector == VECTOR_VBLANK_IN:
				if vbi is not None and len(marks) >= 2:
					fields.append((marks[1] - vbi, intbacks))
				vbi, marks, intbacks = mc, [], []
		elif vbi is None:
			continue
		elif addr == ADDR_VER and kind.startswith("r"):
			marks.append(mc)
		elif kind.startswith("w") and int(addr, 16) == COMREG_ADDRESS and int(value, 16) & 0xFF == SMC_INTBACK:
			intbacks.append(mc - vbi)
	return fields


def intf_intback_class(end):
	"""Where a function ended, from the V-blank-in: short (within the 300 us), late (before the V-blank-out), edge
	(in its last INTF_SEND) or past it."""
	if end < INTF_HOLD:
		return "short"
	if end < INTF_VBLANK_OUT - INTF_SEND:
		return "late"
	return "edge" if end < INTF_VBLANK_OUT else "past"


def check_intf_intback(run, dirs, runs):
	"""The frame's INTBACK with slIntFunction's function set (#835), on INTF_INTBACK_RUNS: one in every field whose
	function was called, in ST-169-R1's window where the function ended before the V-blank-out, after the V-blank-out
	where it ran past it. Returns the failed runs."""
	failed = 0
	for name, needed in INTF_INTBACK_RUNS.items():
		matches = [k for k, r in enumerate(runs) if r["name"] == name]
		if not matches:
			print(f"FAIL: records/intf.txt has no {name}")
			failed += 1
			continue
		first, last = INTF_MARGIN_FRAMES
		p = subprocess.run([str(run.path), str(dirs / f"sgl_system_intf_{matches[0]}.cue"), str(last), run.bios,
			f"--events={first}-{last}"], capture_output=True, text=True)
		if p.returncode:
			print(f"FAIL {name} INTBACK: the emulator ended with code {p.returncode}\n{p.stderr[-1000:]}")
			failed += 1
			continue
		fields = intf_intbacks(p.stdout.splitlines() + p.stderr.splitlines())
		ends = {kind: 0 for kind in ("short", "late", "edge", "past")}
		before = after = 0
		bad = []
		for end, intbacks in fields:
			kind = intf_intback_class(end)
			ends[kind] += 1
			shown = f"function ended at {end}, INTBACK at {', '.join(str(x) for x in intbacks) or 'none'}"
			if len(intbacks) != 1:
				bad.append(shown)
				continue
			at = intbacks[0]
			before += at < INTF_VBLANK_OUT
			after += at >= INTF_VBLANK_OUT
			if at < end or at < INTF_HOLD or (kind != "edge" and (at < INTF_VBLANK_OUT) != (kind != "past")):
				bad.append(shown)
		# intf_f1_6400's late fields may all end in the last INTF_SEND
		missing = [kind for kind in needed if not (ends[kind] or (kind == "late" and ends["edge"]))]
		verdict = "FAIL" if bad or missing else "ok  "
		print(f"{verdict} {name} INTBACK: {len(fields)} fields with the function (ended short {ends['short']}, before "
			f"the V-blank-out {ends['late']}, in its last 50 us {ends['edge']}, past it {ends['past']}); INTBACK before "
			f"the V-blank-out {before}, after it {after}" + (f"; no field ended {', '.join(missing)}" if missing else "") +
			(f"; {len(bad)} wrong, the first: {bad[0]}" if bad else ""))
		failed += bool(bad or missing)
	return failed


def check_intf_margin(run, dirs, runs):
	"""intf_f1_6400's least margin against INTF_MARGIN_MIN (#804) and its function's start against INTF_START_MAX
	(#1001): 1 when either fails, 0 when both hold."""
	matches = [k for k, r in enumerate(runs) if r["name"] == INTF_MARGIN_RUN]
	if not matches:
		print(f"FAIL: records/intf.txt has no {INTF_MARGIN_RUN}")
		return 1
	k = matches[0]
	cue = dirs / f"sgl_system_intf_{k}.cue"
	first, last = INTF_MARGIN_FRAMES
	p = subprocess.run([str(run.path), str(cue), str(last), run.bios, f"--events={first}-{last}"],
		capture_output=True, text=True)
	if p.returncode:
		print(f"FAIL {INTF_MARGIN_RUN} margin: the emulator ended with code {p.returncode}\n{p.stderr[-1000:]}")
		return 1
	events = p.stdout.splitlines() + p.stderr.splitlines()
	# There are as many marks as calls: with none, the margin below says so
	starts = sorted(intf_starts(events)) or [0]
	start = starts[len(starts) // 2]
	early = start <= INTF_START_MAX
	print(f"{'ok  ' if early else 'FAIL'} {INTF_MARGIN_RUN} start: the function {start} cycles after the V-blank-in, the "
		f"median of {len(starts)} fields (at most {INTF_START_MAX}; {starts[0]} to {starts[-1]})")
	margins = intf_margins(events, runs[k]["mid"])
	if not margins:
		print(f"FAIL {INTF_MARGIN_RUN} margin: no frame of frames {first}-{last} called a function of the mid "
			f"step's {runs[k]['mid']} cycles")
		return 1
	least = min(margins)
	verdict = "ok  " if least >= INTF_MARGIN_MIN else "FAIL"
	print(f"{verdict} {INTF_MARGIN_RUN} margin: {least} cycles from the IST write to the V-blank-out at the least "
		f"(at least {INTF_MARGIN_MIN}; the mid step's frames: {', '.join(str(x) for x in margins)})")
	return 0 if least >= INTF_MARGIN_MIN and early else 1


def main():
	parser = argparse.ArgumentParser(description="libsgl's base state test on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the discs from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	parser.add_argument("--control", choices=CONTROLS,
		help="build the discs as a control that must fail: twice, the block twice in the program; "
		"empty, the region at 0x25E60040 cleared after slInitSystem (#362); word, one table word more than system.md's "
		"written after slInitSystem (#319); whole, the table words libsgl leaves "
		"written after slInitSystem (#319); order, RESENAB sent before slInitSystem's clock change (#514); "
		"tvmd, TVMD 0000 written before slInitSystem, as Janus's kept start did before #568; "
		"intback, slIntBackCancel called after slInitSystem (#486, #561); "
		"smpc, a port's DDR1 01 before slInitSystem and a BREAK in every frame (#486); "
		"intf_once, slIntFunction's function called once less, intf_null, still called after NULL, and intf_ist, no IST write after it (#547)")
	parser.add_argument("--intf-only", action="store_true", help="only slIntFunction's part (#547)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("sgl_system.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_system.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("sgl_system.py: --dump is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	try:
		intf_runs = read_intf(INTF_RECORD)
	except (OSError, ValueError) as e:
		print(f"FAIL: records/intf.txt: {e}")
		return 1
	intf_only = args.intf_only or (args.control or "").startswith("intf_")

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sgl_system-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		if args.discs:
			dirs = Path(args.discs).resolve()
		else:
			build = Path(args.reference).resolve()
			cache = build / "CMakeCache.txt"
			if not cache.is_file():
				print(f"not found: {cache}")
				return 1
			entries = read_cache(cache)

			for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
				if not entries.get(name):
					print(f"FAIL: {name} not in CMakeCache.txt")
					return 1
			sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
			project = Path(__file__).resolve().parent / "sgl_system"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF",
				f"-DSGL_SYSTEM_CONTROL={args.control or ''}",
				f"-DSGL_SYSTEM_INTF_DIR={(base / 'intf').as_posix()}", f"-DSGL_SYSTEM_INTF_RUNS={len(intf_runs)}"]
			write_intf_header(base / "intf", intf_runs)
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")
			# The reference tree's Janus, built once per tree, unless these options change it (#622).
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1
			dirs = base / "build"

		system_md = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "system.md"
		map_h = Path(__file__).resolve().parent.parent / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp" / "vdp2" / "map.h"
		if not system_md.is_file():
			print(f"FAIL: {system_md} not found")
			return 1
		if not map_h.is_file():
			print(f"FAIL: {map_h} not found")
			return 1

		if not CELLS_BIN.is_file():
			print(f"FAIL: {CELLS_BIN} not found")
			return 1
		cells = CELLS_BIN.read_bytes()
		print(f"cells.bin: {len(cells)} bytes, SHA-256 {hashlib.sha256(cells).hexdigest()}")
		try:
			read_written(system_md)
		except ValueError as e:
			print(f"FAIL: system.md, \"Which of those words SGL writes\": {e}")
			return 1
		print("written: " + "; ".join(f"table {t} {len(f)} words" for t, f in enumerate(TABLE_WRITTEN)) +
			"; after END " + ", ".join(f"{at:#04x} {name}" for at, name in END_ADDRESSES))

		def end_words(suffix):
			"""The words after END that are the disc's own variables' addresses, from its ELF."""
			return end_expected(dirs / f"sgl_system_{suffix}.elf")

		def dump(suffix):
			cue = dirs / f"sgl_system_{suffix}.cue"
			if not cue.is_file():
				print(f"FAIL: {cue} not found")
				return None
			dump_folder = base / f"dump_{suffix}"
			dump_folder.mkdir(parents=True, exist_ok=True)
			cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--dump", str(dump_folder)]
			if suffix in AUDIO_RUNS:
				cmd += ["--audio", str(dump_folder / "audio.wav")]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode != 0:
				print(f"FAIL: {cue.name}: exit {r.returncode}\n{r.stderr[-2000:]}")
				return None
			return dump_folder

		failed = 0

		# slIntFunction (#547): what each run of records/intf.txt printed.
		print("== slIntFunction (records/intf.txt)")
		failed += check_intf(run, dirs, base, intf_runs)
		if not args.control:
			failed += check_intf_margin(run, dirs, intf_runs)
			failed += check_intf_intback(run, dirs, intf_runs)
		if intf_only:
			print(f"FAIL {failed} runs" if failed else "ok")
			return 1 if failed else 0

		# What the BIOS left (#269): bios stops at its first instruction with no start file, pre stops at main
		# after libsgl's start, which clears nothing (system.md, "What SGL's start does before main"), so the two
		# hold the same bytes in every memory the judge compares.
		bios_dump = dump("bios")
		pre_dump = dump("pre")
		if bios_dump is None or pre_dump is None:
			return 1
		print("== the start (pre against bios)")
		for name in JUDGED:
			count, first = differing_runs((bios_dump / name).read_bytes(), (pre_dump / name).read_bytes())
			if count:
				failed += 1
				print(f"DIFF {name}: {count} bytes differ from the BIOS's, first at {[hex(x) for x in first]}")
			else:
				print(f"ok   {name}")
		pre_vdp1 = (pre_dump / "vdp1-vram.bin").read_bytes()
		pre_cram = (pre_dump / "cram.bin").read_bytes()
		# The BIOS leaves VDP1 VRAM far from empty (system.md: 283873 non-zero bytes in pre224): a start that
		# clears it would leave the two equal and zero.
		non_zero = sum(1 for b in pre_vdp1 if b)
		if non_zero == 0:
			failed += 1
			print("DIFF vdp1-vram.bin: zero at main: the BIOS's bytes are gone")
		else:
			print(f"ok   vdp1-vram.bin: {non_zero} non-zero bytes at main")

		# What main sees (#269): SR and GBR as system.md gives them, and the thread-local block where GBR points, so
		# the variable holds its initializer.
		start_dump = dump("start")
		if start_dump is None:
			return 1
		print("== the start's registers (start)")
		vram = (start_dump / "vdp2-vram.bin").read_bytes()
		words = [int.from_bytes(vram[PROBE_OFFSET + 4 * k:PROBE_OFFSET + 4 * k + 4], "big") for k in range(4)]
		spec_regs = start_registers(system_md)
		for k, name in ((0, "SR"), (1, "GBR")):
			if name not in spec_regs:
				print(f"FAIL: system.md gives no {name} at main")
				return 1
			if words[k] != spec_regs[name]:
				failed += 1
				print(f"DIFF {name} at main {words[k]:08X} where system.md has {spec_regs[name]:08X}")
			else:
				print(f"ok   {name} at main {words[k]:08X}")
		if words[2] != PROBE_TLS_VALUE:
			failed += 1
			print(f"DIFF thread-local variable {words[2]:08X} where its initializer is {PROBE_TLS_VALUE:08X} "
				f"(at {words[3]:08X}, GBR {words[1]:08X})")
		else:
			print(f"ok   thread-local variable {words[2]:08X} at {words[3]:08X}")

		# The SHA-256 system.md gives for the BIOS's bytes: m224's VDP1 VRAM counts (measured equal, #269); color RAM's
		# and pre224's follow the IP (system.md, "SaturnRingLib's IP.BIN and Janus's IP"), and system.md's reference
		# booted with SaturnRingLib's, these discs with Janus's: only shown.
		hashes = bios_hashes(system_md)
		hashed = {}

		def hash_check(label, data, counts):
			prefix = hashes.get(label)
			if not prefix:
				print(f"FAIL: system.md gives no SHA-256 for {label}")
				return 1
			got = hashlib.sha256(data).hexdigest()
			if got.startswith(prefix):
				print(f"ok   {label} SHA-256 {prefix}...")
				return 0
			if counts:
				print(f"DIFF {label} SHA-256 {got[:16]}... where system.md has {prefix}...")
				return 1
			print(f"--   {label} SHA-256 {got[:16]}... where system.md has {prefix}... (the IP's: system.md's booted with SaturnRingLib's)")
			return 0

		failed += hash_check("vdp1-vram pre224", pre_vdp1, False)

		for suffix, run_name in MODES:
			expected = expected_state(system_md, map_h, run_name)
			expected["_offsets"] = register_offsets(map_h)

			print(f"== {run_name}")
			dump_folder = dump(suffix)
			if dump_folder is None:
				return 1

			results = compare(dump_folder, expected, cells, end_words(suffix))
			for part, verdict, detail in results:
				if verdict == "ok":
					print(f"ok   {part}" + (f": {detail}" if detail else ""))
				else:
					failed += 1
					print(f"{verdict} {part}: {detail}")

			# The block is in the disc exactly once (#362): the judge looks for it by its bytes in the image and
			# refuses none or more than one. An ISO's files are whole runs of 2048-byte sectors, so A.BIN's bytes
			# are contiguous in it.
			iso = dirs / f"sgl_system_{suffix}.iso"
			if not iso.is_file():
				print(f"FAIL: {iso} not found")
				return 1
			image = iso.read_bytes()
			found = []
			at = image.find(cells)
			while at >= 0:
				found.append(at)
				at = image.find(cells, at + 1)
			if len(found) != 1:
				failed += 1
				print(f"DIFF the block in {iso.name}: {len(found)} times, at {[hex(x) for x in found]}")
			else:
				print(f"ok   the block in {iso.name}: once, at {found[0]:#x}")

			# Everywhere slInitSystem doesn't write, VDP1 VRAM and color RAM are what the BIOS left (system.md).
			vdp1 = (dump_folder / "vdp1-vram.bin").read_bytes()
			cram = (dump_folder / "cram.bin").read_bytes()
			for part, data, pre, skip in (("VDP1 VRAM", vdp1, pre_vdp1, vdp1_sgl_writes()),
					("color RAM", cram, pre_cram, CRAM_SGL_WRITES)):
				count, first = differing_runs(pre, data, skip)
				if count and run_name in CLOCK_352_RUNS:
					print(f"--   {part}, the BIOS's bytes: {count} differ from pre's; not retained after the clock change "
						"(ST-169-R1 p.30)")
				elif count:
					failed += 1
					print(f"DIFF {part}, the BIOS's bytes: {count} differ from pre's, first at {[hex(x) for x in first]}")
				else:
					print(f"ok   {part}, the BIOS's bytes")
			if run_name == "m224":
				# The words slInitSystem leaves hold the BIOS's bytes here, the record's in system.md's (its IP, #319). The
				# whole VDP1 VRAM's hash is only shown: table 3's longwords after END are the record's program's own
				# addresses, which system.md no longer gives (#350, #412), so no bytes put back can make its hash.
				restored, count = with_record(vdp1, expected["tables"])
				print(f"--   the {len(left_words())} words slInitSystem leaves: {count} bytes differ from the record's")
				failed += hash_check("vdp1-vram m224", restored, False)
			failed += hash_check("cram m224", cram, False)

		# The field's length in the 352 family (#269): m704 against m224, the samples of the same 300 fields after
		# slInitSystem, within a tenth of a field's.
		print(f"== the field's length (m704 against m224, --audio, frames {FRAMES} to {AUDIO_LATE_FRAMES})")
		counts = {}
		for suffix in AUDIO_RUNS:
			cue = dirs / f"sgl_system_{suffix}.cue"
			late = base / f"audio_{suffix}_{AUDIO_LATE_FRAMES}.wav"
			r = subprocess.run([str(run.path), str(cue), str(AUDIO_LATE_FRAMES), run.bios, "--audio", str(late)],
				capture_output=True, text=True)
			first = wav_samples(base / f"dump_{suffix}" / "audio.wav")
			second = wav_samples(late) if r.returncode == 0 else None
			if first is None or second is None:
				failed += 1
				print(f"DIFF no audio from sgl_system_{suffix} (exit {r.returncode})")
				continue
			counts[suffix] = second - first
		if len(counts) == len(AUDIO_RUNS):
			fields = AUDIO_LATE_FRAMES - FRAMES
			extra = counts["704"] - counts["224"]
			line = (f"m224 {counts['224']} samples, m704 {counts['704']} in {fields} fields: {extra:+d}, "
				f"{extra / fields:+.2f} a field (NTSC's field: {FIELD_SAMPLES:.2f} and {FIELD_SAMPLES_352:.2f})")
			if abs(extra) > FIELD_TOLERANCE:
				failed += 1
				print(f"DIFF {line}: m704's fields are not NTSC's (the 352 family on the 320 mode's clock?)")
			else:
				print(f"ok   {line}")

		# The clock change's order with TV_704x480 (#514): system.md's COMREG writes from the call's start, each from its
		# code, and no chip write of the program's own before the boot ROM's RESDISA.
		print(f"== the clock change's order (m{ORDER_RUN}, --events {ORDER_EVENTS_FROM}-{ORDER_EVENTS_TO})")
		said = system_md.read_text(encoding="utf-8")
		unsaid = [s for s in ORDER_SAID if s not in said]
		if unsaid:
			failed += 1
			print(f"DIFF system.md no longer says: {unsaid[0]}")
		else:
			try:
				result = clock_order(run, dirs / f"sgl_system_{ORDER_RUN}.cue", base / f"order_{ORDER_RUN}")
			except RuntimeError as e:
				print(f"FAIL: {e}")
				return 1
			if result is None:
				failed += 1
				print(f"DIFF no mark (the SCU's VER read by the program) in frames {ORDER_EVENTS_FROM}-{ORDER_EVENTS_TO}")
			else:
				commands, before = result
				got = [(who, name) for who, name, _mc in commands]
				shown = ", ".join(f"{name} ({who}, +{mc})" for who, name, mc in commands)
				if before:
					failed += 1
					print(f"DIFF the program writes {len(before)} chip registers before the clock change, the first "
						f"{before[0][0]:08X} = {before[0][1]:X}; then {shown}")
				elif got != list(ORDER):
					failed += 1
					wrong = next(i for i in range(len(ORDER)) if i >= len(got) or got[i] != ORDER[i])
					want = f"{ORDER[wrong][1]} from {ORDER[wrong][0]}"
					print(f"DIFF COMREG write {wrong + 1} is not {want}: {shown}")
				else:
					print(f"ok   no chip write of the program's before the boot ROM's RESDISA; COMREG from the mark: "
						f"{shown} (master cycles)")

		# The first VDP2 write (#568): system.md's TVMD value for each run, first and with the display off, then DISP
		# on after a V-blank-in.
		print(f"== the first VDP2 write (m224 and m704, --events {ORDER_EVENTS_FROM}-{ORDER_EVENTS_TO})")
		said_tvmd = TVMD_SAID.search(system_md.read_text(encoding="utf-8"))
		if said_tvmd is None:
			failed += 1
			print("DIFF system.md no longer says \"The first VDP2 write\" as this test reads it")
		else:
			wants = {"704": int(said_tvmd.group(1), 16), "224": int(said_tvmd.group(2), 16)}
			for name in TVMD_RUNS:
				try:
					events = first_tvmd(run, dirs / f"sgl_system_{name}.cue", base / f"tvmd_{name}")
				except RuntimeError as e:
					print(f"FAIL: {e}")
					return 1
				if events is None:
					failed += 1
					print(f"DIFF m{name}: no mark in frames {ORDER_EVENTS_FROM}-{ORDER_EVENTS_TO}")
					continue
				ok, line = tvmd_verdict(events, wants[name])
				if not ok:
					failed += 1
				print(f"{'ok  ' if ok else 'DIFF'} m{name}: {line}")

		# The frame's INTBACK (#486) and slCheckIntBackSet (#561), against system.md's frame.
		print(f"== the frame's INTBACK (m{FRAME_RUN}, {FRAME_INTBACKS} frames after slInitSystem)")
		said_frame = FRAME_SMPC_SAID.search(system_md.read_text(encoding="utf-8"))
		said_call = CALL_SMPC_SAID.search(system_md.read_text(encoding="utf-8"))
		if said_frame is None or said_call is None:
			failed += 1
			print("DIFF system.md's \"One frame with nothing drawn\" or \"What slInitSystem writes to the chips' "
				"registers\" no longer has its SMPC line as this test reads it")
		else:
			want = (int(said_frame.group(4), 16), int(said_frame.group(3), 16), int(said_frame.group(2), 16))
			try:
				result = frame_intbacks(run, dirs / f"sgl_system_{FRAME_RUN}.cue", base / f"intback_{FRAME_RUN}")
			except RuntimeError as e:
				print(f"FAIL: {e}")
				return 1
			if result is None:
				failed += 1
				print(f"DIFF no second mark in frames {ORDER_EVENTS_FROM}-{ORDER_EVENTS_TO}")
			else:
				checked, frames, call_writes, frames_writes = result
				for ok, line in intback_verdicts(checked, frames, want) + smpc_verdicts(call_writes,
						frames_writes, smpc_said(said_call.group(1)), smpc_said(said_frame.group(1))):
					if not ok:
						failed += 1
					print(f"{'ok  ' if ok else 'DIFF'} {line}")

		# The fill disc (#319, #350): every word slInitSystem writes holds its value (system.md's, or a variable's address
		# after END), or for SGL's link after END anything but the mark; every other word its mark.
		print("== fill (the command tables marked before slInitSystem)")
		fill_dump = dump("fill")
		if fill_dump is None:
			return 1
		expected = expected_state(system_md, map_h, "m224")
		fill_end = end_words("fill")
		vdp1 = (fill_dump / "vdp1-vram.bin").read_bytes()
		for t in range(TABLE_COUNT):
			diffs = []
			for w in range(TABLE_WORDS):
				k = TABLE_WORDS * t + w
				got = int.from_bytes(vdp1[2 * k:2 * k + 2], "big")
				name = CMD_FIELDS[w] if w < len(CMD_FIELDS) else "+1E"
				if written(t, w):
					exp = table_expected(t, w, expected["tables"], fill_end)
					if exp is None:
						if got == FILL_MARK | k:
							diffs.append(f"{name} still holds the mark, where SGL writes it")
					elif got != exp:
						diffs.append(f"{name} {got:04X} where it must be {exp:04X}")
				elif got != FILL_MARK | k:
					diffs.append(f"{name} {got:04X} where the mark was {FILL_MARK | k:04X}")
			if diffs:
				failed += 1
				print(f"DIFF table {t}: " + "; ".join(diffs))
			else:
				print(f"ok   table {t}: {sum(1 for w in range(TABLE_WORDS) if written(t, w))} words system.md's, "
					f"{sum(1 for w in range(TABLE_WORDS) if not written(t, w))} the mark")

		if failed:
			print(f"FAIL {failed} parts")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
