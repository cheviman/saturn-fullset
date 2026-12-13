#!/usr/bin/env python3
"""
Name:         vdp1_fb_point.py
Description:  The check that VDP1_FB_POINT is gone from Janus's headers (#725): compiles a translation unit that
              includes <janus.h> and <vdp1/vram.h> against a build of the sdk, with the SDK's own include folders,
              and stops with #error if the macro is defined.
Version:      0.1.0
Created:      13-12-2026
Modified:     13-12-2026
Author:       Sebastian Toyos

Why the macro went (#725): it gave the frame buffer address 0x25C80000 + ((x & 1) << 18) + y, so for an odd x an
address from 0x25CC0000 on. The VDP1's two frame buffers share one 256 KB window, 080000H-0BFFFFH of its space,
the CPU reaching only the screen being drawn, and 0C0000H-0FFFFFH is reserved (ST-013-R3, p. 18, Figure 2.1): there
is no second buffer to address. It also had one ')' too many, so no program could have used it. VDP1_FB(offset)
is the window.

    py sdk/tests/vdp1_fb_point.py <build of the sdk> [--control]

The build is the reference's folder (its CMakeCache.txt names the toolchain); its janus/include is what a program
of that build includes. --control: the same check on a build of a tree from before #725, where the macro must be
found.
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

from sci_out import read_cache


NAME = "VDP1_FB_POINT"
FOUND = f"{NAME} is defined"

SOURCE = f"""#include <janus.h>
#include <vdp1/vram.h>

#ifdef {NAME}
#error "{FOUND}"
#endif
"""


def main():
	parser = argparse.ArgumentParser(description="The check that VDP1_FB_POINT is gone from Janus's headers (#725).")
	parser.add_argument("build", help="a build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--control", action="store_true",
		help="the build is of a tree from before #725: the macro must be found")
	args = parser.parse_args()

	build = Path(args.build).resolve()
	cache = build / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	toolchain = entries.get("SATURN_TOOLCHAIN")
	if not toolchain:
		print("FAIL: SATURN_TOOLCHAIN not in CMakeCache.txt")
		return 1
	toolchain = Path(toolchain)
	gcc = toolchain / "bin" / ("sh2eb-elf-gcc.exe" if sys.platform == "win32" else "sh2eb-elf-gcc")
	include = build / "janus" / "include"
	for path in (gcc, include / "janus.h", include / "janus" / "vdp1" / "vram.h", build / "janus" / "lib"):
		if not path.exists():
			print(f"FAIL: not found: {path}")
			return 1

	with tempfile.TemporaryDirectory(prefix="janus-vdp1-fb-point-") as tmp:
		source = Path(tmp) / "fb_point.c"
		source.write_text(SOURCE, encoding="utf-8")
		# The include folders and specs of a program's compile (saturn.cmake): the build's headers, not the tree's
		cmd = [str(gcc), f"-I{(include / 'janus').as_posix()}", "-isystem", include.as_posix(), "-D_DEFAULT_SOURCE",
			f"-idirafter{(toolchain / 'sh2eb-elf' / 'include').as_posix()}", "-std=c11",
			f"-B{(build / 'janus' / 'lib').as_posix()}", "-specs=janus.specs",
			"-fsyntax-only", str(source)]
		r = subprocess.run(cmd, capture_output=True, text=True)

	found = FOUND in r.stderr
	if r.returncode != 0 and not found:
		print(f"FAIL: the compile failed for another reason (exit {r.returncode}):\n{r.stderr[-4096:]}")
		return 1

	print(f"{NAME}: {'defined' if found else 'not defined'} in {include}")
	if found != args.control:
		print(f"FAIL: want it {'defined (control)' if args.control else 'gone'}")
		return 1
	print("vdp1_fb_point: control: the macro is found" if args.control else "vdp1_fb_point: the macro is gone")
	return 0


if __name__ == "__main__":
	sys.exit(main())
