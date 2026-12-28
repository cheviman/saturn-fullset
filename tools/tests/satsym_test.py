#!/usr/bin/env python3
"""
Name:         satsym_test.py
Description:  Test satsym against the toolchain's own readers: addr2line for the source lines and, with -f -i,
              for the functions inlined at each address and the lines of their calls (#398), readelf for the
              functions and the unwind rules, at every address of every function.
Version:      0.7.0
Created:      18-11-2026
Modified:     24-12-2026 (0.6.2: embed refuses a program without the table's reader, #1033)
              28-12-2026 (0.7.0: embed and a stack in high work RAM, #1128)
              24-12-2026 (0.6.1: addr2line is asked again for the addresses that differ, #398)
              02-12-2026 (#398: the inlined functions)
              14-12-2026 (0.5.0: embed's --limit by a symbol's name, #552)
              21-12-2026 (0.6.0: the overlays' functions left out, and embed past low work RAM's code, #905)
Author:       Sebastian Toyos

Usage: satsym_test.py <satsym> <toolchain prefix, e.g. .../bin/sh2eb-elf-> [<elf>...]

It builds its own program with the SH-2 toolchain (the shapes of code a stack walk has to get through,
at -O2 and at -Og, among them libgcc's __udivdi3 and an assembly function whose rows are only in
.eh_frame, #397) and also checks any ELF given (an SDK sample's, say). Exit 77 (ctest's skip) when
the toolchain isn't there.

Why addr2line and readelf: they are binutils' readers of the same DWARF, written by other people. A test
against satsym's own output would fossilize its bugs. addr2line's rule for an address (the last row at
an address wins, a row holds up to the next one) was checked against the line table on hello and tga
before satsym was written: 10,117 and 10,301 addresses, no difference.

The inlined functions (#398): at every address, the frames addr2line -f -i lists (each inlined call's function with
its own line, then the function it is in with the line of the call) are the ones satsym's table gives: lookup's last
column, the calls innermost first, and the address's line and function. addr2line is asked
again for the addresses that differ, and its longest answer is the one that counts: binutils 2.44's leaves calls out at
random (demo3d's 0x06007b0c alone, 12 runs: 8 functions in 9 and 6 in 3), and never adds one. The out-of-line
function's name is the symbol's, as the crash screen prints it (cut at its first '.', so foo.constprop.0 is foo); addr2line's is DWARF's.
"""

import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

PROGRAM = r"""
// satsym_test's program: the shapes of code a stack walk has to get through.
#include <stdint.h>

volatile uint32_t sink;

// Inlined: its lines show up inside its callers, under their symbol, and its name is a frame of its own (#398).
static inline uint32_t inl(uint32_t x)
{
	return x * 3u + 1u;
}

// Inlined into an inlined function, twice: two levels of calls at one address (#398).
static inline __attribute__((always_inline)) uint32_t inl_inner(uint32_t x)
{
	return (x << 2) ^ sink;
}

static inline __attribute__((always_inline)) uint32_t inl_outer(uint32_t x)
{
	return inl_inner(x) + inl_inner(x + 7u);
}

// A leaf: no frame, PR never saved.
__attribute__((noinline)) static uint32_t leaf(uint32_t x)
{
	return x ^ 0x55u;
}

// A big frame: the CFA moves far from r15.
__attribute__((noinline)) uint32_t big_frame(uint32_t n)
{
	volatile uint32_t buf[64];
	for(uint32_t i = 0; i < 64; i++)
		buf[i] = i * n;
	return buf[n & 63] + leaf(n);
}

// A variable-length array: the function keeps a frame pointer, so the CFA is r14's.
__attribute__((noinline)) uint32_t with_vla(uint32_t n)
{
	volatile uint8_t v[n + 1];
	v[0] = (uint8_t)n;
	return v[0] + big_frame(n);
}

__attribute__((noinline)) uint32_t recurse(uint32_t n)
{
	return n == 0 ? leaf(1) : inl(recurse(n - 1));
}

__attribute__((noinline)) uint32_t nested(uint32_t n)
{
	return inl_outer(n) - inl_outer(n * 5u);
}

// libgcc's division: assembly, with no unwind rows.
uint32_t divide(uint32_t a, uint32_t b)
{
	return a / b;
}

// libgcc's 64-bit division, __udivdi3: C built with exceptions, its rows only in .eh_frame (#397).
__attribute__((noinline)) uint64_t divide64(uint64_t a, uint64_t b)
{
	return a / b;
}

// cfi.s: assembly whose plain .cfi lines gas writes to .eh_frame (#397).
uint32_t cfi_asm(uint32_t n);

void start(void)
{
	sink = recurse(5) + with_vla(sink) + divide(sink, 7) + (uint32_t)divide64(sink, 7) + cfi_asm(sink) + nested(sink);
	for(;;) {
	}
}
"""

# An assembly function with plain .cfi lines, which gas writes to .eh_frame (#397): it saves PR and r14 and keeps a
# frame pointer, so its rows move the CFA from r15 to r14 and back. A file of its own: gcc -g puts
# ".cfi_sections .debug_frame" at the top of the C file's assembly, which would send these rows there too.
CFI_ASM = r"""
	.text
	.global	_cfi_asm
	.type	_cfi_asm, @function
	.align	1
_cfi_asm:
	.cfi_startproc
	sts.l	pr, @-r15
	.cfi_def_cfa_offset 4
	.cfi_offset 17, -4
	mov.l	r14, @-r15
	.cfi_def_cfa_offset 8
	.cfi_offset 14, -8
	mov	r15, r14
	.cfi_def_cfa_register 14
	mov.l	.Lbig_frame, r0
	jsr	@r0
	nop
	mov	r14, r15
	.cfi_def_cfa_register 15
	mov.l	@r15+, r14
	.cfi_restore 14
	.cfi_def_cfa_offset 4
	lds.l	@r15+, pr
	.cfi_restore 17
	.cfi_def_cfa_offset 0
	rts
	nop
	.align	2
.Lbig_frame:
	.long	_big_frame
	.cfi_endproc
	.size	_cfi_asm, .-_cfi_asm
"""
# The functions whose rows are only in .eh_frame (#397): each must come out of satsym with unwind rows.
EH_FUNCTIONS = ("__udivdi3", "cfi_asm")

FAILURES = []
# How many times addr2line is asked again for the addresses that differ.
AGAIN = 12


def fail(msg):
	FAILURES.append(msg)
	print("FAIL " + msg)


def run(cmd, **kw):
	# A damaged table's names can have any byte, and one that isn't UTF-8 stopped the test on Linux.
	return subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", **kw)


def base(path):
	return path.replace("\\", "/").rsplit("/", 1)[-1]


# --- what the toolchain says --------------------------------------------------------------------------

def functions(prefix, elf):
	"""The functions satsym must keep, from readelf, by the rule functions.c documents: FUNC symbols in
	executable sections but an overlay's (#905), and GLOBAL ones with no type that aren't inside a FUNC with a size; one per
	address (FUNC first, then GLOBAL, then WEAK, then LOCAL, then the smaller name); a size of 0 runs to the next function or the section's end; a function is cut at the next one's
	start; one leading '_' off the name."""
	secs = {}
	for line in run([prefix + "readelf", "-SW", elf]).stdout.splitlines():
		m = re.match(r"^\s*\[\s*(\d+)\]\s+(.*?)\s+[A-Z_+0-9]+\s+([0-9a-f]{8})\s+[0-9a-f]{6,}\s+([0-9a-f]{6,})\s+\S+\s+(\S*)\s", line)
		if m:
			secs[int(m.group(1))] = (int(m.group(3), 16), int(m.group(4), 16),
				"X" in m.group(5) and not m.group(2).startswith(OVERLAY_PREFIX))
	syms = []
	for line in run([prefix + "readelf", "-sW", elf]).stdout.splitlines():
		m = re.match(r"^\s*\d+:\s+([0-9a-f]{8})\s+(\S+)\s+(FUNC|NOTYPE)\s+(\w+)\s+\w+\s+(\d+) (.*)$", line)
		if m and int(m.group(5)) in secs and secs[int(m.group(5))][2]:
			if m.group(3) == "NOTYPE" and m.group(4) != "GLOBAL":
				continue
			rank = {"GLOBAL": 0, "WEAK": 1, "LOCAL": 2}.get(m.group(4), 3)
			syms.append((int(m.group(1), 16), m.group(3), rank, m.group(6), int(m.group(2), 0), int(m.group(5))))
	syms.sort()	# "FUNC" comes before "NOTYPE"
	kept = []
	end = 0	# of the FUNC symbols kept so far
	for addr, kind, _, name, size, shndx in syms:
		if (kept and kept[-1][0] == addr) or (kind == "NOTYPE" and addr < end):
			continue
		if kind == "FUNC":
			end = max(end, addr + size)
		kept.append((addr, None, name, size, shndx))
	out = []
	for i, (addr, _, name, size, shndx) in enumerate(kept):
		nxt = kept[i + 1][0] if i + 1 < len(kept) else None
		if size == 0:
			sec_end = secs[shndx][0] + secs[shndx][1]
			size = (nxt if nxt is not None and nxt <= sec_end and kept[i + 1][4] == shndx else sec_end) - addr
		if nxt is not None and addr + size > nxt:
			size = nxt - addr
		if size > 0:
			out.append((addr, size, name[1:] if name.startswith("_") else name))
	return out


def lines(prefix, elf, addrs):
	r = run([prefix + "addr2line", "-e", elf], input="\n".join(f"{a:x}" for a in addrs) + "\n")
	out = {}
	for a, line in zip(addrs, r.stdout.splitlines()):
		path, _, num = line.split(" (discriminator")[0].rpartition(":")
		out[a] = ("?", 0) if path.startswith("??") or not num.isdigit() or num == "0" else (path, int(num))
	return out


def location(path, line, root):
	"""A file and line as satsym stores them: the path under root, or its bare name; "?" and 0 for none."""
	if path.startswith("??") or not line.isdigit() or line == "0":
		return ("?", 0)
	if root:
		p = path.replace("\\", "/")
		rr = root.replace("\\", "/").rstrip("/") + "/"
		return (p[len(rr):] if p.lower().startswith(rr.lower()) else base(p), int(line))
	return (base(path), int(line))


def inline_frames(prefix, elf, addrs, root):
	"""addr2line -f -i's frames at each address: [(function, (file, line))], innermost first (#398)."""
	r = run([prefix + "addr2line", "-f", "-i", "-a", "-e", elf], input="\n".join(f"{a:x}" for a in addrs) + "\n")
	out = {}
	frames = None
	lines = r.stdout.splitlines()
	i = 0
	while i < len(lines):
		if re.match(r"^0x[0-9a-f]+$", lines[i]):
			frames = out.setdefault(int(lines[i], 16), [])
			i += 1
			continue
		path, _, num = lines[i + 1].split(" (discriminator")[0].rpartition(":")
		frames.append((lines[i], location(path, num, root)))
		i += 2
	return out


def satsym_frames(row):
	"""The frames lookup's columns give an address, as the crash screen lists them: each inlined call's function at
	the line before it (the address's own for the innermost), then the symbol's, cut at its first '.', at the line of
	the outermost call."""
	frames = []
	where = (row[3], int(row[4]))
	for call in filter(None, row[6].split(";")) if len(row) > 6 else []:
		name, file, line = call.rsplit(",", 2)
		frames.append((name, where))
		where = (file, int(line))
	name = row[1]
	cut = name.find(".", 1)
	frames.append((name[:cut] if cut > 0 else name, where))
	return frames


def aliases(prefix, elf):
	"""Every FUNC symbol's name by its address, as satsym_frames writes a name (one leading '_' off, cut at its
	first '.'): GCC's identical code folding (-fipa-icf, LTO) leaves two functions on the same bytes, and which one
	the DWARF says the code is (addr2line's outermost frame) needn't be the one functions.c's rule keeps."""
	out = {}
	for line in run([prefix + "readelf", "-sW", elf]).stdout.splitlines():
		m = re.match(r"^\s*\d+:\s+([0-9a-f]{8})\s+\S+\s+FUNC\s+\w+\s+\w+\s+\d+ (.*)$", line)
		if m:
			out.setdefault(int(m.group(1), 16), set()).add(symbol_name(m.group(2)))
	return out


def symbol_name(name):
	"""An ELF symbol's name as satsym writes it: one leading '_' off, cut at its first '.' after that
	("__deinit.lto_priv.1" is "_deinit")."""
	name = name[1:] if name.startswith("_") else name
	cut = name.find(".", 1)
	return name[:cut] if cut > 0 else name


def frames_differ(want, got, outer=()):
	"""Why satsym's frames aren't addr2line's, or None. A function addr2line names "??" matches any name, and one
	with no DWARF name, which addr2line names by its ELF symbol, matches satsym's name as symbol_name() writes it
	(addr2line on Linux names hello's "__deinit.lto_priv.1" so), or its cut alone, where addr2line took the '_' off
	itself (demo3d's "_append_device.part.0.lto_priv.0" on Windows). Where there's no line either, addr2line's name is
	the nearest ELF symbol of any kind, a local assembler label among them (newlib's memcpy at hello's 0x0600445e is "L_even", a NOTYPE LOCAL), not the
	function: the name isn't compared there, the function table's test checks it. The outermost frame also takes
	any name in outer: the other functions on the same bytes (aliases())."""
	if len(want) != len(got):
		return f"{len(got)} frames, not {len(want)}"
	for i, ((wn, wl), (gn, gl)) in enumerate(zip(want, got)):
		names = (gn,) + (tuple(outer) if i == len(got) - 1 else ())
		if wl != gl or (wl != ("?", 0) and not {wn, symbol_name(wn), symbol_name("_" + wn)} & set(names) and not wn.startswith("??")):
			return f"{gn} {gl[0]}:{gl[1]}, not {wn} {wl[0]}:{wl[1]}"
	return None


def unwind(prefix, elf):
	"""Every FDE's rows from readelf --debug-dump=frames-interp: (start, end, [(loc, rule)]), where rule
	is the text satsym lookup prints."""
	fdes, cur, cols = [], None, None
	for line in run([prefix + "readelf", "--debug-dump=frames-interp", elf]).stdout.splitlines():
		m = re.search(r"FDE cie=\w+ pc=([0-9a-f]+)\.\.([0-9a-f]+)", line)
		if m:
			cur = [int(m.group(1), 16), int(m.group(2), 16), []]
			fdes.append(cur)
			cols = None
			continue
		# .eh_frame ends with "<offset> ZERO terminator" (#397): its offset isn't a row of the FDE before it.
		if re.search(r"\bCIE\b", line) or "ZERO terminator" in line:
			cur = None
			continue
		f = line.split()
		if cur is None or not f:
			continue
		if f[0] == "LOC":
			cols = f
		elif cols and re.match(r"^[0-9a-f]{8}$", f[0]):
			row = dict(zip(cols, f))
			ra, r14 = row.get("ra", "u"), row.get("r14", "u")
			rule = row["CFA"] + (" pr" if ra == "u" else " pr@" + ra[1:]) + (" r14" if r14 == "u" else " r14@" + r14[1:])
			cur[2].append((int(f[0], 16), rule))
	for d in fdes:
		if not d[2]:
			d[2].append((d[0], "r15+0 pr r14"))
	return fdes


def rule_at(fdes, fstart, fend, a):
	"""The rule readelf gives for an address; "none" unless one FDE holds the whole function and the
	CFA is r15's or r14's (what satsym can encode)."""
	for start, end, rows in fdes:
		if start <= fstart and fend <= end:
			rule = None
			for loc, r in rows:
				if loc <= a:
					rule = r
			if rule is None or not re.match(r"^r1[45]\+\d+ ", rule):
				return "none"
			if any(not re.match(r"^r1[45]\+\d+ ", r) for loc, r in rows if fstart <= loc < fend):
				return "none"
			return rule
	return "none"


# --- the checks -----------------------------------------------------------------------------------------

def lookup(satsym, table, addrs):
	r = run([satsym, "lookup", table], input="\n".join(f"{a:x}" for a in addrs) + "\n")
	if r.returncode != 0:
		fail(f"lookup {table}: exit {r.returncode}: {r.stderr.strip()}")
		return {}
	out = {}
	for line in r.stdout.splitlines():
		p = line.split("\t")
		out[int(p[0], 16)] = p
	return out


def check_elf(satsym, prefix, elf, work, root=None):
	name = os.path.basename(elf)
	table = os.path.join(work, name + ".jsym")
	cmd = [satsym, "build", elf, table] + (["--root", root] if root else [])
	r = run(cmd)
	if r.returncode != 0 or not r.stdout.startswith("satsym: "):
		fail(f"build {name}: exit {r.returncode}: {r.stdout.strip()} {r.stderr.strip()}")
		return
	funcs = functions(prefix, elf)
	addrs = [a for start, size, _ in funcs for a in range(start, start + size, 2)]
	ref_lines = lines(prefix, elf, addrs)
	fdes = unwind(prefix, elf)
	got = lookup(satsym, table, addrs)
	errors = []
	for start, size, fname in funcs:
		for a in range(start, start + size, 2):
			g = got.get(a)
			path, line = ref_lines[a]
			if root and path != "?":
				p = path.replace("\\", "/")
				rr = root.replace("\\", "/").rstrip("/") + "/"
				file = p[len(rr):] if p.lower().startswith(rr.lower()) else base(p)
			else:
				file = base(path) if path != "?" else "?"
			want = [f"0x{a:08x}", fname, f"+0x{a - start:x}", file, str(line), rule_at(fdes, start, start + size, a)]
			if g is None or g[:6] != want:
				errors.append(f"0x{a:08x}: toolchain {want[1:]} / satsym {g[1:6] if g else None}")
	if errors:
		fail(f"{name}{' --root' if root else ''}: {len(errors)} of {len(addrs)} addresses differ; the first ones:\n    " + "\n    ".join(errors[:10]))
	else:
		print(f"ok   {name}{' --root ' + root if root else ''}: {len(funcs)} functions, {len(addrs)} addresses")
	# The inlined functions at every address (#398), against addr2line -f -i.
	ref_frames = inline_frames(prefix, elf, addrs, root)
	folded = aliases(prefix, elf)
	outer = lambda row: folded.get(int(row[0], 16) - int(row[2][1:], 16), set())
	line_errors = errors
	errors = []
	inlined = 0
	for _ in range(AGAIN):
		again = [a for a in addrs if a in got and frames_differ(ref_frames.get(a, []), satsym_frames(got[a]), outer(got[a]))]
		if not again:
			break
		for a, frames in inline_frames(prefix, elf, again, root).items():
			if len(frames) > len(ref_frames.get(a, [])):
				ref_frames[a] = frames
	for a in addrs:
		if a not in got:
			continue
		want = ref_frames.get(a, [])
		inlined += len(want) > 1
		why = frames_differ(want, satsym_frames(got[a]), outer(got[a]))
		if why:
			errors.append(f"0x{a:08x}: {why}")
	if errors:
		fail(f"{name}{' --root' if root else ''}: the inlined functions differ at {len(errors)} of {len(addrs)} addresses; the first ones:\n    " + "\n    ".join(errors[:10]))
	elif inlined == 0:
		fail(f"{name}: no address has an inlined function, so the frames' check reads nothing")
	else:
		print(f"ok   {name}{' --root ' + root if root else ''}: the frames at {len(addrs)} addresses, {inlined} with inlined functions")
	# Nor is that comparison vacuous: a table with its inline rows block zeroed must give other frames.
	if not root and not errors and inlined:
		data = bytearray(open(table, "rb").read())
		io, isz = int.from_bytes(data[48:52], "big"), int.from_bytes(data[52:56], "big")
		data[io:io + isz] = bytes(isz)
		bad = table + ".inline_control"
		open(bad, "wb").write(data)
		g3 = lookup(satsym, bad, addrs)
		differ = sum(frames_differ(ref_frames.get(a, []), satsym_frames(g3[a]), outer(g3[a])) is not None
			for a in addrs if a in g3)
		if differ == 0:
			fail(f"{name}: control: a table without inline rows gave the same frames")
		else:
			print(f"ok   {name}: control: without inline rows the frames differ at {differ} addresses")
	# The comparison isn't vacuous: a table with its line rows block zeroed must give other answers.
	if not root and not line_errors:
		data = bytearray(open(table, "rb").read())
		lo, ls = int.from_bytes(data[32:36], "big"), int.from_bytes(data[36:40], "big")
		data[lo:lo + ls] = bytes(ls)
		bad = table + ".control"
		open(bad, "wb").write(data)
		g2 = lookup(satsym, bad, addrs)
		if all(g2.get(a, [None] * 7)[3:5] == got[a][3:5] for a in addrs):
			fail(f"{name}: control: a table without line rows gave the same lines")
	# verify: the same ELF matches; a changed byte doesn't.
	if run([satsym, "verify", elf, table] + (["--root", root] if root else [])).returncode != 0:
		fail(f"verify {name}: the table it just built doesn't match")
	data = bytearray(open(table, "rb").read())
	data[-1] ^= 0xFF
	other = table + ".changed"
	open(other, "wb").write(data)
	if run([satsym, "verify", elf, other]).returncode != 1:
		fail(f"verify {name}: a changed table matched")
	# The same ELF gives the same bytes.
	again = table + ".again"
	run([satsym, "build", elf, again] + (["--root", root] if root else []))
	if open(again, "rb").read() != open(table, "rb").read():
		fail(f"build {name}: two builds of the same ELF differ")
	# A damaged table never crashes lookup.
	data = open(table, "rb").read()
	rnd = random.Random(25)
	sample = addrs[::max(1, len(addrs) // 50)]
	cases = [data[:n] for n in sorted(rnd.sample(range(len(data)), min(40, len(data))))]
	for _ in range(40):
		b = bytearray(data)
		b[rnd.randrange(len(b))] = rnd.randrange(256)
		cases.append(bytes(b))
	for i, c in enumerate(cases):
		path = os.path.join(work, f"{name}.bad{i}")
		open(path, "wb").write(c)
		r = run([satsym, "lookup", path], input="\n".join(f"{a:x}" for a in sample) + "\n")
		if r.returncode not in (0, 1):
			fail(f"lookup of a damaged table ({name}.bad{i}): exit {r.returncode}")
			break


def eh_rows(satsym, prefix, elf, work):
	"""#397: the functions whose rows are only in .eh_frame are in the program, and satsym gives each of them unwind
	rows at its last address, as readelf does. check_elf compares them address by address already; this names them,
	so that a program where the linker dropped .eh_frame, or a toolchain that moved them to .debug_frame, can't pass
	with "none" on both sides."""
	name = os.path.basename(elf)
	if ".eh_frame" not in run([prefix + "readelf", "-SW", elf]).stdout:
		fail(f"{name}: no .eh_frame, so #397's check reads nothing")
		return
	funcs = {fname: (start, size) for start, size, fname in functions(prefix, elf)}
	fdes = unwind(prefix, elf)
	table = os.path.join(work, name + ".jsym")
	for fname in EH_FUNCTIONS:
		if fname not in funcs:
			fail(f"{name}: {fname} isn't in the program")
			continue
		start, size = funcs[fname]
		last = start + size - 2
		want = rule_at(fdes, start, start + size, last)
		if want == "none":
			fail(f"{name}: readelf gives {fname} no rule satsym can hold, so it checks nothing")
			continue
		got = lookup(satsym, table, [last]).get(last)
		if got is None or got[5] != want:
			fail(f"{name}: {fname}'s rows are in .eh_frame; at its last address readelf gives {want}, satsym "
				f"{got[5] if got else None}")
		else:
			print(f"ok   {name}: {fname}'s rows from .eh_frame, {want} at its last address")


def damaged_elves(satsym, work):
	"""A damaged ELF is refused (exit 1), never a crash: truncated copies, and the section-name string
	table turned into SHT_NOBITS (a size with no bytes behind it)."""
	path = os.path.join(work, "prog-O2.elf")
	if not os.path.exists(path):
		return
	data = open(path, "rb").read()
	cases = {f"cut{n}": data[:n] for n in (0, 16, 52, 200, len(data) // 2, len(data) - 40)}
	shoff, shstrndx = int.from_bytes(data[32:36], "big"), int.from_bytes(data[50:52], "big")
	nobits = bytearray(data)
	nobits[shoff + shstrndx * 40 + 4:shoff + shstrndx * 40 + 8] = (8).to_bytes(4, "big")
	cases["nobits-shstrtab"] = bytes(nobits)
	for name, blob in cases.items():
		bad = os.path.join(work, f"damaged-{name}.elf")
		open(bad, "wb").write(blob)
		r = run([satsym, "build", bad, bad + ".jsym"])
		if r.returncode != 1:
			fail(f"build of a damaged ELF ({name}): exit {r.returncode}, expected 1")


# jsym.h's JSYM_EMBED_*: the program's word for its table (the mark, the size, the sum), and where the table goes.
# Code in low work RAM too (#502), and two overlays at one address (#905), below the program and out of its binary as
# saturn.cmake's objcopy leaves them: embed starts the binary at the program's code, and the table names the code in
# low work RAM and neither overlay's.
EMBED_PROGRAM = r"""
.section .text
.global _start
_start:
	bra	_start
	nop
.global _jsym_open
_jsym_open:
	rts
	nop
.align 2
.global ___crash_symbols
___crash_symbols:
	.ascii "JSEM"
	.long 0, 0
.section .lwram.text, "ax"
.global _in_lwram
.type _in_lwram, @function
_in_lwram:
	rts
	nop
.size _in_lwram, .-_in_lwram
.section .overlay.A.text, "ax"
.global _in_overlay_a
.type _in_overlay_a, @function
_in_overlay_a:
	rts
	nop
.size _in_overlay_a, .-_in_overlay_a
.section .overlay.B.text, "ax"
.global _in_overlay_b
.type _in_overlay_b, @function
_in_overlay_b:
	rts
	nop
.size _in_overlay_b, .-_in_overlay_b
"""
# After the code, a .bss the binary doesn't have, as every Janus program's ends (janus.x, #1112).
EMBED_SCRIPT = """
SECTIONS
{
	.lwram.text 0x00200000 : { *(.lwram.text) }
	OVERLAY 0x00210000 : AT (0x00220000) { .overlay.A.text { *(.overlay.A.text) } .overlay.B.text { *(.overlay.B.text) } }
	. = 0x06004000;
	.text : { *(.text) }
	.bss : { . = ALIGN(16); . += 0x40; }
	___end = .;
}
"""
# jsym.h's JSYM_LINK_SYMBOL: the reader of the table, which the program has to have (#1033).
EMBED_READER = "_jsym_open"
EMBED_ORIGIN = 0x06004000
EMBED_ALIGN = 16
# What saturn.cmake's objcopy leaves out of a program's binary: low work RAM's sections and the overlays' (#905).
EMBED_LEFT_OUT = ["-R", ".lwram*", "-R", ".overlay.*"]
EMBED_LWRAM = 0x00200000
EMBED_OVERLAYS = 0x00210000
# functions.h's FUNCTIONS_OVERLAY_PREFIX: the start of an overlay's sections' names (#905).
OVERLAY_PREFIX = ".overlay."


def fnv1a(data):
	h = 0x811C9DC5
	for b in data:
		h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
	return h


def embedding(satsym, prefix, work):
	"""embed writes the table satsym builds at ___end, and its size and sum in ___crash_symbols, with nothing else of
	the binary changed. It refuses a binary that has a table, another program's, and a program with no such
	symbol."""
	failed = len(FAILURES)
	src, script, elf = (os.path.join(work, "embed" + e) for e in (".s", ".x", ".elf"))
	open(src, "w", newline="\n").write(EMBED_PROGRAM)
	open(script, "w", newline="\n").write(EMBED_SCRIPT)
	r = run([prefix + "gcc", "-m2", "-mb", "-nostdlib", "-Wl,-e,_start", "-Wl,-T," + script, src, "-o", elf], cwd=work)
	if r.returncode != 0:
		fail(f"building embed's program: {r.stderr.strip()}")
		return
	table, binary = os.path.join(work, "embed.jsym"), os.path.join(work, "embed.bin")
	run([satsym, "build", elf, table])
	run([prefix + "objcopy", "-O", "binary"] + EMBED_LEFT_OUT + [elf, binary])
	named = lookup(satsym, table, (EMBED_LWRAM, EMBED_OVERLAYS))
	if [named.get(a, [None, None])[1] for a in (EMBED_LWRAM, EMBED_OVERLAYS)] != ["in_lwram", "?"]:
		fail(f"embed's program: the table names {named}, expected in_lwram at 0x{EMBED_LWRAM:08X} and no function "
			f"at the overlays' 0x{EMBED_OVERLAYS:08X}")
	symbols = {}
	for line in run([prefix + "nm", elf]).stdout.splitlines():
		p = line.split()
		symbols[p[-1]] = int(p[0], 16)
	before, want = open(binary, "rb").read(), open(table, "rb").read()
	want += bytes(-len(want) % EMBED_ALIGN)
	at, end = symbols["___crash_symbols"] - EMBED_ORIGIN, symbols["___end"] - EMBED_ORIGIN
	other = bytearray(before)
	other[at] ^= 0xFF
	wrong = os.path.join(work, "embed-wrong.bin")
	open(wrong, "wb").write(other)
	r = run([satsym, "embed", elf, wrong])
	if r.returncode != 1 or open(wrong, "rb").read() != bytes(other):
		fail(f"embed: another program's binary gave exit {r.returncode}, expected 1 and the binary as it was")
	# #1033: a program without the table's reader is refused, and its binary is as it was.
	bare_src, bare_elf, bare = (os.path.join(work, "embed-bare" + e) for e in (".s", ".elf", ".bin"))
	open(bare_src, "w", newline="\n").write(EMBED_PROGRAM.replace(EMBED_READER, "_not_the_reader"))
	r = run([prefix + "gcc", "-m2", "-mb", "-nostdlib", "-Wl,-e,_start", "-Wl,-T," + script, bare_src, "-o", bare_elf],
		cwd=work)
	if r.returncode != 0:
		fail(f"building embed's program without the reader: {r.stderr.strip()}")
	run([prefix + "objcopy", "-O", "binary"] + EMBED_LEFT_OUT + [bare_elf, bare])
	bare_before = open(bare, "rb").read()
	r = run([satsym, "embed", bare_elf, bare])
	if r.returncode != 1 or open(bare, "rb").read() != bare_before or f"no {EMBED_READER}" not in r.stderr:
		fail(f"embed in a program without {EMBED_READER}: exit {r.returncode}, expected 1 with the binary as it was and "
			f"its name in: {r.stderr.strip()}")
	# #410: with --limit, the heap's end, a program and table that pass it by a byte are refused with both sizes and
	# the binary as it was; one that ends right at it is embedded.
	fits = symbols["___end"] + len(want)
	over = os.path.join(work, "embed-over.bin")
	open(over, "wb").write(before)
	r = run([satsym, "embed", elf, over, "--limit", f"0x{fits - 1:08X}"])
	sizes = (f"{end} bytes", f"({len(want)} bytes)", "by 1 bytes")
	if r.returncode != 1 or open(over, "rb").read() != before or not all(s in r.stderr for s in sizes):
		fail(f"embed --limit a byte short: exit {r.returncode}, expected 1 with the binary as it was and {sizes} in: "
			f"{r.stderr.strip()}")
	# #552: the limit by a symbol's name is that symbol's value in the ELF. ___end is the program's end, so its table
	# passes it by the table's size, and the message names ___end's address; a name the ELF lacks is refused.
	r = run([satsym, "embed", elf, over, "--limit", "___end"])
	said = (f"heap's end, 0x{symbols['___end']:08X}", f"by {len(want)} bytes")
	if r.returncode != 1 or open(over, "rb").read() != before or not all(s in r.stderr for s in said):
		fail(f"embed --limit ___end: exit {r.returncode}, expected 1 with the binary as it was and {said} in: "
			f"{r.stderr.strip()}")
	r = run([satsym, "embed", elf, over, "--limit", "___no_such_symbol_552"])
	if r.returncode != 1 or open(over, "rb").read() != before or "no such symbol" not in r.stderr:
		fail(f"embed --limit with a name the ELF lacks: exit {r.returncode}, expected 1 and 'no such symbol' in: "
			f"{r.stderr.strip()}")
	# #1128: a stack in high work RAM over the program lowers the limit to its end: the same program linked with the
	# master's top at high work RAM's end and its end a byte short of the table is refused, the stack named, with and
	# without --limit; with the top under the program it is embedded as ever.
	for top, refused in ((0x06100000, True), (EMBED_ORIGIN, False)):
		stacked, out_bin = os.path.join(work, "embed-stack.elf"), os.path.join(work, "embed-stack.bin")
		r = run([prefix + "gcc", "-m2", "-mb", "-nostdlib", "-Wl,-e,_start", "-Wl,-T," + script, src, "-o", stacked,
			f"-Wl,--defsym=___master_stack={top:#x}", f"-Wl,--defsym=___master_stack_end={fits - 1:#x}"], cwd=work)
		if r.returncode != 0:
			fail(f"building embed's program with a stack: {r.stderr.strip()}")
			return
		run([prefix + "objcopy", "-O", "binary"] + EMBED_LEFT_OUT + [stacked, out_bin])
		for limit in ([], ["--limit", "0x06100000"]):
			open(out_bin, "wb").write(before)
			r = run([satsym, "embed", stacked, out_bin] + limit)
			unchanged = open(out_bin, "rb").read() == before
			said = "pass the master's stack's end" in r.stderr and "by 1 bytes" in r.stderr
			if (r.returncode != 1 or not unchanged or not said) if refused else (r.returncode != 0):
				fail(f"embed with the master's stack's top at {top:#010x} {' '.join(limit)}: exit {r.returncode}, "
					f"expected {'1, the binary as it was and the stack named' if refused else '0'}: {r.stderr.strip()}")
	r = run([satsym, "embed", elf, binary, "--limit", f"0x{fits:08X}"])
	after = open(binary, "rb").read()
	word = b"JSEM" + len(want).to_bytes(4, "big") + fnv1a(want).to_bytes(4, "big")
	expected = before[:at] + word + before[at + len(word):] + bytes(end - len(before)) + want
	if r.returncode != 0 or after != expected:
		fail(f"embed: exit {r.returncode}, {len(after)} bytes, expected {len(expected)}: {r.stderr.strip()}")
	r = run([satsym, "embed", elf, binary])
	if r.returncode != 1 or open(binary, "rb").read() != after:
		fail(f"embed: a binary with its symbols gave exit {r.returncode}, expected 1 and the binary as it was")
	plain = os.path.join(work, "prog-O2.elf")
	if os.path.exists(plain) and run([satsym, "embed", plain, binary]).returncode != 1:
		fail("embed: a program with no ___crash_symbols wasn't refused")
	if len(FAILURES) == failed:
		print(f"ok   embed: {len(want)} bytes of table after {end}, the heap's end a byte short of them, and what it refuses; "
			"the binary from the program's code with code in low work RAM and overlays below it, named but the overlays'")


def main():
	if len(sys.argv) < 3:
		print(__doc__)
		return 2
	satsym, prefix, elves = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3:]
	gcc = shutil.which(prefix + "gcc")
	if gcc is None:
		print(f"skip: no {prefix}gcc")
		return 77
	if run([satsym]).returncode != 2 or run([satsym, "nonsense"]).returncode != 2:
		fail("a wrong command line doesn't exit 2")
	work = tempfile.mkdtemp(prefix="satsym_test_")
	try:
		os.makedirs(os.path.join(work, "src"))
		src = os.path.join(work, "src", "prog.c")
		open(src, "w", newline="\n").write(PROGRAM)
		asm = os.path.join(work, "src", "cfi.s")
		open(asm, "w", newline="\n").write(CFI_ASM)
		for opt in ("-O2", "-Og"):
			elf = os.path.join(work, f"prog{opt}.elf")
			r = run([gcc, "-m2", "-mb", "-std=c11", "-g", opt, "-ffreestanding", "-nostdlib", "-Wl,-e,_start",
				"-Wl,-Ttext,0x06004000", src, asm, "-lgcc", "-o", elf], cwd=work)
			if r.returncode != 0:
				fail(f"building the test program {opt}: {r.stderr.strip()}")
				continue
			check_elf(satsym, prefix, elf, work)
			eh_rows(satsym, prefix, elf, work)
			check_elf(satsym, prefix, elf, work, root=work)
		for elf in elves:
			check_elf(satsym, prefix, os.path.abspath(elf), work)
		damaged_elves(satsym, work)
		embedding(satsym, prefix, work)
		missing = os.path.join(work, "missing.elf")
		if run([satsym, "build", missing, missing + ".jsym"]).returncode != 1:
			fail("build of a missing ELF doesn't exit 1")
	finally:
		shutil.rmtree(work, ignore_errors=True)
	print("PASS" if not FAILURES else f"{len(FAILURES)} failures")
	return 0 if not FAILURES else 1


if __name__ == "__main__":
	sys.exit(main())
