#!/usr/bin/env python3
"""
Name:         malloc_errno.py
Description:  The errno of the allocator's NULLs test (#1231) on the native emulator: builds sdk/tests/malloc_errno,
              runs its discs with --sci-out and checks each line the program printed.
Version:      0.1.0
Created:      30-12-2026
Modified:     30-12-2026
Author:       Sebastian Toyos

What each case must give comes from outside the program: POSIX's ENOMEM for an allocation refused for lack of
memory, C's and POSIX's leave for a request of nothing to give NULL with nothing lacking, and errno left as it was by
a call that succeeds here (the program sets SENTINEL before each). Three discs: the family as a program gets it, the
same with a rule over several memories (mm/malloc_rule.h) and its own cases, and the control, which puts errno back
after each call: exactly the cases that want ENOMEM must fail there, but the slave's, which it doesn't touch.

    py sdk/tests/malloc_errno.py <repository's build of the sdk> [--keep <folder>] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The sdk, the toolchain and the other settings come from the reference's CMakeCache.txt (sci_project.py).
"""

import argparse
import sys

import framecheck
import sci_project


# A disc's program starts near frame 855 (#832) and ends a few dozen frames on, its files' reads among them; the
# run stops on the program's last line.
FRAMES = 2400
LAST_LINE = "malloc_errno: done"

# picolibc's <errno.h>, as POSIX and the SVR4 numbers have it.
ENOMEM = 12
# main.c's.
SENTINEL = 1234

# name: (what it gives, errno). None for errno: not judged.
LACKS = ("NULL", ENOMEM)
NOTHING = ("NULL", SENTINEL)
GIVEN = ("block", SENTINEL)

CASES = {
	**{name: LACKS for name in ("malloc_big", "malloc_past_largest", "malloc_size_max", "calloc_big",
		"calloc_overflow", "memalign_big", "memalign_past_largest", "aligned_alloc_2_31", "lwram_malloc_big",
		"lwram_memalign_big", "dram_cart_malloc_none", "dram_cart_memalign_none", "dram_cart_realloc_none")},
	**{name: NOTHING for name in ("malloc_zero", "calloc_zero", "memalign_zero", "lwram_malloc_zero",
		"aligned_alloc_bad")},
	**{name: GIVEN for name in ("malloc_ok", "calloc_ok", "memalign_ok", "lwram_malloc_ok")},
	"realloc_big": LACKS,
	"realloc_past_largest": LACKS,
	"realloc_free": NOTHING,
	"lwram_realloc_big": LACKS,
	"full_malloc": LACKS,
	"full_calloc": LACKS,
	"full_strdup": LACKS,
	"fopen_no_buffer": LACKS,
	"fopen_no_file": LACKS,
	"fopen_ok": ("block", None),
	"slave_malloc_big": LACKS,
}
RULE_CASES = {
	# The first memory's refusal may stay in errno: the call succeeded.
	"rule_next_memory": ("block", None),
	**{name: LACKS for name in ("rule_low_big", "rule_cart_none", "rule_cart_realloc_none", "rule_nowhere",
		"rule_nowhere_calloc", "rule_nowhere_realloc")},
	"rule_nowhere_zero": NOTHING,
}
CHECKS = ("kept_block", "buffer_fits", "buffer_freed", "master_errno_kept")


def judge(lines, cases):
	"""(number of checks, the names that failed)."""
	got = {}
	for line in lines:
		words = line.split()
		if len(words) == 4 and words[0] == "case":
			got[words[1]] = (words[2], int(words[3]))
		elif len(words) == 3 and words[0] == "check":
			got[words[1]] = words[2]
	failed = []
	for name, (value, error) in cases.items():
		have = got.get(name)
		ok = have is not None and have[0] == value and (error is None or have[1] == error)
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {have[0] if have else 'no line'} {have[1] if have else ''}"
			+ ("" if ok else f" (want {value} {'' if error is None else error})"))
		if not ok:
			failed.append(name)
	for name in CHECKS:
		ok = got.get(name) == "1"
		print(f"{'ok  ' if ok else 'FAIL'} {name}")
		if not ok:
			failed.append(name)
	if LAST_LINE not in lines:
		print("FAIL the program did not finish")
		failed.append("done")
	return len(cases) + len(CHECKS), failed


def main():
	parser = argparse.ArgumentParser(description="errno after the allocator's NULLs (#1231), native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"malloc_errno: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("malloc_errno: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-malloc-errno-")
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		sci_project.build(entries, sdk / "tests" / "malloc_errno", base)

		bad = 0
		# The control's wanted failures: every case that wants ENOMEM, but the slave's, printed past the macro.
		wanted = sorted(n for n, want in CASES.items() if want == LACKS and n != "slave_malloc_big")
		for disc, cases in (("malloc_errno", CASES), ("malloc_errno_rule", {**CASES, **RULE_CASES}),
				("malloc_errno_control", CASES)):
			control = disc.endswith("_control")
			print(f"== {disc}")
			lines = sci_project.run_disc(run, base, disc, FRAMES, until=LAST_LINE)
			total, failed = judge(lines, cases)
			if control:
				# It puts errno back after every call, so the cases that want it left as it was still pass.
				if sorted(failed) == wanted:
					print(f"PASS {disc}: the {len(wanted)} cases that want ENOMEM failed, and only those")
				else:
					print(f"FAIL {disc}: failed {sorted(failed)}, want {wanted}")
					bad += 1
			elif failed:
				print(f"FAIL {disc}: {len(failed)} of {total}")
				bad += 1
			else:
				print(f"PASS {disc}: {total} of {total}")
		return 1 if bad else 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
