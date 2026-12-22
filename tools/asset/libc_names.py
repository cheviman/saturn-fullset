#!/usr/bin/env python3
"""
Name:         libc_names.py
Description:  Writes libc_names.inc, the C library names satasset refuses as an asset's symbol (#856): every global name
              the Saturn toolchain's libc.a and libm.a define, and the allocator's, which Janus defines itself.
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    py tools/asset/libc_names.py <toolchain folder>           writes libc_names.inc beside this script
    py tools/asset/libc_names.py <toolchain folder> --check   fails when the file isn't what the toolchain gives

Run it when the toolchain's C library changes. The names are read from the libraries, not from a list of the standard's,
because what an asset's symbol breaks is the link: a picture named floor takes the place of libm's floor() for every
caller, and picolibc defines more than ISO C (index, j1, gamma, strdup).
"""

import re
import subprocess
import sys
from pathlib import Path

OUT = Path(__file__).resolve().with_name("libc_names.inc")
# picolibc is built without its allocator: these come from Janus (libjanus/kernel/mm), so libc.a doesn't have them.
FROM_JANUS = {"aligned_alloc", "calloc", "free", "malloc", "realloc"}
# The SH ABI puts a '_' before a C name; a name that starts with another one is the library's own.
SYMBOL = re.compile(r"^[0-9a-fA-F]+ [TDBRVWC] _([A-Za-z]\w*)$")


def names(toolchain):
	nm = next((toolchain / "bin").glob("sh2eb-elf-gcc-nm*"))
	found = set(FROM_JANUS)
	for library in ("libc.a", "libm.a"):
		text = subprocess.run([str(nm), "--defined-only", "-g", str(toolchain / "sh2eb-elf" / "lib" / library)],
			capture_output=True, text=True, check=True).stdout
		found.update(m.group(1) for m in map(SYMBOL.match, text.splitlines()) if m)
	return sorted(found)


def main():
	args = [a for a in sys.argv[1:] if a != "--check"]
	if len(args) != 1:
		sys.exit(__doc__)
	listed = names(Path(args[0]))
	if not {"floor", "memcpy"} <= set(listed):
		sys.exit("libc_names.py: no floor or memcpy in the libraries: nm's output isn't what this reads")
	text = "// Written by libc_names.py from the toolchain's libc.a and libm.a (#856): don't edit it. In strcmp's order.\n"
	text += "".join('"%s",\n' % name for name in listed)
	if "--check" in sys.argv:
		if OUT.read_text(encoding="utf-8") != text:
			sys.exit("libc_names.inc isn't what this toolchain gives: run libc_names.py without --check")
		print("ok: libc_names.inc holds the toolchain's %d names" % len(listed))
		return
	OUT.write_text(text, encoding="utf-8", newline="\n")
	print("%s: %d names" % (OUT.name, len(listed)))


if __name__ == "__main__":
	main()
