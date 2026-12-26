# Name:         plane_banks.py
# Description:  The VDP2's VRAM banks and cycle patterns by the VDP2 manual's rules (#123): for a set of
#               normal scroll screens, whether the four VRAM banks can feed them, which reads each slot may
#               take, and the check of a plan (the bank of each screen's data and the eight cycle pattern
#               words) against those rules. The reference liblayer2d's plane_banks.c is judged by: written
#               from ST-058-R2 alone, never from the layer's code. Run as a script it checks the layer's
#               plans (plane_banks_test's output) or prints a plan for one set of screens.
# Version:      0.8.0
# Created:      23-11-2026
# Modified:     26-12-2026 (0.8.0: screens that read the same characters, #1057); 25-12-2026 (0.7.0: a CPU timing takes the other half's, #1038); 30-11-2026
# Author:       Sebastian Toyos

import argparse
import itertools
import subprocess
import sys

# VDP2 User's Manual (ST-058-R2), Figure 3.1 (p. 27): 4 Mbit of VRAM, both VRAM-A and VRAM-B split in two by
# RAMCTL VRAMD/VRBMD (p. 45), four banks of 20000H bytes. Janus splits both (vdp2_vram.c) and the plan is made
# for that: with a VRAM not split the A1 and B1 registers are ignored (p. 40) and the rules below change.
BANK_NAMES = ("A0", "A1", "B0", "B1")
BANKS = len(BANK_NAMES)
BANK_SIZE = 0x20000

# p. 31 (3.3): a cycle is eight accesses in the normal modes, four in hi-res and exclusive monitor modes,
# where the registers' T4-T7 are out of the enabled range (Figure 3.3, p. 33). The plan writes no access
# there.
TIMINGS_NORMAL = 8
TIMINGS_HIRES = 4

# Table 3.5 (p. 40): the access commands. 8-BH are not commands (the emulator's CYC_ILLEGAL_*); the plan never
# writes them.
CMD_PN = 0x0		# + screen: pattern name data read
CMD_CG = 0x4		# + screen: character pattern (or bitmap pattern) data read
CMD_VCS = 0xC		# + screen (NBG0, NBG1): reads vertical cell scroll table data
CMD_CPU = 0xE		# CPU read/write
CMD_NA = 0xF		# no access

SCREENS = 4
SCREEN_NAMES = ("NBG0", "NBG1", "NBG2", "NBG3")

# The colour counts, as the plan names them.
COLOURS = (16, 256, 2048, 32768, 16770000)

# CHCTLA/CHCTLB (pp. 59-61): the colour counts each screen's NxCHCN bits can name. NBG0's 16,770,000 colours
# are "setting not allowed" in hi-res and exclusive monitor modes (p. 60).
SCREEN_COLOURS = ((16, 256, 2048, 32768, 16770000), (16, 256, 2048, 32768), (16, 256), (16, 256))
# CHCTLA (p. 59): only NBG0 and NBG1 have a bit map enable bit (NxBMEN).
SCREEN_BITMAP = (True, True, False, False)
# ZMCTL (p. 129): only NBG0 and NBG1 reduce. The plan names a reduction by its denominator: 1, 2 (up to 1/2,
# NxZMHF) or 4 (up to 1/4, NxZMQT).
SCREEN_REDUCES = (True, True, False, False)
REDUCTIONS = (1, 2, 4)
# p. 35 and SCRCTL (5.3): vertical cell scroll is NBG0's and NBG1's. It scrolls cell columns, so the plan
# takes it for a cell screen only.
SCREEN_VCS = (True, True, False, False)

# p. 33 (3.3) and Figure 3.3 (#341): pattern name data read access in a cycle selects at most two
# banks, one from {VRAM-A0, VRAM-B0} and the other from {VRAM-A1, VRAM-B1}; the figure brackets each
# of those two lists, "only one can be selected". It is said of the cycle, so of every screen's reads together.
PN_ONE_OF = ((0, 2), (1, 3))
# Every choice the figure leaves: the banks pattern names may be read from, two at a time.
PN_HOMES = tuple(frozenset(chosen) for chosen in itertools.product(*PN_ONE_OF))

# Table 3.2 (p. 33): pattern name data reads a cycle, by reduction.
PN_READS = {1: 1, 2: 2, 4: 4}
# Table 3.3 (p. 34): character (or bit map) pattern data reads a cycle, by colours and reduction. A pair the
# table has no column for is a reduction those colours can't take.
CG_READS = {(16, 1): 1, (16, 2): 2, (16, 4): 4, (256, 1): 2, (256, 2): 4,
	(2048, 1): 4, (32768, 1): 4, (16770000, 1): 8}

# Table 3.4 (p. 34): the timings a character pattern data read may take, given the timing of the screen's
# pattern name data read.
CG_RANGE_NORMAL = ({0, 1, 2, 4, 5, 6, 7}, {0, 1, 2, 3, 5, 6, 7}, {0, 1, 2, 3, 6, 7}, {0, 1, 2, 3, 7},
	{0, 1, 2, 3}, {1, 2, 3}, {2, 3}, {3})
CG_RANGE_HIRES = ({0, 1, 2}, {1, 2, 3}, {0, 2, 3}, {0, 1, 3})
# p. 34, under Table 3.4: at x1 the limits bind when the character pattern data read access comes to two or
# more; reduced, the x1 number of reads (one for 16 colours, two for 256) must observe them within a single
# pattern name data read access. Read as the emulator reads it (docs/decisions.md, #130): each pattern
# name read's range holds that many of the screen's character reads, not every read; Figure 3.4's note counts
# the same way (it has to be selected twice inside every selectable range).
CG_LIMITED_FROM = 2

# Figure 3.5 (p. 35): the timings a vertical cell scroll table read may take, NBG0 T0-T1 and NBG1 T0-T2; both
# in the same bank, NBG0's first. One read a screen ("for one surface during 1 cycle").
VCS_RANGE = ({0, 1}, {0, 1, 2})

# The two halves of each VRAM (Figure 3.1, p. 27), and the rule between them, which is the console's, not the
# manual's (docs/decisions.md, "The other half of the same VRAM"; US Model 2, videos of 30-11 and 01-12-2026): in a
# VRAM divided in two, a "CPU read/write" command in one half at timing T takes that timing from the other half, a
# screen's read set there at T is not made, and that screen isn't displayed. No access, another read, or the CPU's
# timing in the other VRAM take nothing. It is Figure 3.7 (p. 37) read as the chip does: the CPU's timing is drawn in
# the same T of both halves.
#? Measured with VRAM-B0 taking pattern name and character reads from B1. B1 taking from B0, VRAM-A's halves and the
#? vertical cell scroll's reads are not; the rule is held for all of them (#1038).
VRAMS = ((0, 1), (2, 3))
OTHER_HALF = {b: half for pair in VRAMS for b, half in (pair, pair[::-1])}


def timings(hires):
	return TIMINGS_HIRES if hires else TIMINGS_NORMAL


def cg_range(hires, t):
	return (CG_RANGE_HIRES if hires else CG_RANGE_NORMAL)[t]


def screen(on=True, bitmap=False, colours=16, reduction=1, vcs=False, pn_size=0, cg_size=0,
		pn_bank=None, cg_bank=None, cg_shared=None):
	"""One normal scroll screen as the plan takes it; a bank of None is the plan's to choose. cg_shared is the screen
	whose characters this one reads, from the same first byte (#1057), None for its own."""
	return {"on": on, "bitmap": bitmap, "colours": colours, "reduction": reduction, "vcs": vcs,
		"pn_size": pn_size, "cg_size": cg_size, "pn_bank": pn_bank, "cg_bank": cg_bank, "cg_shared": cg_shared}


OFF = screen(on=False)

# dbgio on the VDP2 with its default parameters (Janus's dbgio/dbgio.h, #345): NBG3 in 16 colours, its page and
# its characters in the last 4000H bytes of VRAM-B1.
DBGIO_NBG = 3
DBGIO_BANK = 3
DBGIO_BYTES = 0x4000


def screens(nbg, hires=False, vcs_size=0, vcs_bank=None, cpu_banks=(), reserved=None, dbgio=False):
	"""A set of four screens (OFF where a screen is not displayed), the mode, the vertical cell scroll
	tables' size and bank, the banks the CPU reads or writes during the display, the bytes at each
	bank's end the program keeps for itself (#179), none when not given, and whether dbgio is started
	beside the screens (#345)."""
	assert len(nbg) == SCREENS
	reserved = tuple(reserved) if reserved is not None else (0,) * BANKS
	assert len(reserved) == BANKS
	return {"nbg": list(nbg), "hires": hires, "vcs_size": vcs_size, "vcs_bank": vcs_bank,
		"cpu_banks": set(cpu_banks), "reserved": reserved, "dbgio": dbgio}


def displayed(sc):
	"""The set as the VDP2 displays it: with dbgio, NBG3 is its screen, and all the rules hold for it as for
	any other. Its data is in its own bytes of VRAM-B1, which are kept, so it takes none of the room the
	bank has left. None when the program wants NBG3 as well."""
	if not sc["dbgio"]:
		return sc
	if sc["nbg"][DBGIO_NBG]["on"]:
		return None
	nbg = list(sc["nbg"])
	nbg[DBGIO_NBG] = screen(pn_bank=DBGIO_BANK, cg_bank=DBGIO_BANK)
	reserved = list(sc["reserved"])
	reserved[DBGIO_BANK] = max(reserved[DBGIO_BANK], DBGIO_BYTES)
	return dict(sc, nbg=nbg, reserved=tuple(reserved), dbgio=False)


def room(sc, b):
	"""The bytes of bank b the screens' data may take: its 20000H (Figure 3.1) less the ones the program
	keeps at its end (#179). Not a rule of the manual's: the VDP2 displays whatever a bank holds, and data
	written over dbgio's characters or the back screen table is the program's loss, not the display's."""
	return max(0, BANK_SIZE - sc["reserved"][b])


def needs(s):
	"""(pattern name reads, character reads, x1 character reads, Table 3.4 binds) of a valid screen."""
	pn = 0 if s["bitmap"] else PN_READS[s["reduction"]]
	cg = CG_READS[(s["colours"], s["reduction"])]
	cg1 = CG_READS[(s["colours"], 1)]
	limited = (not s["bitmap"]) and (s["reduction"] > 1 or cg1 >= CG_LIMITED_FROM)
	return pn, cg, cg1, limited


def span(size):
	"""The banks a piece of data takes, from the start of its first bank."""
	return max(1, -(-size // BANK_SIZE))


def cg_owner(sc, n):
	"""The screen whose characters screen n reads: its own unless it shares another's (#1057)."""
	shared = sc["nbg"][n]["cg_shared"]
	return n if shared is None else shared


def cg_readers(sc, n):
	"""The displayed screens that read screen n's characters, itself first."""
	return [m for m, s in enumerate(sc["nbg"]) if s["on"] and cg_owner(sc, m) == n]


def screen_faults(sc):
	"""What the screens ask that no plan can give: (screen, kind, what) for each fault, kind "setting" (the
	screen's registers can't name it) or "display" (another screen's colours or reduction take it off). The
	setting faults come first, by screen, then the display faults, by screen: the first one is what a refusal
	names."""
	out = []
	hires = sc["hires"]
	nbg = sc["nbg"]
	for n, s in enumerate(nbg):
		if not s["on"]:
			continue
		name = SCREEN_NAMES[n]
		if s["colours"] not in SCREEN_COLOURS[n] or (hires and s["colours"] == 16770000):
			out.append((n, "setting", "%s can't take %d colours%s (CHCTLA/CHCTLB, pp. 59-61)"
				% (name, s["colours"], " in hi-res" if hires else "")))
			continue
		if s["bitmap"] and not SCREEN_BITMAP[n]:
			out.append((n, "setting", "%s has no bit map format (CHCTLB, p. 59)" % name))
		if s["reduction"] not in REDUCTIONS or (s["reduction"] > 1 and not SCREEN_REDUCES[n]):
			out.append((n, "setting", "%s can't be reduced (ZMCTL, p. 129)" % name))
		elif (s["colours"], s["reduction"]) not in CG_READS:
			out.append((n, "setting", "%s at %d colours can't be reduced to 1/%d (Table 3.3, p. 34)"
				% (name, s["colours"], s["reduction"])))
		if s["vcs"] and (not SCREEN_VCS[n] or s["bitmap"]):
			out.append((n, "setting", "%s has no vertical cell scroll (p. 35)" % name))
		# Not the manual's: which screen's characters a set may say these are (plane_banks.h's cg_shared, #1057).
		k = s["cg_shared"]
		if k is not None and not (0 <= k < n and nbg[k]["on"] and nbg[k]["cg_shared"] is None
				and nbg[k]["bitmap"] == s["bitmap"]):
			out.append((n, "setting", "%s shares the characters of a screen that has none to share" % name))
	if out:
		return out
	# p. 61: NBG0 at 2048 or 32,768 colours takes NBG2 off, at 16,770,000 NBG1 to NBG3, NBG1 at 2048 or
	# 32,768 NBG3. Table 5.2 (p. 130): NBG0 reduced up to 1/4 at 16 colours or up to 1/2 at 256 takes NBG2
	# off, NBG1 the same NBG3.
	def reduces_off(s):
		return (s["colours"], s["reduction"]) in ((16, 4), (256, 2))

	takers = {1: ((0, lambda s: s["colours"] == 16770000),),
		2: ((0, lambda s: s["colours"] in (2048, 32768, 16770000)), (0, reduces_off)),
		3: ((0, lambda s: s["colours"] == 16770000), (1, lambda s: s["colours"] in (2048, 32768)),
			(1, reduces_off))}
	for m in range(SCREENS):
		if not nbg[m]["on"]:
			continue
		for n, takes in takers.get(m, ()):
			if nbg[n]["on"] and takes(nbg[n]):
				out.append((m, "display", "%s can't be displayed with %s at %d colours, 1/%d (p. 61, Table 5.2"
					" p. 130)" % (SCREEN_NAMES[m], SCREEN_NAMES[n], nbg[n]["colours"], nbg[n]["reduction"])))
				break
	return out


def _items(sc):
	"""The pieces of data a plan places: (key, size, banks it spans, fixed first bank or None). Characters several
	screens read are one piece, their owner's, of the most bytes any of them reads (#1057)."""
	out = []
	for n, s in enumerate(sc["nbg"]):
		if not s["on"]:
			continue
		if not s["bitmap"]:
			out.append((("pn", n), s["pn_size"], span(s["pn_size"]), s["pn_bank"]))
		if cg_owner(sc, n) == n:
			size = max(sc["nbg"][m]["cg_size"] for m in cg_readers(sc, n))
			out.append((("cg", n), size, span(size), s["cg_bank"]))
	if any(s["on"] and s["vcs"] for s in sc["nbg"]):
		out.append((("vcs", None), sc["vcs_size"], span(sc["vcs_size"]), sc["vcs_bank"]))
	return out


def from_start(sc, key, banks):
	"""Whether a piece takes its banks from their start: a bit map (Table 4.11, p. 97), or what spans several."""
	return banks > 1 or (key[0] == "cg" and sc["nbg"][key[1]]["bitmap"])


def pattern_name_bank_faults(sc, plan):
	"""Figure 3.3's fault in the cycle patterns, as text: the pattern name reads that two banks of a list it
	brackets have, when only one of them can be selected (p. 33, #341)."""
	out = []
	for listed in PN_ONE_OF:
		reading = []
		for b in listed:
			who = [SCREEN_NAMES[n] for n in range(SCREENS)
				if CMD_PN + n in plan["slots"][b][:timings(sc["hires"])]]
			if who:
				reading.append("%s (%s)" % (BANK_NAMES[b], ", ".join(who)))
		if len(reading) > 1:
			out.append("pattern names read from %s: only one can be selected (Figure 3.3, p. 33)"
				% " and ".join(reading))
	return out


def cpu_timing_faults(sc, plan):
	"""The reads the CPU's timings take from the other half of a divided VRAM (the console's rule, #1038), as
	text."""
	out = []
	slots = plan["slots"]
	for b in range(BANKS):
		for t in range(timings(sc["hires"])):
			if slots[b][t] == CMD_CPU and slots[OTHER_HALF[b]][t] not in (CMD_CPU, CMD_NA):
				out.append("%s T%d is the CPU's, which takes %s's read there (%X): it is not made"
					% (BANK_NAMES[b], t, BANK_NAMES[OTHER_HALF[b]], slots[OTHER_HALF[b]][t]))
	return out


def check(sc, plan):
	"""Every rule the plan breaks, as text; an empty list is a plan the VDP2 can display."""
	sc = displayed(sc)
	if sc is None:
		return ["NBG3 is a screen of the program's and dbgio's (#345)"]
	out = [what for _, _, what in screen_faults(sc)]
	if out:
		return out
	hires = sc["hires"]
	nt = timings(hires)
	slots = plan["slots"]
	if len(slots) != BANKS or any(len(b) != TIMINGS_NORMAL for b in slots):
		return ["the plan has not four banks of eight timings"]
	# Where each piece of data is, and that it fits.
	used = [0] * BANKS
	where = {}
	# Table 4.11 (p. 97): a bit map's lead address is its map offset times 20000H, so it starts at a bank's start
	# and takes each bank it goes on into from its start: two bit maps in one bank can't both be there (#214). Nor
	# can a bit map and other data that goes on into its bank, whose addresses follow one another (#1067).
	start_in = {}
	for key, size, k, fixed in _items(sc):
		first = plan["bank"].get(key)
		label = "%s %s" % (key[0], SCREEN_NAMES[key[1]] if key[1] is not None else "NBG0/NBG1")
		if first is None or first < 0 or first + k > BANKS:
			out.append("%s: no bank, or it runs past VRAM-B1 (%d banks)" % (label, k))
			continue
		if fixed is not None and first != fixed:
			out.append("%s: in %s, asked for %s" % (label, BANK_NAMES[first], BANK_NAMES[fixed]))
		where[key] = set(range(first, first + k))
		if from_start(sc, key, k):
			for b in range(first, first + k):
				if b in start_in:
					out.append("%s: in %s with %s, and both are there from the bank's start "
						"(Table 4.11, p. 97)" % (label, BANK_NAMES[b], start_in[b]))
				start_in[b] = label
		left = size
		for b in range(first, first + k):
			used[b] += min(left, BANK_SIZE)
			left -= BANK_SIZE
	# A screen that shares characters says their bank, and reads them in the banks its own bytes go through (#1057).
	for n, s in enumerate(sc["nbg"]):
		first = plan["bank"].get(("cg", cg_owner(sc, n)))
		if not s["on"] or ("cg", cg_owner(sc, n)) not in where:
			continue
		if plan["bank"].get(("cg", n)) != first:
			out.append("cg %s: not in %s, where %s's characters are" % (SCREEN_NAMES[n], BANK_NAMES[first],
				SCREEN_NAMES[cg_owner(sc, n)]))
		where[("cg", n)] = set(range(first, first + span(s["cg_size"])))
	for b in range(BANKS):
		if used[b] > BANK_SIZE:
			out.append("%s holds 0x%X bytes, more than its 0x%X" % (BANK_NAMES[b], used[b], BANK_SIZE))
		elif used[b] > room(sc, b):
			out.append("%s holds 0x%X bytes, and the program keeps its last 0x%X"
				% (BANK_NAMES[b], used[b], sc["reserved"][b]))
	# Every command, where it is.
	for b in range(BANKS):
		for t in range(TIMINGS_NORMAL):
			c = slots[b][t]
			if t >= nt and c != CMD_NA:
				out.append("%s T%d: %X past T%d in hi-res (Figure 3.3, p. 33)" % (BANK_NAMES[b], t, c, nt - 1))
			if 0x8 <= c <= 0xB or not 0 <= c <= 0xF:
				out.append("%s T%d: %X is no access command (Table 3.5, p. 40)" % (BANK_NAMES[b], t, c))

	def at(cmd):
		return [(b, t) for b in range(BANKS) for t in range(nt) if slots[b][t] == cmd]

	out += pattern_name_bank_faults(sc, plan)

	vcs_at = {}
	for n, s in enumerate(sc["nbg"]):
		name = SCREEN_NAMES[n]
		pn_at, cg_at = at(CMD_PN + n), at(CMD_CG + n)
		v_at = at(CMD_VCS + n) if n < 2 else []
		if not s["on"]:
			for kind, reads in (("pattern name", pn_at), ("character", cg_at), ("vertical cell scroll", v_at)):
				if reads:
					out.append("%s is not displayed and has %s reads" % (name, kind))
			continue
		pn, cg, cg1, limited = needs(s)
		# Tables 3.2 and 3.3 (p. 33): the access number has to match the number dictated by
		# conditions, in each bank that holds the data and nowhere else.
		for kind, key, want, reads in (("pattern name", "pn", pn, pn_at), ("character", "cg", cg, cg_at)):
			banks = where.get((key, n), set()) if want else set()
			for b in range(BANKS):
				got = sum(1 for bb, _ in reads if bb == b)
				if b in banks and got != want:
					out.append("%s: %d %s reads in %s, Table 3.%d asks %d"
						% (name, got, kind, BANK_NAMES[b], 2 if key == "pn" else 3, want))
				elif b not in banks and got:
					out.append("%s: %d %s reads in %s, which holds none of its data"
						% (name, got, kind, BANK_NAMES[b]))
		if limited:
			for _, t in pn_at:
				rng = cg_range(hires, t)
				for b in sorted(where.get(("cg", n), ())):
					got = sum(1 for bb, tt in cg_at if bb == b and tt in rng)
					if got < cg1:
						out.append("%s: %d character reads in %s within the range of its pattern name read at"
							" T%d, Table 3.4 asks %d" % (name, got, BANK_NAMES[b], t, cg1))
		if s["vcs"]:
			banks = where.get(("vcs", None), set())
			if len(v_at) != 1 or v_at[0][0] not in banks:
				out.append("%s: %d vertical cell scroll reads, one in its table's bank asked (p. 35)"
					% (name, len(v_at)))
			elif v_at[0][1] not in VCS_RANGE[n]:
				out.append("%s: vertical cell scroll read at T%d, outside Figure 3.5's T0-T%d"
					% (name, v_at[0][1], max(VCS_RANGE[n])))
			else:
				vcs_at[n] = v_at[0]
		elif v_at:
			out.append("%s: vertical cell scroll reads without the function" % name)
	if 0 in vcs_at and 1 in vcs_at and not vcs_at[0][1] < vcs_at[1][1]:
		out.append("NBG0's vertical cell scroll read is not before NBG1's (Figure 3.5, p. 35)")
	# p. 35: the CPU reads or writes VRAM during the display only in the timings set for it.
	cpu = {b for b, _ in at(CMD_CPU)}
	for b in sorted(sc["cpu_banks"] - cpu):
		out.append("%s: no CPU read/write timing, and the CPU accesses it during the display (p. 35)"
			% BANK_NAMES[b])
	for b in sorted(cpu - sc["cpu_banks"]):
		out.append("%s: CPU read/write timings nobody asked for" % BANK_NAMES[b])
	return out + cpu_timing_faults(sc, plan)


def _placements(sc, homes=frozenset(range(BANKS))):
	"""Every placement of the data that fits with the pattern names in the banks of homes (one of PN_HOMES, or
	every bank: what fits, whatever Figure 3.3 says), as {key: first bank} in the order the pieces are placed;
	banks that nothing tells apart are tried once, so the first of any two alike placements is there."""
	items = _items(sc)
	# Data spanning banks first: it breaks the banks' symmetry; then the rest in the screens' order.
	items.sort(key=lambda it: -it[2])
	marked = {it[3] for it in items if it[3] is not None}
	# Both halves of a VRAM the CPU accesses: a timing of its must be free in the two (#1038).
	marked |= {b for pair in VRAMS if sc["cpu_banks"].intersection(pair) for b in pair}
	# A bank with bytes kept holds less than the others, so it is told apart as well.
	marked |= {b for b in range(BANKS) if sc["reserved"][b]}
	used = [0] * BANKS
	# Pieces in each bank: a bank that holds none is told apart from another such only by being marked.
	held = [0] * BANKS
	# The pieces each bank holds from its start: one at most, as check() says (#214, #1067).
	starts = [0] * BANKS

	def walk(i, placed):
		if i == len(items):
			yield dict(placed)
			return
		key, size, k, fixed = items[i]
		# An empty bank that nothing marks is like another such when both are homes, or neither is.
		tried_empty = set()
		for first in ([fixed] if fixed is not None and fixed + k <= BANKS else [] if fixed is not None
				else range(BANKS - k + 1)):
			banks = range(first, first + k)
			if k == 1 and fixed is None and held[first] == 0 and first not in marked:
				if (first in homes) in tried_empty:
					continue
				tried_empty.add(first in homes)
			if key[0] == "pn" and not homes.issuperset(banks):
				continue
			start = from_start(sc, key, k)
			if start and any(starts[b] for b in banks):
				continue
			left, fits = size, True
			for b in banks:
				if used[b] + min(left, BANK_SIZE) > room(sc, b):
					fits = False
				left -= BANK_SIZE
			if not fits:
				continue
			left = size
			for b in banks:
				used[b] += min(left, BANK_SIZE)
				held[b] += 1
				starts[b] += start
				left -= BANK_SIZE
			placed[key] = first
			yield from walk(i + 1, placed)
			del placed[key]
			left = size
			for b in banks:
				used[b] -= min(left, BANK_SIZE)
				held[b] -= 1
				starts[b] -= start
				left -= BANK_SIZE

	yield from walk(0, {})


def _fill(sc, place):
	"""The cycle patterns for one placement, or None. A CPU bank needs a timing that no screen reads in either half
	of its VRAM (#1038): one is set aside in each VRAM the CPU accesses, every choice of them, before the reads."""
	if _overloaded(sc, place):
		return None
	accessed = [pair for pair in VRAMS if sc["cpu_banks"].intersection(pair)]
	for aside in itertools.product(range(timings(sc["hires"])), repeat=len(accessed)):
		slots = _fill_reads(sc, place, {b: t for pair, t in zip(accessed, aside) for b in pair})
		if slots is not None:
			return slots
	return None


def _overloaded(sc, place):
	"""Whether a bank has more reads than timings, counting the one set aside in both halves of a VRAM the CPU
	accesses: then no choice of timings can work."""
	load = [1 if sc["cpu_banks"].intersection((b, OTHER_HALF[b])) else 0 for b in range(BANKS)]
	for n, s in enumerate(sc["nbg"]):
		if not s["on"]:
			continue
		pn, cg, _, _ = needs(s)
		for reads, key, size in ((pn, ("pn", n), s["pn_size"]), (cg, ("cg", cg_owner(sc, n)), s["cg_size"])):
			if reads:
				for b in range(place[key], place[key] + span(size)):
					load[b] += reads
		if s["vcs"]:
			load[place[("vcs", None)]] += 1
	return any(x > timings(sc["hires"]) for x in load)


def _fill_reads(sc, place, aside):
	"""The cycle patterns for one placement with the timing of aside, by bank, left with no read, or None: pattern
	name timings first, then the vertical cell scroll reads, then each bank's character reads against Table 3.4."""
	hires = sc["hires"]
	nt = timings(hires)
	nbg = sc["nbg"]
	slots = [[CMD_NA] * TIMINGS_NORMAL for _ in range(BANKS)]
	free = [set(range(nt)) - {aside.get(b)} for b in range(BANKS)]
	cg_banks = {}
	# Each cell screen with each bank its pattern name tables go through: check() asks the reads in all of them.
	names_in = []
	for n, s in enumerate(nbg):
		if not s["on"]:
			continue
		pn, _, _, _ = needs(s)
		if pn:
			for b in range(place[("pn", n)], place[("pn", n)] + span(s["pn_size"])):
				names_in.append((n, b))
		first = place[("cg", cg_owner(sc, n))]
		cg_banks[n] = list(range(first, first + span(s["cg_size"])))
	pn_at = {n: frozenset() for n, _ in names_in}

	def cg_fill(banks_left):
		# Each bank on its own: its screens' character reads into its free timings.
		if not banks_left:
			return True
		b = banks_left[0]
		want = [n for n in sorted(cg_banks) if b in cg_banks[n]]

		def one(i):
			if i == len(want):
				return cg_fill(banks_left[1:])
			n = want[i]
			_, cg, cg1, limited = needs(nbg[n])
			for pick in itertools.combinations(sorted(free[b]), cg):
				if limited and any(len(set(pick) & cg_range(hires, t)) < cg1 for t in pn_at[n]):
					continue
				for t in pick:
					slots[b][t] = CMD_CG + n
				free[b] -= set(pick)
				if one(i + 1):
					return True
				free[b] |= set(pick)
				for t in pick:
					slots[b][t] = CMD_NA
			return False

		return one(0)

	def vcs_fill():
		users = [n for n in (0, 1) if nbg[n]["on"] and nbg[n]["vcs"]]
		if not users:
			return cg_fill(list(range(BANKS)))
		b = place[("vcs", None)]
		for pick in itertools.product(*[sorted(VCS_RANGE[n] & free[b]) for n in users]):
			if len(set(pick)) != len(pick) or (len(pick) == 2 and not pick[0] < pick[1]):
				continue
			for n, t in zip(users, pick):
				slots[b][t] = CMD_VCS + n
			free[b] -= set(pick)
			if cg_fill(list(range(BANKS))):
				return True
			free[b] |= set(pick)
			for t in pick:
				slots[b][t] = CMD_NA
		return False

	def pn_fill(i):
		if i == len(names_in):
			return vcs_fill()
		n, b = names_in[i]
		others = pn_at[n]
		pn, _, _, _ = needs(nbg[n])
		for pick in itertools.combinations(sorted(free[b]), pn):
			for t in pick:
				slots[b][t] = CMD_PN + n
			free[b] -= set(pick)
			pn_at[n] = others.union(pick)
			if pn_fill(i + 1):
				return True
			free[b] |= set(pick)
			for t in pick:
				slots[b][t] = CMD_NA
		pn_at[n] = others
		return False

	if not pn_fill(0):
		return None
	for b in sc["cpu_banks"]:
		for t in (free[b] & free[OTHER_HALF[b]]) | {aside[b]}:
			slots[b][t] = CMD_CPU
	return slots


def plan_for(sc):
	"""A plan that check() passes, or None when no placement and no pattern can feed the screens. Figure 3.3's
	two banks are chosen first, and the data placed with the pattern names there, for each choice; of the
	choices' plans, the one whose pieces, in the order they are placed, are in the first banks. The layer's
	search stops at that one too, and planes_rules.py places the planes by it."""
	sc = displayed(sc)
	if sc is None or screen_faults(sc):
		return None
	best = None
	for homes in PN_HOMES:
		for place in _placements(sc, homes):
			# The placements come in that order, so from the best one on none of this choice's is before it.
			if best is not None and tuple(place.values()) >= tuple(best["bank"].values()):
				break
			slots = _fill(sc, place)
			if slots is not None:
				best = {"bank": place, "slots": slots}
				break
	if best is not None:
		# The plan names the bank of every screen's characters, shared or not (#1057).
		for n, s in enumerate(sc["nbg"]):
			if s["on"] and cg_owner(sc, n) != n:
				best["bank"][("cg", n)] = best["bank"][("cg", cg_owner(sc, n))]
	return best


def refusal(sc):
	"""What a refusal names, as (who, lack): the first fault of screen_faults() (who a screen, lack "setting"
	or "display"); else the first screen that, displayed with the screens before it and no CPU access, can't
	be fed (lack "space" when no placement of their data fits, "reads" when none has timings the reads may
	take, for want of them or because Figure 3.3 has no more banks for pattern names); else the
	first CPU bank that, asked with the ones before it, leaves no plan (who the bank, lack "cpu"). None when
	the screens can be fed. Before all that, the program's NBG3 beside dbgio's: lack "dbgio" (#345)."""
	sc = displayed(sc)
	if sc is None:
		return DBGIO_NBG, "dbgio"
	faults = screen_faults(sc)
	if faults:
		return faults[0][0], faults[0][1]
	if plan_for(sc) is not None:
		return None
	for k in range(SCREENS):
		if not sc["nbg"][k]["on"]:
			continue
		sub = dict(sc, nbg=[s if m <= k else OFF for m, s in enumerate(sc["nbg"])], cpu_banks=set())
		if plan_for(sub) is None:
			return k, ("reads" if any(True for _ in _placements(sub)) else "space")
	asked = set()
	for b in sorted(sc["cpu_banks"]):
		asked.add(b)
		if plan_for(dict(sc, cpu_banks=set(asked))) is None:
			return b, "cpu"
	raise AssertionError("no plan, and no screen or bank to name")


def ranges(sc):
	"""Which reads each slot may take, as text: the manual's limits for these screens, plan or not."""
	hires = sc["hires"]
	nt = timings(hires)
	lines = []
	for n, s in enumerate((displayed(sc) or sc)["nbg"]):
		if not s["on"]:
			continue
		pn, cg, cg1, limited = needs(s)
		name = SCREEN_NAMES[n]
		if pn:
			lines.append("%s: %d pattern name reads, any of T0-T%d of its bank (Table 3.2), every screen's in one"
				" of A0 and B0 and one of A1 and B1 (Figure 3.3)" % (name, pn, nt - 1))
		if limited:
			lines.append("%s: %d character reads in each bank of its characters, %d of them within each"
				" pattern name read's range (Table 3.3, 3.4): %s" % (name, cg, cg1, "; ".join(
					"PN T%d -> %s" % (t, ",".join("T%d" % x for x in sorted(cg_range(hires, t))))
					for t in range(nt))))
		else:
			lines.append("%s: %d character reads in each bank of its %s, any timing (Table 3.3)"
				% (name, cg, "bit map" if s["bitmap"] else "characters"))
		if s["vcs"]:
			lines.append("%s: 1 vertical cell scroll read, %s (Figure 3.5)"
				% (name, ",".join("T%d" % t for t in sorted(VCS_RANGE[n]))))
	return lines


# The words the registers hold: each bank's T0-T3 in its L register, T0 in bits 15-12 (p. 38).
def words(slots):
	out = []
	for b in range(BANKS):
		word = 0
		for t in range(TIMINGS_NORMAL):
			word = (word << 4) | slots[b][t]
		out.append(word)
	return out


def slots_of(words_):
	return [[(w >> (28 - 4 * t)) & 0xF for t in range(TIMINGS_NORMAL)] for w in words_]


# The combinations plane_banks_test runs: every screen #122 sets (cells or bit map, each colour count the
# screen takes, each reduction its colours take, vertical cell scroll or not), in both cycle lengths. Sizes:
# a two-word, one-page plane for the pattern names (64x64 cells, 4000H bytes, Table 4.4 p. 64), 512 cells
# for the characters (Table 4.2, p. 53: 20H, 40H, 80H, 80H, 100H bytes a cell) and each bit map size (Table
# 4.9, p. 93) at its colours' bits a dot (Table 4.10, p. 94: 4, 8, 16, 16, 32).
PN_SIZE = 0x4000
CELLS = 512
# What a program keeps (#179): Janus's dbgio the last 4000H of B1 (its characters from 7C000H, its page from
# 7E000H: kernel/dbgio/devices/vdp2.c), and a back screen table one word, here B1's last (7FFFEH).
DBGIO_KEPT = (0, 0, 0, DBGIO_BYTES)
BACK_KEPT = 2
# Half of every bank kept (#214): what a 512x256 bit map at 16 colours leaves of its bank (10000H), so each
# bit map fits only beside the bytes kept, which a bit map counted as whole banks never did.
BITMAP_16_KEPT = 0x10000
CELL_BYTES = {16: 0x20, 256: 0x40, 2048: 0x80, 32768: 0x80, 16770000: 0x100}
DOT_BITS = {16: 4, 256: 8, 2048: 16, 32768: 16, 16770000: 32}
BITMAP_SIZES = ((512, 256), (512, 512), (1024, 256), (1024, 512))
VCS_SIZE = 0x400


def screen_options(n, hires):
	out = [OFF]
	for colours in SCREEN_COLOURS[n]:
		if hires and colours == 16770000:
			continue
		for reduction in REDUCTIONS:
			if (colours, reduction) not in CG_READS or (reduction > 1 and not SCREEN_REDUCES[n]):
				continue
			for vcs in ((False, True) if SCREEN_VCS[n] else (False,)):
				out.append(screen(colours=colours, reduction=reduction, vcs=vcs, pn_size=PN_SIZE,
					cg_size=CELLS * CELL_BYTES[colours]))
			if SCREEN_BITMAP[n]:
				for w, h in BITMAP_SIZES:
					out.append(screen(bitmap=True, colours=colours, reduction=reduction,
						cg_size=w * h * DOT_BITS[colours] // 8))
	return out


def combinations():
	for hires in (False, True):
		opts = [screen_options(n, hires) for n in range(SCREENS)]
		for nbg in itertools.product(*opts):
			yield screens(nbg, hires=hires, vcs_size=VCS_SIZE)


# A screen whose page and characters fill one bank.
WHOLE = screen(pn_size=PN_SIZE, cg_size=BANK_SIZE - PN_SIZE)


# Figure 3.3's sets (p. 33, #341), each with what must be named, read from the page and not from any search:
# the first screen that would put pattern name reads in both A0 and B0 or both A1 and B1, None for the sets
# that keep the rule, many of them only just.
def figure_3_3_cases():
	page = lambda **kw: screen(pn_size=PN_SIZE, cg_size=CELLS * CELL_BYTES[kw.get("colours", 16)], **kw)
	for hires in (False, True):
		# cc_ratio 0.1 (4c5c0fa, #169), NBGk's pattern names in bank k: the console loses A0's and A1's. 0.2.0
		# (da480b2): NBG0's and NBG2's in A0, NBG1's and NBG3's in A1, the characters still in bank k. Then
		# cc_ratio_swapped, 0.1 with VRAM-A and VRAM-B swapped, which breaks the rule on purpose.
		yield screens([page(pn_bank=k, cg_bank=k) for k in range(SCREENS)], hires=hires), (2, "reads")
		yield screens([page(pn_bank=k % 2, cg_bank=k) for k in range(SCREENS)], hires=hires), None
		yield screens([page(pn_bank=(k + 2) % BANKS, cg_bank=(k + 2) % BANKS) for k in range(SCREENS)],
			hires=hires), (2, "reads")
	# Every two banks fixed for two screens' pattern names, the rest the plan's to choose.
	for first, second in itertools.product(range(BANKS), repeat=2):
		both = (first, second) in ((0, 2), (2, 0), (1, 3), (3, 1))
		yield (screens([page(pn_bank=first), OFF, page(pn_bank=second), OFF]), (2, "reads") if both else None)
	# A bit map has no pattern names: B0's doesn't count beside pages in A0 and A1.
	yield screens([screen(bitmap=True, cg_size=BANK_SIZE // 2, cg_bank=2), page(pn_bank=0), page(pn_bank=1),
		OFF]), None
	# Two pages fixed in A0 and A1, where the program keeps the rest, and a third the plan places: B0 and B1
	# have the room and the timings, and can't be selected. With room for one more page in A1 it goes there.
	fixed = [page(pn_bank=0), page(pn_bank=1), page(), OFF]
	yield screens(fixed, reserved=(BANK_SIZE - PN_SIZE, BANK_SIZE - PN_SIZE, 0, 0)), (2, "reads")
	yield screens(fixed, reserved=(BANK_SIZE - PN_SIZE, BANK_SIZE - 2 * PN_SIZE, 0, 0)), None
	# No bank fixed. Four screens that fill a bank each: a page in every bank, or no room.
	yield screens([WHOLE, WHOLE, WHOLE, WHOLE]), (3, "reads")
	# Pattern names of a whole bank (2x1-page planes of two-word names, 8000H bytes, four a screen: Table 4.4,
	# p. 64): two screens' take the two banks, three can't.
	large = screen(pn_size=BANK_SIZE, cg_size=PN_SIZE)
	yield screens([large, large, OFF, OFF]), None
	yield screens([large, large, large, OFF]), (2, "reads")
	# Only two banks with the room for them: A0 and B0, then A1 and B1, then each of the other pairs.
	for left in itertools.combinations(range(BANKS), 2):
		kept = tuple(0 if b in left else BANK_SIZE - 2 * PN_SIZE for b in range(BANKS))
		yield screens([large, large, OFF, OFF], reserved=kept), (1, "reads") if left in ((0, 2), (1, 3)) else None
	# Four pieces of a whole bank each, NBG0's pattern names and characters first: NBG1's pattern names can't be
	# in one of the two empty banks left and can in the other, which no search may take for the same.
	yield screens([screen(pn_size=BANK_SIZE, cg_size=BANK_SIZE), screen(pn_size=BANK_SIZE, cg_size=BANK_SIZE),
		OFF, OFF]), None
	# Pattern name tables that go on into the next bank are read from both: two neighbours are one bank of each
	# list, three are not. Their last bank has room for another screen's page, the one after it has none.
	long = screen(pn_size=BANK_SIZE + PN_SIZE, cg_size=PN_SIZE)
	yield screens([long, page(), OFF, OFF]), None
	yield screens([long, page(), page(), page()]), None
	yield screens([screen(pn_size=2 * BANK_SIZE, cg_size=PN_SIZE), page(), OFF, OFF]), (1, "reads")
	yield screens([screen(pn_size=2 * BANK_SIZE + PN_SIZE, cg_size=PN_SIZE), OFF, OFF, OFF]), (0, "reads")
	for at in range(BANKS - 1):
		for other in range(BANKS):
			want = (1, "space") if other == at else None if other == at + 1 else (1, "reads")
			yield screens([dict(long, pn_bank=at), page(pn_bank=other), OFF, OFF]), want
	# The reads in each of the two banks, where Table 3.4 binds the characters to all of them.
	for hires in (False, True):
		for colours, reduction in ((256, 1), (16, 2)):
			yield screens([screen(colours=colours, reduction=reduction, pn_size=BANK_SIZE + PN_SIZE,
				cg_size=PN_SIZE), page(), OFF, OFF], hires=hires), None


# A few sets the combinations don't hold: settings no plan can give (Table 3.3, CHCTLA/CHCTLB, ZMCTL, p. 35),
# banks the program fixed, as the samples and the layer2d scene fix theirs, and CPU access during the display.
def extra_cases():
	cell = lambda **kw: screen(pn_size=PN_SIZE, cg_size=CELLS * CELL_BYTES[kw.get("colours", 16)], **kw)
	bm = lambda colours, w=512, h=256, **kw: screen(bitmap=True, colours=colours,
		cg_size=w * h * DOT_BITS[colours] // 8, **kw)
	yield screens([cell(colours=256, reduction=4), OFF, OFF, OFF])
	yield screens([cell(colours=2048, reduction=2), OFF, OFF, OFF])
	yield screens([OFF, cell(colours=16770000), OFF, OFF])
	yield screens([cell(colours=16770000), OFF, OFF, OFF], hires=True)
	yield screens([OFF, OFF, bm(16), OFF])
	yield screens([OFF, OFF, OFF, cell(reduction=2)])
	yield screens([OFF, OFF, cell(vcs=True), OFF], vcs_size=VCS_SIZE)
	yield screens([bm(256, vcs=True), OFF, OFF, OFF], vcs_size=VCS_SIZE)
	# The layer2d scene (scene.h): NBG0 and NBG1, 16 colours, characters in A0 and A1, pages in B0 and B1.
	yield screens([cell(pn_bank=2, cg_bank=0), cell(pn_bank=3, cg_bank=1), OFF, OFF])
	# The asset, input and tga samples: NBG0, a 512x256 bit map at 32,768 colours from A0 (A0 and A1).
	yield screens([bm(32768, cg_bank=0), OFF, OFF, OFF])
	# Fixed banks that collide: two bit maps of two banks each from A1.
	yield screens([bm(32768, cg_bank=1), bm(32768, cg_bank=1), OFF, OFF])
	# Two bit maps whose bytes fit in one bank (10000H each, #214): planned one a bank, as Table 4.11 (p. 97)
	# starts each at its bank's start; with both fixed in A0, refused; with the last 10000H of every bank kept,
	# each beside the bytes kept; and characters fixed after one in A0, which A0 holds.
	yield screens([bm(16), bm(16), OFF, OFF])
	yield screens([bm(16), bm(16), cell(), cell()])
	yield screens([bm(16, cg_bank=0), bm(16, cg_bank=0), OFF, OFF])
	yield screens([bm(16), bm(16), OFF, OFF], reserved=(BITMAP_16_KEPT,) * BANKS)
	yield screens([bm(16, cg_bank=0), OFF, screen(pn_size=PN_SIZE, cg_size=BANK_SIZE // 4, cg_bank=0), OFF])
	# Four 256-colour screens with the CPU in every bank, in hi-res and not; one CPU bank too many in hi-res.
	four = [cell(colours=256), cell(colours=256), cell(colours=256), cell(colours=256)]
	yield screens(four, cpu_banks=(0, 1, 2, 3))
	yield screens(four, hires=True, cpu_banks=(0, 1, 2, 3))
	yield screens([cell(colours=256), cell(colours=256), cell(colours=256), OFF], hires=True, cpu_banks=(1,))
	# The vertical cell scroll on both screens, the table in a fixed bank, NBG0 reduced.
	yield screens([cell(colours=16, reduction=2, vcs=True), cell(colours=256, vcs=True), OFF, OFF],
		vcs_size=VCS_SIZE, vcs_bank=3)
	yield screens([cell(colours=16, reduction=2, vcs=True), cell(colours=256, vcs=True), OFF, OFF],
		hires=True, vcs_size=VCS_SIZE, vcs_bank=3)
	# The VRAM a program keeps (#179). The layer2d scene's fixed banks beside dbgio's bytes: B1 has the room.
	yield screens([cell(pn_bank=2, cg_bank=0), cell(pn_bank=3, cg_bank=1), OFF, OFF], reserved=DBGIO_KEPT)
	# A bit map of two banks: planned around B1; fixed from B0 it runs into the bytes kept; two have no room.
	yield screens([bm(32768), OFF, OFF, OFF], reserved=DBGIO_KEPT)
	yield screens([bm(32768, cg_bank=2), OFF, OFF, OFF], reserved=DBGIO_KEPT)
	yield screens([bm(32768), bm(32768), OFF, OFF], reserved=DBGIO_KEPT)
	# Characters that fill what dbgio leaves of B1 to the byte, and one byte more.
	left = BANK_SIZE - DBGIO_KEPT[3]
	yield screens([screen(pn_size=PN_SIZE, cg_size=left, cg_bank=3), OFF, OFF, OFF], reserved=DBGIO_KEPT)
	yield screens([screen(pn_size=PN_SIZE, cg_size=left + 1, cg_bank=3), OFF, OFF, OFF], reserved=DBGIO_KEPT)
	# Characters too large for what dbgio leaves of B1 go to the other banks.
	large = screen(pn_size=PN_SIZE, cg_size=left + PN_SIZE // 2)
	yield screens([large, large, OFF, OFF], reserved=DBGIO_KEPT)
	# Four screens that fill VRAM to the byte with nothing kept, two pages in each of two banks (#341): with
	# dbgio's bytes NBG3's data has no room.
	paged = screen(pn_size=PN_SIZE, cg_size=BANK_SIZE - 2 * PN_SIZE)
	unpaged = screen(pn_size=PN_SIZE, cg_size=BANK_SIZE)
	yield screens([paged, paged, unpaged, unpaged])
	yield screens([paged, paged, unpaged, unpaged], reserved=DBGIO_KEPT)
	# Nor with the back screen table's word alone. Three that fill a bank each, with A0's end kept: the plan
	# with nothing kept fills A0, this one goes around it.
	yield screens([paged, paged, unpaged, unpaged], reserved=(0, 0, 0, BACK_KEPT))
	yield screens([WHOLE, WHOLE, WHOLE, OFF], reserved=(DBGIO_KEPT[3], 0, 0, 0))
	# Four that fill a bank each fit only with a page in every bank: Figure 3.3 refuses them (its cases below
	# say what is named), and with dbgio's bytes they don't fit at all.
	yield screens([WHOLE, WHOLE, WHOLE, WHOLE], reserved=DBGIO_KEPT)
	# Bytes kept in every bank; a bank and all of VRAM kept whole; the CPU in the bank dbgio is in.
	yield screens(four, reserved=(BACK_KEPT, PN_SIZE, 2 * PN_SIZE, DBGIO_KEPT[3]))
	yield screens(four, reserved=(BANK_SIZE, 0, 0, 0))
	yield screens(four, reserved=(BANK_SIZE, BANK_SIZE, BANK_SIZE, BANK_SIZE))
	yield screens(four, cpu_banks=(3,), reserved=DBGIO_KEPT)
	# Characters of a whole bank, and bytes kept in every bank but A0: the page has to go beside bytes kept,
	# a bank no search may take for one more empty bank like A0.
	yield screens([screen(pn_size=PN_SIZE, cg_size=BANK_SIZE), OFF, OFF, OFF],
		reserved=(0, DBGIO_KEPT[3], DBGIO_KEPT[3], DBGIO_KEPT[3]))


# dbgio beside a program's screens (#345), each set with what must be named, read from the pages cited and not
# from any search: None for a set that can be fed beside dbgio's NBG3.
def dbgio_cases():
	page = lambda **kw: screen(pn_size=PN_SIZE, cg_size=CELLS * CELL_BYTES[kw.get("colours", 16)], **kw)
	with_dbgio = lambda nbg, **kw: screens(nbg, dbgio=True, **kw)
	for hires in (False, True):
		# dbgio alone, with nothing kept and with more kept than its bytes, up to the whole bank.
		for kept in (0, DBGIO_BYTES, BANK_SIZE):
			yield with_dbgio([OFF, OFF, OFF, OFF], hires=hires, reserved=(0, 0, 0, kept)), None
		yield with_dbgio([page(), page(colours=256), page(), OFF], hires=hires), None
		# The program's NBG3, whatever else is asked.
		yield with_dbgio([OFF, OFF, OFF, page()], hires=hires), (DBGIO_NBG, "dbgio")
		yield with_dbgio([page(bitmap=True, vcs=True), OFF, OFF, page()], hires=hires), (DBGIO_NBG, "dbgio")
		# Figure 3.3 (p. 33): dbgio's pattern names are in B1, so the program's go anywhere but A1.
		for bank in range(BANKS):
			yield (with_dbgio([page(pn_bank=bank), OFF, OFF, OFF], hires=hires),
				(DBGIO_NBG, "reads") if bank == 1 else None)
		# Characters and bit maps go in A1 all the same.
		yield with_dbgio([page(cg_bank=1), OFF, OFF, OFF], hires=hires), None
		yield with_dbgio([screen(bitmap=True, cg_size=BANK_SIZE, cg_bank=1), OFF, OFF, OFF], hires=hires), None
		# A0 kept whole: without dbgio the plan takes A1 for the pattern names.
		yield with_dbgio([page(), page(), OFF, OFF], hires=hires, reserved=(BANK_SIZE, 0, 0, 0)), None
		# Only A1 and B1 hold anything. B1 takes the names, or with no room there they can't be read.
		yield with_dbgio([page(), OFF, OFF, OFF], hires=hires, reserved=(BANK_SIZE, 0, BANK_SIZE, 0)), None
		yield with_dbgio([page(), OFF, OFF, OFF], hires=hires, reserved=(BANK_SIZE, 0, BANK_SIZE, BANK_SIZE)), \
			(DBGIO_NBG, "reads")
		# p. 61: 2048 and 32,768 colours on NBG1 take NBG3 off, and on NBG0 NBG2 only. NBG0's is a bit map, of
		# two banks: in hi-res Table 3.4 has three timings for a cell screen, and these colours read four.
		for colours in (2048, 32768):
			yield with_dbgio([OFF, page(colours=colours), OFF, OFF], hires=hires), (DBGIO_NBG, "display")
			yield with_dbgio([screen(bitmap=True, colours=colours, cg_size=2 * BANK_SIZE), OFF, OFF, OFF],
				hires=hires), None
		# Table 5.2 (p. 130): NBG1 up to 1/4 at 16 colours or up to 1/2 at 256 takes NBG3 off, not up to 1/2 at 16.
		yield with_dbgio([OFF, page(reduction=4), OFF, OFF], hires=hires), (DBGIO_NBG, "display")
		yield with_dbgio([OFF, page(colours=256, reduction=2), OFF, OFF], hires=hires), (DBGIO_NBG, "display")
		yield with_dbgio([OFF, page(reduction=2), OFF, OFF], hires=hires), None
	# p. 61: 16,770,000 colours on NBG0 take NBG1 to NBG3 off.
	yield with_dbgio([page(colours=16770000), OFF, OFF, OFF]), (DBGIO_NBG, "display")
	# p. 31: four timings in hi-res. dbgio's two reads leave two in B1: one screen at 16 colours takes them and
	# two can't. In a normal mode they can.
	in_b1 = page(pn_bank=DBGIO_BANK, cg_bank=DBGIO_BANK)
	yield with_dbgio([in_b1, OFF, OFF, OFF], hires=True), None
	yield with_dbgio([in_b1, OFF, in_b1, OFF], hires=True), (DBGIO_NBG, "reads")
	yield with_dbgio([in_b1, OFF, in_b1, OFF]), None
	# The CPU in B1 needs one timing more (p. 35): with dbgio and a screen hi-res has none left.
	yield with_dbgio([OFF, OFF, OFF, OFF], hires=True, cpu_banks=(DBGIO_BANK,)), None
	yield with_dbgio([in_b1, OFF, OFF, OFF], hires=True, cpu_banks=(DBGIO_BANK,)), (DBGIO_BANK, "cpu")
	# Data that fills what dbgio leaves of B1 to the byte, with nothing kept by the program, and one byte more.
	left = BANK_SIZE - DBGIO_BYTES
	yield with_dbgio([screen(pn_size=PN_SIZE, cg_size=left, cg_bank=DBGIO_BANK), OFF, OFF, OFF]), None
	yield with_dbgio([screen(pn_size=PN_SIZE, cg_size=left + 1, cg_bank=DBGIO_BANK), OFF, OFF, OFF]), (0, "space")


# The CPU's timings and the other half of its VRAM (#1038), each set with what must be named, read from the console's
# rule (VRAMS above) and the tables, not from any search: None for a set that can be fed.
def cpu_cases():
	page = lambda **kw: screen(pn_size=PN_SIZE, cg_size=CELLS * CELL_BYTES[kw.get("colours", 16)], **kw)
	# The set of #1038: two screens of 256 colours in A0, one of 16 in A1, the three pages in B0 and a fourth screen
	# whole in B1, with the CPU in both halves of VRAM-B. Then with the CPU in each of the halves alone.
	act = [page(colours=256, pn_bank=2, cg_bank=0), page(pn_bank=2, cg_bank=1), page(colours=256, pn_bank=2, cg_bank=0),
		page(pn_bank=3, cg_bank=3)]
	yield screens(act, cpu_banks=(2, 3)), None
	yield screens(act, cpu_banks=(2,)), None
	yield screens(act, cpu_banks=(3,)), None
	# The CPU in all four banks: A0 and A1 have four free timings and more in common.
	yield screens(act, cpu_banks=range(BANKS)), None
	# The same with dbgio's text in the fourth screen's place, and the CPU in the pages' bank.
	yield screens(act[:3] + [OFF], cpu_banks=(2,), dbgio=True), None
	for first, second in VRAMS:
		away = (first + 2) % BANKS
		for full, cpu in ((first, second), (second, first)):
			# Two screens of 2048 colours fill a bank's eight timings, four each (Table 3.3): the CPU has none in the
			# other half, which holds nothing. It has them in the other VRAM, beside the pattern names.
			full_of = [page(colours=2048, pn_bank=away, cg_bank=full), page(colours=2048, pn_bank=away, cg_bank=full),
				OFF, OFF]
			yield screens(full_of), None
			yield screens(full_of, cpu_banks=(cpu,)), (cpu, "cpu")
			yield screens(full_of, cpu_banks=(away, OTHER_HALF[away])), None
			# In hi-res two of 256 colours fill the four, two each.
			in_hires = [page(colours=256, pn_bank=away, cg_bank=full), page(colours=256, pn_bank=away, cg_bank=full),
				OFF, OFF]
			yield screens(in_hires, hires=True), None
			yield screens(in_hires, hires=True, cpu_banks=(cpu,)), (cpu, "cpu")
			yield screens(in_hires, hires=True, cpu_banks=(away,)), None
			# Seven timings in one half and one read in the other, which has to be at one of the seven. The seventh is
			# a pattern name's, so the other screens' are in the bank Figure 3.3 leaves beside it.
			beside = OTHER_HALF[(full + 2) % BANKS]
			seven = [page(colours=2048, pn_bank=beside, cg_bank=full), page(colours=256, pn_bank=beside, cg_bank=full),
				OFF, page(pn_bank=full, cg_bank=cpu)]
			yield screens(seven, cpu_banks=(cpu,)), None
			yield screens(seven, cpu_banks=(first, second)), None
			# The vertical cell scroll's read (Figure 3.5: NBG0's at T0 or T1) in the other half.
			yield screens([page(vcs=True, pn_bank=away, cg_bank=away), OFF, OFF, OFF], vcs_size=VCS_SIZE, vcs_bank=full,
				cpu_banks=(cpu,)), None
	# In hi-res dbgio's two reads and a screen's two fill B1: the CPU has no timing in B0 either. With the screen's
	# data the plan's to place, it goes elsewhere.
	in_b1 = page(pn_bank=DBGIO_BANK, cg_bank=DBGIO_BANK)
	yield screens([in_b1, OFF, OFF, OFF], hires=True, dbgio=True), None
	yield screens([in_b1, OFF, OFF, OFF], hires=True, dbgio=True, cpu_banks=(2,)), (2, "cpu")
	yield screens([page(), OFF, OFF, OFF], hires=True, dbgio=True, cpu_banks=(2,)), None


# Screens that read the same characters (#1057), each set with what must be named, read from the tables and the
# banks' sizes, not from any search: None for a set that can be fed. A pair of sets differs only in the sharing.
def shared_cases():
	page = lambda **kw: screen(pn_size=PN_SIZE, cg_size=CELLS * CELL_BYTES[kw.get("colours", 16)], **kw)
	# #1057's: 1,024 tiles of 16x16 dots and 256 colours, 40000H bytes, two banks, read by NBG0 and NBG1. Nothing
	# shared, their characters take all four banks and the pattern names have none. Shared, two banks are left.
	tiles = 1024 * 4 * CELL_BYTES[256]
	both = lambda shared, **kw: [screen(colours=256, pn_size=PN_SIZE, cg_size=tiles, **kw),
		screen(colours=256, pn_size=PN_SIZE, cg_size=tiles, cg_shared=shared, **kw), OFF, OFF]
	for hires in (False, True):
		yield screens(both(0), hires=hires), None
		yield screens(both(None), hires=hires), (1, "space")
		# Where the port has them: the characters from A0, the pattern names in B0.
		yield screens(both(0, pn_bank=2, cg_bank=0), hires=hires), None
		# dbgio's text beside them, then with B0 kept whole, which leaves the two pages B1: its four timings in hi-res
		# are the two pages' reads and dbgio's two.
		yield screens(both(0), hires=hires, dbgio=True), None
		yield screens(both(0), hires=hires, dbgio=True, reserved=(0, 0, BANK_SIZE, 0)), None
	yield screens(both(0), cpu_banks=(0, 1, 2, 3)), None
	# In hi-res the two take a bank's four timings (Table 3.3: two each), so its CPU has none.
	yield screens(both(0, pn_bank=2, cg_bank=0), hires=True, cpu_banks=(0,)), (0, "cpu")
	# The bank the sharer says isn't looked at: the characters' is their owner's.
	apart = both(0, cg_bank=0)
	yield screens([apart[0], dict(apart[1], cg_bank=2), OFF, OFF]), None
	# Four screens over one bank's bytes, with one bank to hold them; the same with nothing shared; and a byte more.
	whole = lambda size, **kw: [screen(pn_size=PN_SIZE, cg_size=size), screen(pn_size=PN_SIZE, cg_size=size,
		cg_shared=0), screen(pn_size=PN_SIZE, cg_size=size, cg_shared=0), screen(pn_size=PN_SIZE, cg_size=size,
		cg_shared=0)]
	kept = (BANK_SIZE, BANK_SIZE - 4 * PN_SIZE, 0, BANK_SIZE)
	yield screens(whole(BANK_SIZE), reserved=kept), None
	yield screens([dict(s, cg_shared=None) for s in whole(BANK_SIZE)], reserved=kept), (1, "space")
	yield screens(whole(BANK_SIZE + 1), reserved=kept), (0, "space")
	# The reads aren't shared. Two of 2048 colours fill a bank's eight timings (Table 3.3: four each). Four of 16, 16,
	# 256 and 256 colours read six, which a bank has in the normal modes and not in hi-res, where the fourth is named;
	# with characters of its own that one reads another bank.
	yield screens([page(colours=2048), page(colours=2048, cg_shared=0), OFF, OFF]), None
	four = lambda last: [page(), page(cg_shared=0), page(colours=256, cg_shared=0), page(colours=256, cg_shared=last)]
	yield screens(four(0)), None
	yield screens(four(0), hires=True), (3, "reads")
	yield screens(four(None), hires=True), None
	# One that reads the first bank of characters that go on into the next, and one that reads more than their owner:
	# the bytes are the most either reads, and the reads are in each one's own banks.
	some = lambda a, b: [screen(colours=256, pn_size=PN_SIZE, cg_size=a), screen(colours=256, pn_size=PN_SIZE,
		cg_size=b, cg_shared=0), OFF, OFF]
	for a, b in ((tiles, BANK_SIZE), (BANK_SIZE, tiles), (tiles, PN_SIZE), (3 * BANK_SIZE, tiles), (tiles, 3 * BANK_SIZE)):
		yield screens(some(a, b)), None
	yield screens(some(tiles, 4 * BANK_SIZE)), (1, "space")
	# The same bit map of two banks on both, with cells in the other two; then at 256 colours and at 16, half the bytes.
	picture = lambda shared: [screen(bitmap=True, colours=256, cg_size=2 * BANK_SIZE), screen(bitmap=True, colours=256,
		cg_size=2 * BANK_SIZE, cg_shared=shared), screen(pn_size=PN_SIZE, cg_size=BANK_SIZE), OFF]
	yield screens(picture(0)), None
	yield screens(picture(None)), (2, "space")
	yield screens([screen(bitmap=True, colours=256, cg_size=BANK_SIZE), screen(bitmap=True, colours=16,
		cg_size=BANK_SIZE // 2, cg_shared=0), OFF, OFF]), None
	# NBG1's alone, NBG2 and NBG3 over them.
	yield screens([OFF, page(), page(cg_shared=1), page(cg_shared=1)]), None
	# What can't be shared: its own, a later screen's, one that is off, one that shares, another format's.
	yield screens([page(cg_shared=0), OFF, OFF, OFF]), (0, "setting")
	yield screens([page(cg_shared=1), page(), OFF, OFF]), (0, "setting")
	yield screens([OFF, page(cg_shared=0), OFF, OFF]), (1, "setting")
	yield screens([page(), page(cg_shared=0), page(cg_shared=1), OFF]), (2, "setting")
	yield screens([screen(bitmap=True, cg_size=BANK_SIZE), page(cg_shared=0), OFF, OFF]), (1, "setting")
	yield screens([page(), screen(bitmap=True, cg_size=BANK_SIZE, cg_shared=0), OFF, OFF]), (1, "setting")
	# A screen that is off shares nothing, whatever it says.
	yield screens([page(), dict(OFF, cg_shared=3), OFF, OFF]), None


# Data that goes on into the next bank, and a bit map (#1067), each set with what must be named: both take a bank from
# its start (Table 4.11, p. 97), so the bit map can't be in that data's last bank, whatever its bytes leave free there.
def start_cases():
	tail = BANK_SIZE + BANK_SIZE // 4
	picture = screen(bitmap=True, cg_size=BANK_SIZE // 2)
	cells = screen(pn_size=PN_SIZE, cg_size=BANK_SIZE // 2)
	long = screen(colours=256, pn_size=PN_SIZE, cg_size=tail)
	two = (0, 0, BANK_SIZE, BANK_SIZE)
	# Two banks: the bytes of all three pieces are under them, and the bit map has no bank of its own. A third gives it
	# one. Cells of as many bytes go in the two, which they fill with the two pages.
	yield screens([picture, long, OFF, OFF], reserved=two), (1, "space")
	yield screens([picture, long, OFF, OFF], reserved=(0, 0, 0, BANK_SIZE)), None
	yield screens([cells, long, OFF, OFF], reserved=two), None
	# The same asked for by the bank: the bit map in the last bank of the data, and in another one.
	yield screens([dict(picture, cg_bank=1), dict(long, cg_bank=0), OFF, OFF]), (1, "space")
	yield screens([dict(picture, cg_bank=2), dict(long, cg_bank=0), OFF, OFF]), None


# One combination in SHARED_STEP with every screen that can sharing the first displayed one's characters (#1057).
SHARED_STEP = 19


def shared_combinations():
	for sc in itertools.islice(combinations(), 0, None, SHARED_STEP):
		nbg = list(sc["nbg"])
		first = next((n for n, s in enumerate(nbg) if s["on"]), None)
		for n in range(SCREENS):
			if first is not None and n > first and nbg[n]["on"] and nbg[n]["bitmap"] == nbg[first]["bitmap"]:
				nbg[n] = dict(nbg[n], cg_shared=first)
		if any(s["cg_shared"] is not None for s in nbg):
			yield dict(sc, nbg=nbg)


# One combination in CPU_STEP with the CPU in the banks of each mask in turn, the fifteen of them (#1038). Counted with
# this step (1,548 sets), every option of every screen in both modes is there, each with five masks at least.
CPU_STEP = 23


def cpu_combinations():
	masks = itertools.cycle(range(1, 1 << BANKS))
	for sc, mask in zip(itertools.islice(combinations(), 0, None, CPU_STEP), masks):
		yield dict(sc, cpu_banks={b for b in range(BANKS) if mask & (1 << b)})


# One combination in DBGIO_STEP of the ones with NBG3 off, with dbgio started: with NBG3 on, they are all one
# refusal, which dbgio_cases has. Counted with this step (1,079 sets), the sample holds every option of the
# other three screens in both modes (41 or 36, 36 and 3), and 280 sets have no fault of a setting or the display.
DBGIO_STEP = 11


def dbgio_combinations():
	free = (sc for sc in combinations() if not sc["nbg"][DBGIO_NBG]["on"])
	for sc in itertools.islice(free, 0, None, DBGIO_STEP):
		yield dict(sc, dbgio=True)


# One combination in KEPT_STEP with dbgio's bytes kept: the whole list again would double the test's time for
# sets whose data is mostly far from B1's end. Counted with this step, the sample holds every option of every
# screen in both modes (77, 72, 6 and 6 of them, as the whole list does).
KEPT_STEP = 7


def kept_cases():
	for sc in itertools.islice(combinations(), 0, None, KEPT_STEP):
		yield dict(sc, reserved=DBGIO_KEPT)


def all_cases():
	return itertools.chain(combinations(), extra_cases(), (sc for sc, _ in figure_3_3_cases()),
		(sc for sc, _ in dbgio_cases()), dbgio_combinations(), kept_cases(), (sc for sc, _ in cpu_cases()),
		cpu_combinations(), (sc for sc, _ in shared_cases()), shared_combinations(),
		(sc for sc, _ in start_cases()))


# One line a set of screens, as plane_banks_test reads it: <hires>, then per screen <on> <bitmap> <colours>
# <reduction> <vcs> <pn_size> <cg_size> <pn_bank> <cg_bank> <cg_shared> (sizes in hex, a bank 0-3 or "-" for the
# plan's choice, the screen whose characters these are or "-" for its own, #1057), then <vcs_size> <vcs_bank> <cpu banks, a mask in hex> <dbgio> and the bytes kept at the end of A0,
# A1, B0 and B1 (hex). The test writes the line back with its answer after it:
#   plan <pn bank> <cg bank> (x4, "-" for none) <vcs bank|-> <A0> <A1> <B0> <B1>   (the words in hex, T0 first)
#   refused <screen or bank> <setting|display|space|reads|cpu|dbgio>
#   control <the same as a plan>: a plan of the layer's with one read moved where the rules forbid it, which
#   the layer's own check refused and the rules must refuse too.
#   names <the same as a plan>: a plan of the layer's with one screen's pattern names moved where only Figure
#   3.3 forbids them (#341): the layer's check refused it, and the rules must refuse it for that alone.
#   taken <the same as a plan>: a plan of the layer's with a timing more given to the CPU, one the other half of its
#   VRAM has a read at (#1038): the layer's check refused it, and the rules must refuse it for that alone.
#   full <the same as a plan>: a plan of the layer's, its set's line with every byte past the data of one
#   bank kept: the layer's check passed it and the rules must too.
#   kept <the same as a plan>: the same with one byte more kept, the data's last: the layer's check refused
#   it, and the rules must refuse it and pass the plan with nothing kept (#179).
FIELDS_SCREEN = 10
FIELDS_TAIL = 4
FIELDS = 1 + SCREENS * FIELDS_SCREEN + FIELDS_TAIL + BANKS

# plane_banks_test's argument that makes an assert it doesn't expect fire, and the code it must end with
# then (plane_banks_test.c's ASSERT_CONTROL and EXIT_ASSERT, #190).
ASSERT_CONTROL = "--assert-control"
EXIT_ASSERT = 3


def _bank_field(b):
	return "-" if b is None else str(b)


def encode(sc):
	fields = [str(int(sc["hires"]))]
	for s in sc["nbg"]:
		fields += [str(int(s["on"])), str(int(s["bitmap"])), str(s["colours"]), str(s["reduction"]),
			str(int(s["vcs"])), "%X" % s["pn_size"], "%X" % s["cg_size"], _bank_field(s["pn_bank"]),
			_bank_field(s["cg_bank"]), _bank_field(s["cg_shared"])]
	fields += ["%X" % sc["vcs_size"], _bank_field(sc["vcs_bank"]), "%X" % sum(1 << b for b in sc["cpu_banks"]),
		str(int(sc["dbgio"]))]
	fields += ["%X" % kept for kept in sc["reserved"]]
	return " ".join(fields)


def decode(fields):
	bank = lambda f: None if f == "-" else int(f)
	nbg = []
	for n in range(SCREENS):
		f = fields[1 + FIELDS_SCREEN * n:1 + FIELDS_SCREEN * (n + 1)]
		nbg.append(screen(on=f[0] == "1", bitmap=f[1] == "1", colours=int(f[2]), reduction=int(f[3]),
			vcs=f[4] == "1", pn_size=int(f[5], 16), cg_size=int(f[6], 16), pn_bank=bank(f[7]),
			cg_bank=bank(f[8]), cg_shared=bank(f[9])))
	tail = fields[FIELDS - BANKS - FIELDS_TAIL:FIELDS]
	mask = int(tail[2], 16)
	sc = screens(nbg, hires=fields[0] == "1", vcs_size=int(tail[0], 16), vcs_bank=bank(tail[1]),
		cpu_banks=[b for b in range(BANKS) if mask & (1 << b)], dbgio=tail[3] == "1",
		reserved=[int(f, 16) for f in tail[FIELDS_TAIL:]])
	return sc, fields[FIELDS:]


def main():
	ap = argparse.ArgumentParser(description=__doc__)
	ap.add_argument("--list", action="store_true", help="write every combination, one a line")
	ap.add_argument("--check", metavar="FILE", help="check plane_banks_test's answers ('-': stdin) against the rules")
	ap.add_argument("--run", metavar="TEST", help="list the sets, run plane_banks_test on them and check its answers")
	args = ap.parse_args()
	if args.run:
		listed = "".join(encode(sc) + "\n" for sc in all_cases())
		run = subprocess.run([args.run], input=listed, capture_output=True, text=True)
		sys.stderr.write(run.stderr)
		if run.returncode != 0:
			print("FAIL plane_banks_test exited %d" % run.returncode)
		answers = run.stdout.splitlines()
		if len(answers) < len(listed.splitlines()):
			print("FAIL plane_banks_test answered %d of %d sets" % (len(answers), len(listed.splitlines())))
			return 1
		return (check_lines(answers) or read_cases(answers) or assert_control(args.run)) or \
			(1 if run.returncode != 0 else 0)
	if args.list:
		for sc in all_cases():
			print(encode(sc))
		return 0
	if args.check:
		return check_file(args.check)
	ap.print_help()
	return 2


def read_cases(answers):
	"""plane_banks_test's answers to Figure 3.3's sets (#341), to dbgio's (#345), to the CPU's timings' (#1038) and to
	the shared characters' (#1057), and this script's own, against what the pages, or the console, say of each: the two searches agreeing would not show a rule both lack. 0, or 1 with
	a FAIL line each."""
	given = {}
	for line in answers:
		fields = line.split()
		if len(fields) > FIELDS and fields[FIELDS] in ("plan", "refused"):
			given[" ".join(fields[:FIELDS])] = fields[FIELDS:]
	lists = (("Figure 3.3", figure_3_3_cases), ("dbgio", dbgio_cases), ("the CPU's timings", cpu_cases),
		("shared characters", shared_cases), ("data over two banks", start_cases))
	return max([_read_cases(given, name, cases) for name, cases in lists])


def _read_cases(given, name, cases):
	bad = fed = named = 0
	for sc, want in cases():
		answer = given.get(encode(sc), ["nothing"])
		layer = (int(answer[1]), answer[2]) if answer[0] == "refused" else None if answer[0] == "plan" else answer
		fed += want is None
		named += want is not None
		for who, says in (("the layer", layer), ("the rules", refusal(sc))):
			if says != want:
				bad += 1
				print("FAIL %s: %s say %s, the set read from the manual %s" % (encode(sc), who, says or "a plan",
					want or "a plan"))
	print("%s: %d sets with a plan, %d refused, %d wrong" % (name, fed, named, bad))
	return 1 if bad or not fed or not named else 0


def assert_control(test):
	"""The control of what a failed assert does in plane_banks_test (#190): one the test doesn't expect, made
	to fire, must end it with EXIT_ASSERT and its text on stderr. 0, or 1 with a FAIL line."""
	run = subprocess.run([test, ASSERT_CONTROL], input="", capture_output=True, text=True)
	if run.returncode != EXIT_ASSERT or "assert" not in run.stderr:
		print("FAIL the assert control: plane_banks_test exited %d, not %d, saying: %s"
			% (run.returncode, EXIT_ASSERT, run.stderr.strip() or "nothing"))
		return 1
	print("the assert control: plane_banks_test exited %d on %s" % (run.returncode, run.stderr.strip()))
	return 0


def _plan_of(answer):
	banks = answer[:9]
	plan = {"bank": {}, "slots": slots_of([int(w, 16) for w in answer[9:13]])}
	for n in range(SCREENS):
		if banks[2 * n] != "-":
			plan["bank"][("pn", n)] = int(banks[2 * n])
		if banks[2 * n + 1] != "-":
			plan["bank"][("cg", n)] = int(banks[2 * n + 1])
	if banks[8] != "-":
		plan["bank"][("vcs", None)] = int(banks[8])
	return plan


def check_file(path):
	with (sys.stdin if path == "-" else open(path)) as f:
		return check_lines(f.read().splitlines())


def check_lines(lines):
	"""Each line: a set of screens and the layer's answer. A plan must pass check(); a refusal must be one
	plan_for() can't beat, naming what refusal() names; a control must fail check(), and one of Figure
	3.3 (names) or of the CPU's timings (taken) for that rule alone. A plan with the bytes past its data kept (full) must pass check();
	with one byte more kept (kept) it must fail check() and pass it with nothing kept. The test's own FAIL
	lines count as faults."""
	bad = 0
	count = {"plan": 0, "refused": 0, "control": 0, "names": 0, "taken": 0, "full": 0, "kept": 0}
	for line in lines:
		fields = line.split()
		if not fields:
			continue
		if fields[0] == "FAIL":
			bad += 1
			print(line)
			continue
		sc, answer = decode(fields)
		kind = answer[0]
		count[kind] += 1
		if kind in ("plan", "control", "names", "taken", "full", "kept"):
			faults = check(sc, _plan_of(answer[1:]))
			if kind in ("plan", "full") and faults:
				bad += 1
				print("FAIL %s: %s" % (line.strip(), "; ".join(faults)))
			elif kind in ("control", "kept") and not faults:
				bad += 1
				print("FAIL %s: a control the rules let through" % line.strip())
			elif kind == "names" and (not faults or faults != pattern_name_bank_faults(sc, _plan_of(answer[1:]))):
				bad += 1
				print("FAIL %s: a control of Figure 3.3 alone, and the rules say: %s"
					% (line.strip(), "; ".join(faults) or "nothing"))
			elif kind == "taken" and (not faults or faults != cpu_timing_faults(sc, _plan_of(answer[1:]))):
				bad += 1
				print("FAIL %s: a control of the CPU's timings alone, and the rules say: %s"
					% (line.strip(), "; ".join(faults) or "nothing"))
			elif kind == "kept":
				other = check(dict(sc, reserved=(0,) * BANKS), _plan_of(answer[1:]))
				if other:
					bad += 1
					print("FAIL %s: refused with nothing kept too: %s" % (line.strip(), "; ".join(other)))
		else:
			want = refusal(sc)
			got = (int(answer[1]), answer[2])
			if want is None:
				bad += 1
				plan = plan_for(sc)
				print("FAIL %s: refused, and the rules have a plan %s"
					% (line.strip(), " ".join("%08X" % w for w in words(plan["slots"]))))
			elif got != want:
				bad += 1
				print("FAIL %s: names %s %s, the rules name %s %s" % (line.strip(), got[0], got[1], want[0], want[1]))
	print("%d plans, %d refused, %d controls, %d names, %d taken, %d full, %d kept, %d wrong" % (count["plan"],
		count["refused"], count["control"], count["names"], count["taken"], count["full"], count["kept"], bad))
	return 1 if bad or not all(count.values()) else 0


if __name__ == "__main__":
	sys.exit(main())
