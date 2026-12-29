#!/usr/bin/env python3
"""
Name:         dma_refused.py
Description:  The dma_refused test (#1154). Without a build, --host alone builds dma_refused/host.c with the host's
              compiler and runs it: scu/dma_rules.h, each rule broken one at a time. With a build of the sdk, runs each
              of dma_refused's discs on the native emulator with --sci-out: a broken rule must stop at its call with
              the rule, the call and the address, and the control must get to its end.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

--swapped checks each disc against the next one's words, which must fail every one: the check can tell them apart.
"""

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

LIBJANUS_SCU = HERE.parent / "janus" / "libjanus" / "scu"
FRAMES = 1200

SOURCE = "doesn't reach the source"
DESTINATION = "doesn't reach the destination"
A_BUS = "may not write the A-bus"
BUSES = "two ends on two buses"
SIZE = "doesn't take this size"
# The disc, and what its assert must say: the rule, the call and an address or a count
CASES = [
	("control", ["dma_refused: every call returned"]),
	("source", [SOURCE, "scu_dma_config_set", "source 0x20200000"]),
	("destination", [DESTINATION, "scu_dma_config_set", "destination 0x00200000"]),
	("a_bus", [A_BUS, "scu_dma_config_set", "destination 0x22000000"]),
	("work_ram", [BUSES, "scu_dma_config_set", "size 0x00000040"]),
	("b_bus", [BUSES, "scu_dma_config_set", "source 0x25C00000"]),
	("length_0", [SIZE, "scu_dma_transfer", "size 0x00000000"]),
	("length_level_1", [SIZE, "scu_dma_config_set", "size 0x00001004"]),
	("table_align", ["indirect table on 32 bytes", "scu_dma_config_set", "table 0x"]),
	("table", ["doesn't reach the indirect table", "scu_dma_config_set", "table 0x20200000"]),
	("enqueue", [SOURCE, "vdp_dma_enqueue", "source 0x00200000"]),
	("xfer_enqueue", [SOURCE, "vdp_dma_xfer_enqueue", "source 0x00200000"]),
	("cmdt_put", [SOURCE, "vdp1_sync_cmdt_put", "source 0x00200000"]),
	("unread_put", [SOURCE, "vdp1_sync_cmdt_unread_put", "source 0x00200000"]),
]


def host(compiler):
	with tempfile.TemporaryDirectory(prefix="janus-dma-rules-") as base:
		program = Path(base) / "dma_rules.exe"
		subprocess.run([compiler, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(LIBJANUS_SCU),
			str(HERE / "dma_refused" / "host.c"), "-o", str(program)], check=True)
		return subprocess.run([str(program)]).returncode


def main():
	parser = argparse.ArgumentParser(description="The dma_refused test (#1154).")
	parser.add_argument("build", nargs="?", help="the build of the sdk, with the tests/dma_refused discs")
	parser.add_argument("--host", action="store_true", help="only the rules on the host, no build needed")
	parser.add_argument("--cc", default=shutil.which("gcc") or shutil.which("cc"), help="the host's C compiler")
	parser.add_argument("--swapped", action="store_true", help="the control of the check: must fail every disc")
	import framecheck
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if args.host or args.build is None:
		if args.cc is None:
			parser.error("no host C compiler: --cc")
		return host(args.cc)

	from sci_out import parse_sci_out

	folder = Path(args.build).resolve() / "tests" / "dma_refused"
	run = framecheck.resolve_run(args)
	failures = 0
	for index, (name, words) in enumerate(CASES):
		if args.swapped:
			words = CASES[(index + 1) % len(CASES)][1]
		with tempfile.TemporaryDirectory(prefix="janus-dma-refused-") as base:
			out = Path(base) / "sci.txt"
			code, lines, stderr = framecheck.run_emulator(run, folder / ("dma_refused_%s.cue" % name), FRAMES,
				Path(base) / "frame.png", extra_args=["--sci-out", out])
			if code not in (0, 1) or not out.is_file():
				print("FAIL: %s: exit %d\n%s\n%s" % (name, code, "\n".join(lines), stderr[-2000:]))
				failures += 1
				continue
			sent = parse_sci_out(out)
		text = bytes(byte for _, cpu, _, byte in sent if cpu == "master").decode("latin-1")
		missing = [word for word in words if word not in text]
		print("%s: %s%s" % ("FAIL" if missing else "ok", name,
			" (missing %s; sent %r)" % (missing, text[:300]) if missing else ""))
		failures += bool(missing)

	print("dma_refused: %d of %d discs failed" % (failures, len(CASES)))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
