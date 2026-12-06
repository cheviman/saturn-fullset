"""
Name:         check.py
Description:  Checks that the sh2eb-elf GCC toolchain generates SH-1 code with -m1 (issue #463): the same
              freestanding program is built for -m1 and for -m2, both listings are turned back into GNU as
              source with listing_to_source(), and that source is assembled twice: with --isa=any it has to
              reassemble to the bytes of the listing (the proof that the source is the listing and not
              something thinner), and with --isa=sh it has to assemble for -m1 and fail with "opcode not
              valid" for -m2, which is the control.
Version:      0.1.0
Created:      05-12-2026
Modified:     05-12-2026
Author:       Sebastian Toyos

    py sdk/toolchain/sh1/check.py [--toolchain DIR] [--keep DIR]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# The reassembled .text may be longer than the original by less than this: the assembler may pad the section's
# end to its alignment. The original's bytes themselves must come out first and unchanged.
MAX_EXTRA_BYTES = 16

# An instruction line: "  ADDR:\tB1 B2 \tTEXT[\t! comment]". The bytes are what the assembler has to reproduce.
LINE_RE = re.compile(r"^\s*([0-9a-fA-F]+):\t((?:[0-9a-fA-F]{2} )*[0-9a-fA-F]{2})\s*\t(.*)$")

# A relocation line of an object: "\t\t\tADDR: R_SH_DIR32\tsym".
RELOC_RE = re.compile(r"^\s+([0-9a-fA-F]+):\s+(R_SH_\w+)\s")

# An instruction with a pc-relative operand: "bf.s 1c <_mix+0x1c>", "mov.l b4 <_mix+0xb4>,r0", "mova 1c <x>,r0".
PC_RE = re.compile(r"^(bra|bsr|bt|bf|bt\.s|bf\.s|mov\.w|mov\.l|mova)\s+([0-9a-fA-F]+)\s+<[^>]*>(.*)$")


def listing_to_source(listing: str) -> str:
	"""
	Takes the whole text of `objdump -d -r -z` of one ELF and returns GNU as source that reassembles to the same
	bytes.
	"""
	sections = []
	current = None
	for line in listing.splitlines():
		m = re.match(r"^Disassembly of section (\S+):", line)
		if m:
			current = {"name": m.group(1), "lines": []}
			sections.append(current)
		elif current is not None:
			current["lines"].append(line)

	if not sections:
		raise ValueError("listing_to_source: no 'Disassembly of section' line in the listing")

	out = []
	for sec_idx, section in enumerate(sections):
		name = section["name"]

		# The lines, in order. Function headers ("00000000 <_mix>:") are not needed: the label of an address is
		# emitted from the line of that address.
		lines = []
		relocs = []
		for line in section["lines"]:
			m = RELOC_RE.match(line)
			if m:
				# Only the 32-bit ones are literal pool words; any other kind patches an instruction.
				if m.group(2) == "R_SH_DIR32":
					relocs.append(int(m.group(1), 16))
				continue
			m = LINE_RE.match(line)
			if not m:
				continue
			addr = int(m.group(1), 16)
			raw = bytes(int(b, 16) for b in m.group(2).split())
			text = m.group(3).split("\t!")[0].rstrip()
			lines.append((addr, raw, text))

		if not lines:
			raise ValueError(f"listing_to_source: section {name} has no instruction line")

		# Which halfwords are data, found first over the whole section: objdump disassembles the literal pools as
		# junk instructions (bytes 00 07 shown as mul.l), so the mnemonics cannot be trusted.
		data = set()
		for addr, raw, text in lines:
			m = PC_RE.match(text)
			if m and m.group(1) in ("mov.w", "mov.l"):
				target = int(m.group(2), 16)
				# mov.w reads one halfword, mov.l the pair. mova only takes an address, which may be code, so it
				# marks nothing: data that it alone points at would fail to assemble, never pass unseen.
				data.add(target)
				if m.group(1) == "mov.l":
					data.add(target + 2)
		for addr in relocs:
			data.update((addr, addr + 2))

		# The labels of the section: unique per section and address.
		label_of = {addr: f"L{sec_idx}_{addr:x}" for addr, raw, text in lines}

		out.append(f'\t.section {name},"ax"')
		for addr, raw, text in lines:
			out.append(f"{label_of[addr]}:")
			if addr in data or text.startswith(".word"):
				# Data from its raw bytes, big endian: one .word per halfword objdump printed.
				for i in range(0, len(raw) - 1, 2):
					out.append(f"\t.word 0x{(raw[i] << 8) | raw[i + 1]:04x}")
				continue

			m = PC_RE.match(text)
			if m:
				target = int(m.group(2), 16)
				if target not in label_of:
					raise ValueError(f"listing_to_source: section {name}: pc-relative target {target:#x} has no line")
				text = f"{m.group(1)}\t{label_of[target]}{m.group(3)}"
			out.append(f"\t{text}")
		out.append("")

	return "\n".join(out) + "\n"


def first_lines(text, count=3):
	lines = [l for l in (text or "").splitlines() if l.strip()]
	return "\n".join(lines[:count])


def run(cmd):
	return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors="replace")


def main():
	parser = argparse.ArgumentParser(description="Checks that the sh2eb-elf toolchain generates SH-1 code with -m1 (issue #463).")
	parser.add_argument("--toolchain", help="the toolchain DIR (default: SATURN_TOOLCHAIN, else ~/.local/x-tools/sh2eb-elf)")
	parser.add_argument("--keep", metavar="DIR", help="run in this folder and keep it")
	args = parser.parse_args()

	# The toolchain: --toolchain, else the environment's, else the usual x-tools prefix.
	if args.toolchain:
		toolchain = Path(args.toolchain).resolve()
	elif os.environ.get("SATURN_TOOLCHAIN"):
		toolchain = Path(os.environ["SATURN_TOOLCHAIN"]).resolve()
	else:
		toolchain = Path.home() / ".local" / "x-tools" / "sh2eb-elf"

	exe = ".exe" if os.name == "nt" else ""
	bin_dir = toolchain / "bin"
	names = ("gcc", "as", "objcopy", "objdump")
	tools = {n: bin_dir / f"sh2eb-elf-{n}{exe}" for n in names}

	missing = [str(p) for p in tools.values() if not p.is_file()]
	if missing:
		print(f"FAIL: tool not found: {', '.join(missing)}")
		return 1

	sample = Path(__file__).resolve().parent / "sample.c"
	if not sample.is_file():
		print(f"FAIL: source not found: {sample}")
		return 1

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sh1-"))
		base.mkdir(parents=True, exist_ok=True)

		failed = 0

		# The toolchain has to have an -m1 variant: the multi-lib list, and a libgcc of its own. Without it there
		# is nothing to check and every later failure would be a false one.
		r = run([tools["gcc"], "-print-multi-lib"])
		m1_in_list = r.returncode == 0 and any(l.startswith("m1;") for l in r.stdout.splitlines())
		if not m1_in_list:
			print("FAIL: gcc -print-multi-lib has no line starting with 'm1;': the toolchain has no -m1")
			failed += 1
		else:
			print("ok:   gcc -print-multi-lib lists m1;")

		r1 = run([tools["gcc"], "-m1", "-print-libgcc-file-name"])
		r2 = run([tools["gcc"], "-m2", "-print-libgcc-file-name"])
		lib_m1 = Path(r1.stdout.strip()) if r1.returncode == 0 else None
		lib_m2 = Path(r2.stdout.strip()) if r2.returncode == 0 else None
		if lib_m1 is None or not lib_m1.is_file():
			print(f"FAIL: gcc -m1 -print-libgcc-file-name gave no existing file ({r1.stdout.strip()!r} {r1.stderr.strip()[:200]})")
			failed += 1
		elif lib_m1 == lib_m2:
			print(f"FAIL: gcc -m1 and gcc -m2 give the same libgcc ({lib_m1}): there is no -m1 variant")
			failed += 1
		else:
			print(f"ok:   libgcc differs per -m: {lib_m1.parent.name}/{lib_m1.name} / {lib_m2.parent.name}/{lib_m2.name}")

		if failed:
			print(f"FAIL {failed} checks")
			return 1

		# Both cpus, the object and the linked program: -m1 must be SH-1, -m2 is the control.
		for cpu in ("-m1", "-m2"):
			tag = cpu.lstrip("-")
			for kind, extra in (("obj", ["-c"]), ("elf", ["-nostdlib", "-Wl,-Ttext=0", "-Wl,--entry=__start"])):
				where = f"{cpu} {kind}"
				obj = base / f"sample-{tag}-{kind}.o"
				cmd = [tools["gcc"], cpu, "-O2", "-ffreestanding", *extra, str(sample), "-o", obj]
				if kind == "elf":
					# -lgcc after the source: the helpers (__mulsi3, the divisions) are pulled from there.
					cmd.append("-lgcc")
				r = run(cmd)
				if r.returncode:
					print(f"FAIL build {where}: {first_lines(r.stderr)}")
					failed += 1
					continue

				# The object is the C program alone, its literal pools marked by relocations too; the linked program
				# carries libgcc's helpers, which the SH-1 runs as well.
				dr = run([tools["objdump"], "-d", "-r", "-z", obj])
				if dr.returncode:
					print(f"FAIL objdump {where}: {first_lines(dr.stderr)}")
					failed += 1
					continue

				try:
					source = listing_to_source(dr.stdout)
				except ValueError as e:
					print(f"FAIL listing {where}: {e}")
					failed += 1
					continue

				s_file = base / f"sample-{tag}-{kind}.s"
				with open(s_file, "w", newline="\n") as f:
					f.write(source)

				# (a) The source has to reassemble to the bytes of the listing: the proof that the listing is the
				# whole of the section and not something thinner.
				re_obj = base / f"sample-{tag}-{kind}-any.o"
				ar = run([tools["as"], "--big", "--isa=any", "-o", re_obj, s_file])
				if ar.returncode:
					print(f"FAIL as --isa=any {where}: {first_lines(ar.stderr)}")
					failed += 1
					continue

				orig_bin = base / f"sample-{tag}-{kind}-orig.bin"
				new_bin = base / f"sample-{tag}-{kind}-new.bin"
				o1 = run([tools["objcopy"], "-O", "binary", "--only-section=.text", obj, orig_bin])
				o2 = run([tools["objcopy"], "-O", "binary", "--only-section=.text", re_obj, new_bin])
				if o1.returncode or o2.returncode:
					print(f"FAIL objcopy {where}: {first_lines(o1.stderr)}{first_lines(o2.stderr)}")
					failed += 1
					continue

				orig = orig_bin.read_bytes()
				new = new_bin.read_bytes()
				if not new.startswith(orig):
					print(f"FAIL reassembly {where}: the reassembled .text does not start with the original")
					failed += 1
				elif len(new) - len(orig) >= MAX_EXTRA_BYTES:
					print(f"FAIL reassembly {where}: {len(new) - len(orig)} bytes longer than the original")
					failed += 1
				else:
					print(f"ok:   reassembly {where}: {len(orig)} bytes, +{len(new) - len(orig)}")

				# (b) The same source with --isa=sh: SH-1 only.
				sh_obj = base / f"sample-{tag}-{kind}-sh.o"
				sr = run([tools["as"], "--big", "--isa=sh", "-o", sh_obj, s_file])
				if cpu == "-m1":
					if sr.returncode:
						print(f"FAIL as --isa=sh {where}: {first_lines(sr.stderr)}")
						failed += 1
					else:
						print(f"ok:   as --isa=sh {where}")
				else:
					# The control: -m2 code is not SH-1, and the assembler has to refuse it, in the object on the SH-2's
					# mul.l and dt. It names a line of the source for each refusal, which says what was on it.
					source_lines = source.splitlines()
					refused = {source_lines[int(n) - 1].split()[0]
						for n in re.findall(r":(\d+): Error: opcode not valid", sr.stderr)}
					if sr.returncode == 0:
						print(f"FAIL control {where}: as --isa=sh accepted -m2 code")
						failed += 1
					elif not refused or (kind == "obj" and not {"mul.l", "dt"} <= refused):
						print(f"FAIL control {where}: as --isa=sh refused {sorted(refused)}, not mul.l and dt: {first_lines(sr.stderr)}")
						failed += 1
					else:
						print(f"ok:   control {where}: as --isa=sh refuses -m2 code ({', '.join(sorted(refused))})")

			# -m1: the linked program multiplies and divides as an SH-1 can.
			if cpu == "-m1":
				elf = base / f"sample-{tag}-elf.o"
				dr = run([tools["objdump"], "-d", "-r", "-z", elf])
				text = dr.stdout if dr.returncode == 0 else ""
				if "___mulsi3" in text or re.search(r"\bmul[lu]\.w\b", text):
					print("ok:   -m1 elf: ___mulsi3 or mul.w/mulu.w")
				else:
					print("FAIL -m1 elf: no ___mulsi3 and no mul.w/mulu.w")
					failed += 1
				if "sdivsi3" in text and "udivsi3" in text:
					print("ok:   -m1 elf: sdivsi3 and udivsi3")
				else:
					print("FAIL -m1 elf: sdivsi3 or udivsi3 missing")
					failed += 1

		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
