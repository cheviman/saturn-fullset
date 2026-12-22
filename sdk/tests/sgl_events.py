"""
Name:         sgl_events.py
Description:  libsgl's events and work memory test (#16) on the native emulator: builds sdk/tests/sgl_events from a
              reference build of the sdk, runs each scenario's disc with --sci-out and --dump, makes the control from
              the s2 disc, and compares each scenario's lines with the records spec/sgl/event.md gives; then the
              open disc against spec/sgl/records/event_open.txt (#402), and its control.
Version:      0.7.0
Created:      29-11-2026
Modified:     21-12-2026 (0.7.0: no disc's text has an assertion, its screen shows the lines' FNV-1a, and the control
              that starts dbgio over the planes, #665),
              16-12-2026 (0.6.3: frames counted from power on with the console drive's boot, #832),
              30-11-2026 (0.2.0: the discs' screen, for the console: its page set aside in the control's VDP2 VRAM,
              each scenario's FNV-1a printed, a --png of every run)
              02-12-2026 (0.3.0: the open disc and its control, #402)
              05-12-2026 (0.4.0: the master's vector table after the frames, s9's two link writes in sound RAM and
              s9's two controls, #364)
              07-12-2026 (0.5.0: no vector changes, the on-chip ones included, and their control, #504)
              08-12-2026 (0.6.0: s9's writes reach no memory, and the guard checked by s9_sound, #364)
              08-12-2026 (0.5.1: the open control is event.c with no SGL exception, #578; s9_plain's two writes
                          side by side)
              09-12-2026 (0.6.1: the merge of #364's s9_sound with #578's event.c)
              09-12-2026 (0.6.2: the tree's Janus, buildtree.janus_args, #622; s9_crash through
                          sys_crash_screen_set, #583)
Author:       Sebastian Toyos

event.md's records are sentences, not lines: what each scenario must print is written here from the sentences
quoted with it (expected_scenarios), each quote is checked to be in event.md word for word at run time, and the
numbers a sentence states (the entries returned, the counts, the work area) are read from it. So the spec stays
the reference (the clean room, docs/cleanroom.md): a record that changes fails the test until this follows it.

Not every value is in a record: where a sentence gives only the order, the counts and the `next` each function
logs (before it changes the list) are worked out from event.md's rules. s15's `next` in its first run was wrong
here and was corrected after the first run. This probe is not the spec side's (#306), which this side doesn't
read: that one built against libsgl, and its verdict against Sega's SGL, are what #16 still needs. What the
screen shows is not read here: each run leaves screen.png, the last frame, to look at (with --keep).

The control (event.md, "How these were measured"): the s2 disc with the case's switch byte cleared, the same
binary but that byte, prints nothing of the case, and its dump equals s2's in every memory --dump writes, but for
what the test's own screen writes (0.2.0, main.c: the lines go on the screen too, for a console with no serial
link): dbgio's font and page in VDP2 VRAM and its palette in color RAM. The font and the palette are the same
bytes in both; the page holds each disc's own lines, so it is set aside (SCREEN_PAGE) and the rest of VDP2 VRAM
must still be equal: the event calls write no chip. Each scenario's FNV-1a of its SCI bytes is printed at the
end, the number every page's header shows on the screen: a photo of the console with that number is the
console printing the native's bytes.

    py sdk/tests/sgl_events.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]

What isn't checked: the master cycles of s17's trace (79 and 1256 cycles after the mark, 1819 in all, 273310
after a V-blank-in) are SGL's own code's; here s17 checks that no event runs while the program polls and through
three slSynch, and that both run inside the one slExecuteEvent. s9's address error is checked only by its effect
(nothing printed after the close) and by its writes: neither the one that erred nor the second reaches sound RAM
where event.md's sentences place them (both still 0). event.md says the native put the first there (A5A5A5A5);
the console doesn't (#364, sdk/tests/sh2_write_error 0.1.0's row 13, con-r5 of 08-12-2026: s9's address is in the
101 partition, which reaches no memory), and the native follows the console since then, so only event.md's
addresses are read. The exception itself is not read here (--trace would show it; not done).

slCloseEvent's guard (#364) is checked by s9_sound (main.c 0.5.0), not one of event.md's scenarios: s9 with the
entry's links one byte past two longwords of sound RAM, where the console lands such a write at its longword and
lets a second write right after it go out (sh2_write_error 0.1.0, rows 04, 10 and 12). The first link write must
land and the second must not, as event.md's s9 has SGL leave it (no second write); its control,
sgl_events_s9_sound_plain, links an event.c whose link writes are plain C stores, as before #364, and must fail.

The vector table (#364): every disc prints which of the master's 128 vectors differ after the 8 frames from
before slInitSystem, and system.md says none (VECTORS_SAID, checked there word for word): the line must say "none",
the CPU's exceptions (4 to 12) and the on-chip modules' interrupts included (#504). Two controls of s9 must
fail: sgl_events_s9_sound_plain (above), and sgl_events_s9_crash asks for Janus's crash screen
(sys_crash_screen_set, #583), which sets Janus's handlers. The on-chip vectors' control (#504),
sgl_events_s2_services, asks for each of Janus's services that runs on one of the master's on-chip interrupts right
after slInitSystem: its line must list exactly VECTORS_JANUS, the 11 vectors Janus's start wrote itself until #504
(every scenario listed them then), which shows the line sees each of them and each service still sets its own when
asked.
The first draft of run_disc and main was the local worker's, reviewed.

The open disc (#402, sgl_events/open.c) makes each part of records/event_open.txt again, #331's answers, and
prints what the record's probe printed: its "OPEN n" line must be the record's n-th result token for token, and
its "PUSH" lines the record's push lines. Three tokens hold an entry's absolute address (EventBuf[0]:, WorkBuf[0]:
and n_head:), which is where the probe's arrays were and not where the disc's are: the rest of each is compared,
and the addresses by their distances from the first one, which the record's header layout fixes (the disc lays
its arrays out the same way). The control is the open disc with an event.c with no SGL exception
(CMakeLists.txt, #578): every take, give and chain past a capacity refused, as libtask refuses it, where SGL reads
or writes past its arrays; it must differ from the record.
"""

import argparse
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
from chipcheck import dbgio_text
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855 with the US BIOS (sgl_math.py); every scenario has printed its
# last line well before 1680 (s7's 66 returns and 64 runs are the longest, at 9600 bit/s).
FRAMES = 1680
SCENARIOS = ("s0", "s0_nofill") + tuple(f"s{k}" for k in range(1, 18))
CONTROL = "s2"
SWITCH_MARKER = b"SGL-EVENTS-SWITCH\x00"
DUMPED = ("vdp1-vram.bin", "vdp2-vram.bin", "vdp2-regs.bin", "cram.bin", "sound-ram.bin", "scsp-regs.bin", "scsp-slots.json", "backup.bin")

# The probe's work area, read from event.md's "Measured" lines (MaxEvents 64, MaxWorks 256).
WORK_AREA = re.compile(r"MaxEvents (\d+), MaxWorks (\d+)")

# What a pointer the probe prints is: None for NULL, "A5" for the pattern's pointer, an index for an entry.
FILL = "A5"
FILL_PEEK = "A5" * 16
ZERO_PEEK = "00" * 16

# The screen's page in VDP2 VRAM (main.c 0.2.0): dbgio's VDP2 device puts NBG3's pattern names at bank 3 + 0x1E000
# (devices/vdp2.c, DEFAULT_NBGX_MAP_PLANE_A), 64 by 32 cells of one word (its page_size halved), 4096 bytes. The
# font (bank 3 + 0x1C000) and the palette (color RAM's palette 127) are the same bytes in s2 and in the control.
SCREEN_PAGE = (0x7E000, 0x7F000)

# FNV-1a, 32 bits, of the scenario's lines: what main.c shows in every page's header (TEST_FNV_OFFSET).
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193

# The screen after "end" (#665): the header main.c writes, and the text that stops it when dbgio finds no timings
# (libjanus's assert.c, dbgio's message in devices/vdp2.c). The control starts dbgio over slInitSystem's planes.
SCREEN_HEADER = re.compile(r"^#16 \S+ (\w+) p(\d+)/(\d+) fnv ([0-9A-F]{8})$")
ASSERTION = "Assertion"
PLANES_CONTROL = "sgl_events_s2_over_planes"
PLANES_SAID = "Start dbgio before the planes"

# The open disc (#402) and its record.
OPEN_DISC = "sgl_events_open"
OPEN_CONTROL = "sgl_events_open_control"
OPEN_RECORD = ("spec", "sgl", "records", "event_open.txt")
# The tokens with an entry's absolute address in them, and where in the token's hex digits it is: the first 8 bytes
# of EventBuf[0] and of WorkBuf[0] begin with one, the first 12 of n end with its before.
OPEN_ADDRESS_TOKENS = {"EventBuf[0]": 0, "WorkBuf[0]": 0, "n_head": 16}
OPEN_ADDRESS_DIGITS = 8

# The master's vector table after slInitSystem and the 8 frames (#364): system.md says none of its 128 longwords
# changes, and main.c prints the ones that did (0.3.0). The sentence is checked in system.md word for word.
VECTORS_SAID = ("slInitSystem and the 8 frames after it change none of the 128 longwords of the master SH-2's "
	"vector table")
# The on-chip modules' interrupts Janus's services run on: SCI ERI, RXI, TXI and TEI (0x60-0x63), FRT ICI, OCI and
# OVI (0x64-0x66), WDT ITI (0x68), DMAC0, DMAC1 and DIVU OVFI (0x6C-0x6E) (libjanus cpu_sci.c, cpu_frt.c, cpu_dual.c,
# cpu_wdt.c, cpu_dmac.c, cpu_divu.c). Janus's start wrote them until #504, against VECTORS_SAID; since then each
# service writes its own when the program asks for it (__cpu_intc_master_claim), and the control asks for all of them.
VECTORS_JANUS = (0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x68, 0x6C, 0x6D, 0x6E)
# The control (#504): s2 with every one of those services asked for (main.c 0.4.0).
SERVICES_CONTROL = "sgl_events_s2_services"
SERVICES_SCENARIO = "s2"

# s9's link writes in sound RAM (#364): event.md gives where the write that erred landed on the native and where
# the second write would land. Only the addresses are read: on the console the 101 partition reaches no memory
# (S9_UNWRITTEN), so both hold 0 in the s9 run's sound-ram.bin.
S9_SCENARIO = "s9"
S9_ERRED = re.compile(r"so (0x[0-9A-Fa-f]+)-(0x[0-9A-Fa-f]+) hold ([0-9A-Fa-f]{8}) after the error")
S9_SECOND = re.compile(r"(0x[0-9A-Fa-f]+)-(0x[0-9A-Fa-f]+) hold 0 \(")
S9_LINE_CLOSE = "s9 close"
S9_UNWRITTEN = 0

# s9's control (#364): with Janus's crash screen asked for, the vector table changes.
S9_CRASH = "sgl_events_s9_crash"

# slCloseEvent's guard (#364, main.c 0.5.0): s9_sound's line gives the two longwords and the values; sound RAM's dump
# is at 0x25A00000's offset 0 (SCU User's Manual, figure 1.5, p. 6). Its control links plain C link stores
# (CMakeLists.txt 0.5.0): the compiler puts the first in a delay slot and the second goes out.
S9_SOUND = "sgl_events_s9_sound"
S9_SOUND_PLAIN = "sgl_events_s9_sound_plain"
S9_SOUND_LINE = re.compile(r"^s9_sound links first=([0-9A-F]{8}) second=([0-9A-F]{8}) next=([0-9A-F]{8}) "
	r"before=([0-9A-F]{8})$", re.M)
SOUND_RAM_BASE = 0x25A00000
SOUND_RAM_MASK = 0x0007FFFF
S9_SOUND_FILL = 0xA5A5A5A5


def fnv1a(data):
	h = FNV_OFFSET
	for b in data:
		h = ((h ^ b) * FNV_PRIME) & 0xFFFFFFFF
	return h


def runs(tokens):
	"""A list as main.c's _runs_write writes it: "a..b" for three or more indices in a row going up or down by
	one, "x*n" for the same token two or more times, "none" for an empty list."""
	tokens = ["-" if t is None else t for t in tokens]
	if not tokens:
		return "none"
	out = []
	i = 0
	while i < len(tokens):
		same = 1
		while i + same < len(tokens) and tokens[i + same] == tokens[i]:
			same += 1
		if same >= 2:
			out.append(f"{tokens[i]}*{same}")
			i += same
			continue
		step = 1
		if isinstance(tokens[i], int) and i + 1 < len(tokens) and isinstance(tokens[i + 1], int):
			d = tokens[i + 1] - tokens[i]
			if d in (1, -1):
				while (i + step < len(tokens) and isinstance(tokens[i + step], int)
					and tokens[i + step] - tokens[i + step - 1] == d):
					step += 1
		if step >= 3:
			out.append(f"{tokens[i]}..{tokens[i + step - 1]}")
			i += step
			continue
		out.append(str(tokens[i]))
		i += 1
	return ",".join(out)


def one(t):
	return "-" if t is None else str(t)


class Expect:
	"""The lines one scenario must print, built from the claims of event.md the scenario is quoted for."""

	def __init__(self, name, events, works):
		self.name = name
		self.events = events
		self.works = works
		self.lines = []

	def add(self, text):
		self.lines.append(f"{self.name} {text}")

	def untouched(self, filled):
		# event.md, "What slInitSystem and the frames leave in the lists": right after slInitSystem and after 8
		# frames, the pattern (or, without it, 0: the memory as the program started).
		for step in ("init", "frames"):
			p = FILL if filled else None
			half = 0xA5A5 if filled else 0
			self.add(f"{step} vars top={one(p)} last={one(p)} now={one(p)} ec={half:04X} wc={half:04X} "
				f"re={runs([p] * self.events)} rw={runs([p] * self.works)}")
			for what in ("e0", f"e{self.events - 1}", "w0", f"w{self.works - 1}"):
				self.add(f"{step} peek {what}={FILL_PEEK if filled else ZERO_PEEK}")
		# system.md, "The exception vectors" (#364): none of the master's 128 vectors changed (VECTORS_SAID), the
		# on-chip interrupts included (#504).
		self.add(f"frames vectors changed={runs([])}")

	def state(self, step, top, last, now, ec, wc, lst, fn, re_=None, rw=None, work=None, back=None):
		re_ = list(range(self.events)) if re_ is None else re_
		rw = list(range(self.works)) if rw is None else rw
		work = [None] * len(lst) if work is None else work
		back = list(reversed(lst)) if back is None else back
		self.add(f"{step} state top={one(top)} last={one(last)} now={one(now)} ec={ec:04X} wc={wc:04X} "
			f"re={runs(re_)} rw={runs(rw)} list={runs(lst)} back={runs(back)} work={runs(work)} fn={runs(fn)}")

	def ret(self, step, values, field="ret"):
		self.add(f"{step} {field}={runs(values)}")

	def run(self, step, ids, now, nxt, ec):
		self.add(f"{step} run ids={runs(ids)} now={runs(now)} next={runs(nxt)} ec={runs([f'{c:04X}' for c in ec])}")

	def peek(self, step, what, value=FILL_PEEK):
		self.add(f"{step} peek {what}={value}")


def replace_at(values, at, value):
	values = list(values)
	values[at] = value
	return values


def expected_scenarios(event_md):
	"""Each scenario's lines, and the sentences of event.md they stand for. The records are prose, not lines: what
	a scenario must print is written here from the sentences quoted with it, and each quote is checked to be in
	event.md word for word, so a record that changes fails the test until this follows it (the clean room: the
	spec is the reference, docs/cleanroom.md). The numbers the records give (the entries returned, the counts)
	are read from event.md where a sentence states them."""
	text = event_md.read_text(encoding="utf-8")
	area = WORK_AREA.search(text)
	if not area:
		raise ValueError("event.md: no \"MaxEvents N, MaxWorks N\" (the probe's work area)")
	E, W = int(area.group(1)), int(area.group(2))
	top = E - 1		# the first entry taken: RemainEvent[EventCount - 1] after slInitEvent

	def number(pattern):
		m = re.search(pattern, text)
		if not m:
			raise ValueError(f"event.md: no match for {pattern!r}")
		return [int(g) for g in m.groups()]

	quotes = {}
	scen = {}

	def scenario(name, *said):
		quotes[name] = list(said)
		e = Expect(name, E, W)
		e.untouched(name != "s0_nofill")
		e.add("start")
		scen[name] = e
		return e

	pre = ("`EventTop`, `EventLast` and `EventNow` still hold A5A5A5A5, `EventCount` and `WorkCount` A5A5, every "
		"entry of `RemainEvent` and `RemainWork` A5A5A5A5, and the first 16 bytes of `EventBuf[0]`, `EventBuf[63]`, "
		"`WorkBuf[0]` and `WorkBuf[255]` A5 (in all 18 scenarios)")

	e = scenario("s0", pre)
	e.add("end")

	e = scenario("s0_nofill", "Without the pattern (s0_nofill) the same places hold 0")
	e.add("end")

	e = scenario("s1", pre,
		"`EventTop` and `EventLast` `NULL`, `EventCount` = `MaxEvents` (64), `WorkCount` = `MaxWorks` (256), "
		"`RemainEvent[i]` = `&EventBuf[i]` for every i, `RemainWork[i]` = `&WorkBuf[i]` for every i. `EventNow` is "
		"not written (it kept A5A5A5A5)")
	e.state("init", None, None, FILL, E, W, [], [])
	e.add("end")

	s2_ret = number(r"three calls returned `&EventBuf\[(\d+)\]`, `\[(\d+)\]`, `\[(\d+)\]` \(s2\)")
	e = scenario("s2", pre,
		"The entry gets `work` = `NULL`, `before` = the old `EventLast` (`NULL` for the first), `exad` = the "
		"function, and `next` = `NULL`",
		"Its `user` bytes are left as they were (the A5 pattern stayed, s2). `RemainEvent` itself is not written: "
		"taking only moves `EventCount`.",
		"it called them in the order they were set, `EventNow` being each one in turn, and left `EventNow` at the "
		"last one (s2)",
		"a second call ran the same three in the same order. `EventCount` is not changed by the run.")
	ec = E - 3
	e.ret("set", s2_ret)
	e.state("set", s2_ret[0], s2_ret[-1], FILL, ec, W, s2_ret, ["a", "b", "c"])
	e.peek("set", f"user{top}")
	for step in ("run1", "run2"):
		e.run(step, ["a", "b", "c"], s2_ret, s2_ret[1:] + [None], [ec] * 3)
		e.state(step, s2_ret[0], s2_ret[-1], s2_ret[-1], ec, W, s2_ret, ["a", "b", "c"])
	e.add("end")

	n1 = number(r"`slSetEventNext\(&EventBuf\[(\d+)\], f\)` returned `&EventBuf\[(\d+)\]` and the list became "
		r"(\d+), (\d+), (\d+), with the `before` links following, and `EventLast` stayed (\d+) \(s3\)")
	n2 = number(r"`slSetEventNext\(&EventBuf\[(\d+)\], g\)` returned `\[(\d+)\]` and `EventLast` became (\d+)\.")
	e = scenario("s3", pre, "The run then called the functions in the list's order.")
	lst1 = n1[2:5]
	e.ret("next1", [top, top - 1, n1[1]])
	e.state("next1", lst1[0], n1[5], FILL, E - 3, W, lst1, ["a", "c", "b"])
	lst2 = lst1 + [n2[1]]
	e.ret("next2", [n2[1]])
	e.state("next2", lst2[0], n2[2], FILL, E - 4, W, lst2, ["a", "c", "b", "d"])
	e.run("run", ["a", "c", "b", "d"], lst2, lst2[1:] + [None], [E - 4] * 4)
	e.add("end")

	e = scenario("s4", pre,
		"Closing the middle one of four (s4) linked its neighbours to each other; closing the first set `EventTop` "
		"to its next (and that one's `before` to `NULL`); closing the last set `EventLast` to its `before`.",
		"with `EventCount` 60, 61, 62 before the three closes, `RemainEvent[60]`, `[61]`, `[62]` then held the three "
		"closed entries in the order they were closed. The closed entry's `user` bytes were left as they were.")
	four = [top, top - 1, top - 2, top - 3]
	ec = E - 4
	e.ret("set", four)
	e.state("set", four[0], four[3], FILL, ec, W, four, ["a", "b", "c", "d"])
	re_ = replace_at(range(E), ec, four[1])
	e.state("middle", four[0], four[3], FILL, ec + 1, W, [four[0], four[2], four[3]], ["a", "c", "d"], re_=re_)
	re_ = replace_at(re_, ec + 1, four[0])
	e.state("first", four[2], four[3], FILL, ec + 2, W, [four[2], four[3]], ["c", "d"], re_=re_)
	re_ = replace_at(re_, ec + 2, four[3])
	e.state("last", four[2], four[2], FILL, ec + 3, W, [four[2]], ["c"], re_=re_)
	e.peek("last", f"user{four[1]}")
	e.add("end")

	got = number(r"From slInitEvent's stack: `&WorkBuf\[(\d+)\]`, `\[(\d+)\]`, `\[(\d+)\]` \(s5\)")
	back = number(r"After three taken \(`WorkCount` (\d+)\), returning `&WorkBuf\[(\d+)\]` wrote it at "
		r"`RemainWork\[(\d+)\]` and `WorkCount` became (\d+) \(s5\)")
	e = scenario("s5", pre,
		"The first 16 bytes of the work's `user` kept the A5 pattern.",
		"closing the event added two to `WorkCount` and wrote the two works at `RemainWork[WorkCount]` and the "
		"next index, in the chain's order (s5)")
	e.ret("get", got)
	e.state("get", None, None, FILL, E, back[0], [], [])
	e.peek("get", f"user{got[0]}")
	rw = replace_at(range(W), back[2], back[1])
	e.state("return", None, None, FILL, E, back[3], [], [], rw=rw)
	wc = back[3]
	chain = [rw[wc - 1], rw[wc - 2]]	# the next two taken
	e.ret("chain", chain)
	e.state("chain", top, top, FILL, E - 1, wc - 2, [top], ["a"], rw=rw, work=[chain[0]])
	rw = replace_at(replace_at(rw, wc - 2, chain[0]), wc - 1, chain[1])
	e.state("close", None, None, FILL, E, wc, [], [], rw=rw)
	e.add("end")

	e = scenario("s6", pre,
		"returns it without linking it: the list stayed empty (s6). It writes nothing in the entry: its first 16 "
		"bytes (`work`, `next`, `before`, `exad`) and the first 16 of `user` kept the A5 pattern.",
		"after `slGetEvent` had taken `&EventBuf[63]`, `slReturnEvent` of it brought `EventCount` back to 64, and "
		"`RemainEvent` was as slInitEvent had left it (s6)")
	e.ret("get", [top])
	e.state("get", None, None, FILL, E - 1, W, [], [])
	e.peek("get", f"e{top}")
	e.peek("get", f"user{top}")
	e.state("return", None, None, FILL, E, W, [], [])
	e.add("end")

	e = scenario("s7", pre,
		"the 65th and 66th calls of s7 returned `NULL` and `EventCount` stayed 0, with the 64 events in the list in "
		"the order they were set (`EventBuf[63]` down to `[0]`)",
		"s7 (64 events, all run)")
	all_e = list(range(top, -1, -1))
	e.ret("set", all_e + [None, None])
	e.state("set", top, 0, FILL, 0, W, all_e, ["a"] * E)
	e.run("run", ["a"] * E, all_e, all_e[1:] + [None], [0] * E)
	e.add("end")

	e = scenario("s8", pre,
		"and on to `[0]`; the 257th and 258th calls returned `NULL` and `WorkCount` stayed 0 (s8)")
	e.ret("get", list(range(W - 1, -1, -1)) + [None, None])
	e.state("get", None, None, FILL, E, 0, [], [])
	e.add("end")

	e = scenario("s9", pre,
		"An entry from `slGetEvent`, never set (its links held the A5 pattern), made the master SH-2 take an "
		"address error inside slCloseEvent: a longword write at 0xa5a5a5a9",
		"The program stopped there.")
	e.ret("get", [top])
	e.add("close")
	# Nothing after: no "after", no "end" (the address error, checked apart).

	e = scenario("s10", pre,
		"`EventCount` went from 63 to 64 with one event still in the list, and `RemainEvent[62]` and `[63]` both "
		"held the closed entry",
		"The list itself was the same after the second close as after the first.")
	e.ret("set", [top, top - 1])
	re_ = replace_at(range(E), E - 2, top - 1)
	e.state("close1", top, top, FILL, E - 1, W, [top], ["a"], re_=re_)
	re_ = replace_at(re_, E - 1, top - 1)
	e.state("close2", top, top, FILL, E, W, [top], ["a"], re_=re_)
	e.add("end")

	e = scenario("s11", pre,
		"returning the same work twice (s11) took `WorkCount` from 256 to 257, past `MaxWorks`, so the second one "
		"was written at `RemainWork[256]`")
	e.ret("get", [W - 1])
	e.state("return1", None, None, FILL, E, W, [], [])
	e.state("return2", None, None, FILL, E, W + 1, [], [])
	e.ret("return2", [W - 1], field="past")
	e.add("end")

	three = [top, top - 1, top - 2]

	e = scenario("s12", pre,
		"an event set by a running function with `slSetEvent` (at the end of the list) runs in the same run, after "
		"the others (f_a, f_add, f_c, then the new f_x)")
	e.ret("set", three)
	four = three + [top - 3]
	fn = ["a", "add", "c", "x"]
	e.run("run1", fn, four, four[1:] + [None], [E - 3, E - 3, E - 4, E - 4])
	e.state("run1", top, four[3], four[3], E - 4, W, four, fn)
	e.run("run2", fn, four, four[1:] + [None], [E - 4] * 4)
	e.state("run2", top, four[3], four[3], E - 4, W, four, fn)
	e.add("end")

	e = scenario("s13", pre,
		"an event that closes itself is followed by its old next (f_a, f_selfclose, f_c; the closed entry's own "
		"`next` is not cleared)",
		"The next run calls only what is left.")
	e.ret("set", three)
	re_ = replace_at(range(E), E - 3, three[1])
	left = [three[0], three[2]]
	e.run("run1", ["a", "self", "c"], three, three[1:] + [None], [E - 3, E - 3, E - 2])
	e.state("run1", top, three[2], three[2], E - 2, W, left, ["a", "c"], re_=re_)
	e.ret("run1", [three[2]], field="closed_next")
	e.run("run2", ["a", "c"], left, [three[2], None], [E - 2] * 2)
	e.state("run2", top, three[2], three[2], E - 2, W, left, ["a", "c"], re_=re_)
	e.add("end")

	e = scenario("s14", pre,
		"an event that closes the one after it ends the run there when that one was the last (f_a, f_closenext, "
		"and f_c did not run)")
	e.ret("set", three)
	left = three[:2]
	e.run("run1", ["a", "cnext"], left, [three[1], three[2]], [E - 3] * 2)
	e.state("run1", top, three[1], three[1], E - 2, W, left, ["a", "cnext"])
	e.run("run2", ["a", "cnext"], left, [three[1], None], [E - 2] * 2)
	e.state("run2", top, three[1], three[1], E - 2, W, left, ["a", "cnext"])
	e.add("end")

	e = scenario("s15", pre, "(s15: f_a, f_setnext, then the new f_y, then f_c)")
	e.ret("set", three)
	order = [three[0], three[1], top - 3, three[2]]
	fn = ["a", "snext", "y", "c"]
	# Each function logs EventNow->next before it changes the list (as s14's f_closenext does), so f_setnext's
	# next is still f_c's entry; the record gives the order the run called them in.
	e.run("run1", fn, order, [three[1], three[2], three[2], None], [E - 3, E - 3, E - 4, E - 4])
	e.state("run1", top, three[2], three[2], E - 4, W, order, fn)
	e.run("run2", fn, order, order[1:] + [None], [E - 4] * 4)
	e.state("run2", top, three[2], three[2], E - 4, W, order, fn)
	e.add("end")

	e = scenario("s16", pre,
		"closing the one before (already run) changes nothing in the rest of that run. The next run calls only what "
		"is left.")
	e.ret("set", three)
	re_ = replace_at(range(E), E - 3, three[0])
	left = three[1:]
	e.run("run1", ["a", "cbef", "c"], three, three[1:] + [None], [E - 3, E - 3, E - 2])
	e.state("run1", three[1], three[2], three[2], E - 2, W, left, ["cbef", "c"], re_=re_)
	e.run("run2", ["cbef", "c"], left, [three[2], None], [E - 2] * 2)
	e.state("run2", three[1], three[2], three[2], E - 2, W, left, ["cbef", "c"], re_=re_)
	e.add("end")

	e = scenario("s17", pre,
		"while the program polled for about four frames without calling anything, and through three slSynch "
		"calls, no event ran",
		"then one `slExecuteEvent` ran both, inside the call",
		"Neither slSynch nor SGL's interrupt handlers run it.")
	e.ret("set", three[:2])
	e.run("poll", [], [], [], [])
	e.run("synch", [], [], [], [])
	e.run("run", ["a", "b"], three[:2], [three[1], None], [E - 2] * 2)
	e.add("end")

	# The control: the s2 disc with the case switched off prints nothing of the case.
	e = scenario("control", pre,
		"scenario 2 built the same way and run with the case switched off by one data byte (the same binary but that "
		"byte) prints nothing of the case")
	e.name = "s2"
	e.lines = [line.replace("control ", "s2 ", 1) for line in e.lines]
	e.add("end")

	return text, quotes, scen


def scenario_lines(text, name):
	"""The probe's lines of one scenario: those that start with its name (the SCI carries nothing else of it)."""
	return [line.rstrip("\r") for line in text.split("\n") if line.startswith(f"{name} ")]


def lines_fnv(text, name):
	"""The FNV-1a of the scenario's lines as the program stored them: each one's bytes and its line end. The SCI may
	carry more, a crash's text whose addresses move with the program's layout."""
	return fnv1a("".join(line + "\n" for line in scenario_lines(text, name)).encode("ascii", errors="replace"))


def check_screen(name, printed, text, dump, fnv):
	"""What keeps a disc's screen from being its lines' (#665): an assertion in what it sent, or a page whose header
	isn't this scenario's with the FNV-1a of the lines read from the SCI."""
	if ASSERTION in text:
		at = text.index(ASSERTION)
		return [f"its text has an assertion: {text[at:at + 160]!r}"]
	header = dbgio_text((dump / "vdp2-vram.bin").read_bytes())[0]
	m = SCREEN_HEADER.match(header)
	if not m:
		return [f"no screen: the first row is {header!r}"]
	if m.group(1) != printed or int(m.group(4), 16) != fnv:
		return [f"the screen says {header!r}, the lines are {printed}'s with fnv {fnv:08X}"]
	return []


def open_record(path):
	"""The record's results by part, from 1, and its push lines."""
	parts, pushes = [], []
	for line in path.read_text(encoding="utf-8").splitlines():
		if line.startswith("    -> "):
			parts.append(line[len("    -> "):].strip())
		elif line.startswith("push "):
			pushes.append(line.strip())
	return parts, pushes


def open_split(token):
	"""An address token as (label, its hex digits without the address, the address), else None."""
	label, colon, digits = token.partition(":")
	if not colon or label not in OPEN_ADDRESS_TOKENS:
		return None
	at = OPEN_ADDRESS_TOKENS[label]
	return label, digits[:at] + digits[at + OPEN_ADDRESS_DIGITS:], int(digits[at:at + OPEN_ADDRESS_DIGITS], 16)


def compare_open(text, record, quiet=False):
	"""The open disc's lines against the record. Returns (differences, the counts of what was compared)."""
	parts, pushes = open_record(record)
	got_parts, got_pushes, done = {}, [], False
	for line in text.split("\n"):
		line = line.rstrip("\r")
		if line == "OPEN done":
			done = True
		elif line.startswith("OPEN "):
			number, _, rest = line[len("OPEN "):].partition(" ")
			got_parts[int(number)] = rest
		elif line.startswith("PUSH "):
			got_pushes.append(line[len("PUSH "):])
	diffs = []
	if not done:
		diffs.append("the disc never printed OPEN done")
	tokens = addresses = 0
	want_at, got_at = [], []
	for n, want in enumerate(parts, 1):
		got = got_parts.get(n)
		if got is None:
			diffs.append("part %d: not printed" % n)
			continue
		w, g = want.split(), got.split()
		if len(w) != len(g):
			diffs.append("part %d: %d tokens, the record's %d\n    got  %s\n    want %s" % (n, len(g), len(w), got, want))
			continue
		for wt, gt in zip(w, g):
			tokens += 1
			ws, gs = open_split(wt), open_split(gt)
			if ws is not None and gs is not None and ws[0] == gs[0]:
				addresses += 1
				want_at.append(ws[2])
				got_at.append(gs[2])
				wt, gt = "%s:%s" % ws[:2], "%s:%s" % gs[:2]
			if wt != gt:
				diffs.append("part %d: %s, the record's %s" % (n, gt, wt))
	# The addresses by their distances from the first one.
	for i in range(1, min(len(want_at), len(got_at))):
		if want_at[i] - want_at[0] != got_at[i] - got_at[0]:
			diffs.append("address %d is %X past the first, the record's %X" % (i, got_at[i] - got_at[0],
				want_at[i] - want_at[0]))
	for i, want in enumerate(pushes):
		got = got_pushes[i] if i < len(got_pushes) else "(nothing)"
		if got != want:
			diffs.append("push %d: %s, the record's %s" % (i + 1, got, want))
	if len(got_pushes) > len(pushes):
		diffs.append("%d push lines more than the record's" % (len(got_pushes) - len(pushes)))
	counts = (len(parts), tokens, addresses, len(pushes))
	if not quiet:
		for d in diffs:
			print("DIFF open: %s" % d)
	return diffs, counts


def compare(texts, event_md):
	"""Each scenario's lines against the lines expected_scenarios works out from event.md; returns the number of failures."""
	try:
		spec, quotes, scen = expected_scenarios(event_md)
	except ValueError as err:
		print(f"FAIL {err}")
		return 1

	failed = 0
	for name, expect in scen.items():
		missing = [q for q in quotes[name] if q not in spec]
		for q in missing:
			print(f"FAIL {name}: event.md no longer says: {q}")
		failed += len(missing)

		if name not in texts:
			print(f"FAIL {name}: not run")
			failed += 1
			continue
		got = scenario_lines(texts[name], expect.name)
		want = expect.lines
		if got == want:
			print(f"ok   {name}: {len(want)} lines as expected from event.md")
			continue
		failed += 1
		print(f"DIFF {name}:")
		for i in range(max(len(got), len(want))):
			g = got[i] if i < len(got) else "(nothing)"
			w = want[i] if i < len(want) else "(nothing)"
			if g != w:
				print(f"  line {i + 1}\n    got  {g}\n    want {w}")
	return failed




def s9_sound_ram(event_md):
	"""event.md's s9 in sound RAM: ((first, last, value) of the write that erred, (first, last) of the second write,
	which holds 0)."""
	text = event_md.read_text(encoding="utf-8")
	erred = S9_ERRED.search(text)
	second = S9_SECOND.search(text)
	if not erred or not second:
		raise ValueError("event.md: s9's sound RAM sentences (\"... hold A5A5A5A5 after the error\", \"... hold 0 (\") "
			"not found")
	return ((int(erred.group(1), 16), int(erred.group(2), 16), int(erred.group(3), 16)),
		(int(second.group(1), 16), int(second.group(2), 16)))


def check_s9(name, text, dump, said, quiet=False):
	"""s9's write that erred and the second write in sound RAM, and nothing printed after the close (#364). Returns
	the differences."""
	(e_first, e_last, e_value), (s_first, s_last) = said
	diffs = []
	path = dump / "sound-ram.bin"
	if not path.is_file():
		return [f"{name}: sound-ram.bin missing"]
	ram = path.read_bytes()
	erred = int.from_bytes(ram[e_first:e_last + 1], "big")
	second = int.from_bytes(ram[s_first:s_last + 1], "big")
	if erred != S9_UNWRITTEN:
		diffs.append(f"{name}: sound RAM 0x{e_first:X}-0x{e_last:X} holds {erred:08X}: the write through the 101 "
			f"partition reached it, the console {S9_UNWRITTEN:08X} (event.md's native {e_value:08X})")
	if second != 0:
		diffs.append(f"{name}: sound RAM 0x{s_first:X}-0x{s_last:X} holds {second:08X}: the second link write went "
			f"out, event.md 0")
	lines = [line.rstrip("\r") for line in text.split("\n")]
	if S9_LINE_CLOSE in lines:
		after = [line for line in lines[lines.index(S9_LINE_CLOSE) + 1:] if line.strip()]
		if after:
			diffs.append(f"{name}: {len(after)} lines printed after the close, the first {after[0]!r}")
	else:
		diffs.append(f"{name}: no {S9_LINE_CLOSE!r} line")
	if not quiet:
		for d in diffs:
			print(f"DIFF s9: {d}")
	return diffs


def check_s9_sound(name, text, dump):
	"""s9_sound (#364): the first link write lands at its longword, the second leaves its longword as filled.
	Returns the differences."""
	found = S9_SOUND_LINE.search(text.replace("\r", ""))
	if not found:
		return [f"{name}: no 's9_sound links' line"]
	first, second, nxt, before = (int(found.group(i), 16) for i in range(1, 5))
	path = dump / "sound-ram.bin"
	if not path.is_file():
		return [f"{name}: sound-ram.bin missing"]
	ram = path.read_bytes()
	diffs = []
	at_first = int.from_bytes(ram[(first - SOUND_RAM_BASE) & SOUND_RAM_MASK:][:4], "big")
	at_second = int.from_bytes(ram[(second - SOUND_RAM_BASE) & SOUND_RAM_MASK:][:4], "big")
	if at_first != nxt:
		diffs.append(f"{name}: 0x{first:08X} holds {at_first:08X}: the first link write ({nxt:08X}) didn't land")
	if at_second != S9_SOUND_FILL:
		diffs.append(f"{name}: 0x{second:08X} holds {at_second:08X}: the second link write went out "
			f"(it would write {before:08X})")
	return diffs


def run_disc(run, cue, folder):
	if not cue.is_file():
		print(f"FAIL: {cue} not found")
		return None
	folder.mkdir(parents=True, exist_ok=True)
	dump = folder / "dump"
	dump.mkdir(parents=True, exist_ok=True)
	out = folder / "sci-out.txt"
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out), "--dump", str(dump),
		"--png", str(folder / "screen.png")]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		print(f"FAIL: {cue.name}: exit {r.returncode}\n{r.stderr[-2000:]}")
		return None
	try:
		lines = parse_sci_out(out)
	except ValueError as e:
		print(f"FAIL: {e}")
		return None
	raw = bytes(byte for (_frame, cpu, _cycle, byte) in lines if cpu == "master")
	return (raw.decode("ascii", errors="replace"), dump)


def main():
	parser = argparse.ArgumentParser(description="libsgl's events test (#16) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("sgl_events.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_events.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("sgl_events.py: --sci-out and --dump are the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sgl_events-"))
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
			project = Path(__file__).resolve().parent / "sgl_events"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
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

		event_md = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "event.md"
		if not event_md.is_file():
			print(f"FAIL: {event_md} not found")
			return 1

		texts = {}
		dumps = {}
		fnvs = {}
		for name in SCENARIOS:
			cue = dirs / f"sgl_events_{name}.cue"
			result = run_disc(run, cue, base / name)
			if result is None:
				return 1
			texts[name], dumps[name] = result
			fnvs[name] = lines_fnv(texts[name], name)

		control_dir = base / "control_disc"
		control_dir.mkdir(parents=True, exist_ok=True)
		shutil.copy2(dirs / "sgl_events_s2.cue", control_dir / "sgl_events_s2.cue")
		iso_path = control_dir / "sgl_events_s2.iso"
		shutil.copy2(dirs / "sgl_events_s2.iso", iso_path)

		data = iso_path.read_bytes()
		count = data.count(SWITCH_MARKER)
		if count != 1:
			print(f"FAIL: {SWITCH_MARKER!r} occurs {count} times in {iso_path}")
			return 1
		offset = data.index(SWITCH_MARKER) + len(SWITCH_MARKER)
		if data[offset] != 1:
			print(f"FAIL: switch byte at 0x{offset:X} is {data[offset]}, expected 1")
			return 1
		data = bytearray(data)
		data[offset] = 0
		iso_path.write_bytes(bytes(data))
		print(f"control: the s2 disc with its switch byte at 0x{offset:X} set to 0")

		result = run_disc(run, control_dir / "sgl_events_s2.cue", base / "control")
		if result is None:
			return 1
		texts["control"], dumps["control"] = result
		fnvs["control"] = lines_fnv(texts["control"], CONTROL)

		failed = compare(texts, event_md)

		# The vector table's sentence (#364): the lines expect "frames vectors changed=none" because of it.
		system_md = event_md.parent / "system.md"
		if VECTORS_SAID not in system_md.read_text(encoding="utf-8"):
			print(f"FAIL vectors: system.md no longer says: {VECTORS_SAID}")
			failed += 1

		# s9 in sound RAM, and its two controls (#364).
		try:
			said = s9_sound_ram(event_md)
		except ValueError as err:
			print(f"FAIL {err}")
			return 1
		diffs = check_s9(S9_SCENARIO, texts[S9_SCENARIO], dumps[S9_SCENARIO], said)
		if diffs:
			failed += 1
		else:
			print(f"ok   s9: sound RAM 0x{said[0][0]:X}-0x{said[0][1]:X} and 0x{said[1][0]:X}-0x{said[1][1]:X} "
				f"{S9_UNWRITTEN:08X} (no write through the 101 partition), nothing printed after the close")
		want = expected_scenarios(event_md)[2][S9_SCENARIO].lines
		for name in (S9_CRASH,):
			result = run_disc(run, dirs / f"{name}.cue", base / name)
			if result is None:
				return 1
			text, dump = result
			got = scenario_lines(text, S9_SCENARIO)
			wrong = [f"got {g!r}, want {w!r}" for g, w in zip(got, want) if g != w]
			if len(got) != len(want):
				wrong.append(f"{len(got)} lines, want {len(want)}")
			diffs = check_s9(name, text, dump, said, quiet=True) + wrong
			if diffs:
				print(f"ok   {name} control: {len(diffs)} differences, the first {diffs[0]}")
			else:
				print(f"FAIL {name} control: passes s9's checks")
				failed += 1

		# slCloseEvent's guard, and its control (#364).
		for name, control in ((S9_SOUND, False), (S9_SOUND_PLAIN, True)):
			result = run_disc(run, dirs / f"{name}.cue", base / name)
			if result is None:
				return 1
			diffs = check_s9_sound(name, result[0], result[1])
			if not control and diffs:
				for d in diffs:
					print(f"DIFF s9_sound: {d}")
				failed += 1
			elif not control:
				print(f"ok   {name}: the first link write landed, the second didn't go out")
			elif diffs:
				print(f"ok   {name} control: {len(diffs)} differences, the first {diffs[0]}")
			else:
				print(f"FAIL {name} control: passes s9_sound's check")
				failed += 1

		# The on-chip vectors' control (#504): every service asked for, so the 11 change, and nothing else does.
		result = run_disc(run, dirs / f"{SERVICES_CONTROL}.cue", base / SERVICES_CONTROL)
		if result is None:
			return 1
		got = [line for line in scenario_lines(result[0], SERVICES_SCENARIO) if " frames vectors changed=" in line]
		want = f"{SERVICES_SCENARIO} frames vectors changed={runs(list(VECTORS_JANUS))}"
		if got == [want]:
			print(f"ok   {SERVICES_CONTROL} control: {want.split(' ', 1)[1]} (the 11 Janus's start wrote before "
				f"#504), where the scenarios give none")
		else:
			print(f"FAIL {SERVICES_CONTROL} control: got {got!r}, want [{want!r}]")
			failed += 1

		# The open disc and its control (#402).
		record = Path(__file__).resolve().parent.parent.parent.joinpath(*OPEN_RECORD)
		for name in (OPEN_DISC, OPEN_CONTROL):
			result = run_disc(run, dirs / f"{name}.cue", base / name)
			if result is None:
				return 1
			diffs, (n_parts, n_tokens, n_addresses, n_pushes) = compare_open(result[0], record,
				quiet=(name == OPEN_CONTROL))
			if name == OPEN_DISC:
				if diffs:
					failed += 1
				else:
					print(f"ok   open: records/event_open.txt's {n_parts} parts ({n_tokens} tokens, {n_addresses} of "
						f"them with an address, compared by their distances) and {n_pushes} push lines, 0 differences")
			elif diffs:
				print(f"ok   open control: event.c with no SGL exception differs from the record in {len(diffs)} places, "
					f"the first {diffs[0]}")
			else:
				print("FAIL open control: event.c with no SGL exception gives the record")
				failed += 1

		# The screen (#665): every disc that ends draws it, with the FNV-1a of its lines; s9 stops before it, in its
		# address error. The control's text must have dbgio's assertion.
		shown = 0
		for name in texts:
			if name == S9_SCENARIO:
				continue
			wrong = check_screen(name, CONTROL if name == "control" else name, texts[name], dumps[name], fnvs[name])
			for what in wrong:
				print(f"FAIL {name} screen: {what}")
			failed += len(wrong)
			shown += not wrong
		print(f"ok   screens: {shown} discs show their lines' fnv, no assertion in their text" if shown == len(texts) - 1
			else f"FAIL screens: {shown} of {len(texts) - 1}")
		result = run_disc(run, dirs / f"{PLANES_CONTROL}.cue", base / PLANES_CONTROL)
		if result is None:
			return 1
		wrong = check_screen(PLANES_CONTROL, CONTROL, result[0], result[1], lines_fnv(result[0], CONTROL))
		if wrong and PLANES_SAID in result[0]:
			print(f"ok   {PLANES_CONTROL} control: {wrong[0]}")
		else:
			print(f"FAIL {PLANES_CONTROL} control: no assertion of dbgio's over the planes: {wrong}")
			failed += 1

		# What every page's header shows on the screen: the console's photo against the native.
		print("fnv (each page's header on the screen): " + " ".join(f"{name} {fnvs[name]:08X}" for name in fnvs))

		s2_dump = dumps[CONTROL]
		ctrl_dump = dumps["control"]
		for name in DUMPED:
			f1 = s2_dump / name
			f2 = ctrl_dump / name
			if not f1.is_file() or not f2.is_file():
				print(f"FAIL control: {name} missing")
				failed += 1
				continue
			b1 = f1.read_bytes()
			b2 = f2.read_bytes()
			if name == "vdp2-vram.bin" and len(b1) == len(b2):
				# The screen's page holds each disc's own lines: outside it VDP2 VRAM must be equal.
				lo, hi = SCREEN_PAGE
				outside = sum(1 for i in range(len(b1)) if (i < lo or i >= hi) and b1[i] != b2[i])
				inside = sum(1 for i in range(lo, hi) if b1[i] != b2[i])
				if outside:
					print(f"DIFF control: {name} differs from s2's outside the screen's page ({outside} bytes, "
						f"{inside} inside it)")
					failed += 1
				else:
					print(f"ok   control: {name} equals s2's outside the screen's page 0x{lo:X}-0x{hi - 1:X} "
						f"({inside} bytes differ inside it: the lines)")
				continue
			if b1 != b2:
				n = sum(1 for x, y in zip(b1, b2) if x != y) + abs(len(b1) - len(b2))
				print(f"DIFF control: {name} differs from s2's ({n} bytes differ)")
				failed += 1
			else:
				print(f"ok   control: {name} equals s2's")

		if failed:
			print(f"{failed} failed")
			return 1
		print("PASS")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
