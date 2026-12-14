#!/usr/bin/env python3
"""
Name:         sources_stamp_test.py
Description:  Tests the sources stamp (#736, #748): sources_stamp.cmake writes and checks it, sources_stamp.py
              checks the same format in Python. Both against the same cases, every hash from hashlib.
Version:      0.1.0
Created:      13-12-2026
Modified:     13-12-2026
Author:       Sebastian Toyos

    python3 tools/tests/sources_stamp_test.py [<tools build folder>]

The cases: a stamp written from a tree's files is exactly the text it should be; it is not rewritten when nothing
changed; a fresh stamp passes both checks; a file changed, a value differing, a file gone, no stamp and a damaged
line each fail both checks with the same sentence; framecheck warns about a headless whose stamp differs from this
tree's emu/ (#748), and not about one whose stamp matches. With a build folder as argument, the real tools build's stamp is
checked against this tree. Exit 0 when all pass, 1 when not (each failure as a "FAIL:" line), 2 when there is no
cmake.
"""

import hashlib
import os
import re
import shutil
import subprocess
import sys
import contextlib
import io
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SCRIPT = REPO / "tools/cmake/sources_stamp.cmake"
# The cmake that runs the script: CMAKE in the environment, else the one on PATH.
CMAKE = os.environ.get("CMAKE") or shutil.which("cmake")
sys.path.insert(0, str(REPO / "sdk" / "tests"))
import framecheck  # noqa: E402
import sources_stamp  # noqa: E402

failures = []


def check(cond, msg):
	if not cond:
		failures.append(msg)


def short(text, n=200):
	text = " ".join(text.split())
	return text if len(text) <= n else text[:n] + "..."


def cmake_write(stamp, inputs, root):
	return subprocess.run(
		[CMAKE, "-DSTAMP_WRITE=" + str(stamp), "-DINPUTS=" + str(inputs), "-DROOT=" + str(root), "-P", str(SCRIPT)],
		capture_output=True, text=True, timeout=60)


def cmake_check(stamp, root, expect=None):
	args = [CMAKE, "-DSTAMP_CHECK=" + str(stamp), "-DROOT=" + str(root)]
	if expect is not None:
		args.append("-DEXPECT=" + expect)
	args += ["-P", str(SCRIPT)]
	r = subprocess.run(args, capture_output=True, text=True, timeout=60)
	return r.returncode, r.stdout + r.stderr


def sha(data):
	return hashlib.sha256(data).hexdigest()


def main():
	if not CMAKE:
		print("sources_stamp_test: no cmake (set CMAKE or put it in PATH)")
		return 2

	with tempfile.TemporaryDirectory() as tmp:
		tmp = Path(tmp)
		root = tmp / "tree"
		(root / "a").mkdir(parents=True)
		(root / "b").mkdir()
		(root / "a" / "x.c").write_bytes(b"int x;\n")
		(root / "b" / "y.h").write_bytes(b"")

		# 1. Write: the stamp is exactly the text it should be.
		inputs = tmp / "in.txt"
		inputs.write_bytes(b"value sdk-version=9.8.7\nfile a/x.c\nfile b/y.h\n")
		stamp = tmp / "out" / "s.sources"
		(tmp / "out").mkdir()
		r = cmake_write(stamp, inputs, root)
		check(r.returncode == 0, "write: expected exit 0, got %d: %s" % (r.returncode, short(r.stdout + r.stderr)))
		want = (b"# Sources stamp (tools/cmake/sources_stamp.cmake, #736, #748): the files these programs were built from.\n"
			+ b"value sdk-version=9.8.7\n"
			+ (sha(b"int x;\n") + "  a/x.c\n").encode()
			+ (sha(b"") + "  b/y.h\n").encode())
		got = stamp.read_bytes() if stamp.is_file() else b""
		check(got == want, "write: stamp differs\n  expected: %r\n  got:      %r" % (want, got))

		# 2. Written only when it changes: an unchanged stamp keeps its time.
		old = stamp.stat().st_mtime_ns - 10_000_000_000
		os.utime(stamp, ns=(old, old))
		r = cmake_write(stamp, inputs, root)
		check(r.returncode == 0, "rewrite: expected exit 0, got %d: %s" % (r.returncode, short(r.stdout + r.stderr)))
		check(stamp.stat().st_mtime_ns == old,
			"rewrite: an unchanged stamp was rewritten, mtime %d, expected %d" % (stamp.stat().st_mtime_ns, old))

		# 3. Fresh: both checks pass.
		rc, out = cmake_check(stamp, root, "sdk-version=9.8.7")
		check(rc == 0, "fresh: expected exit 0, got %d: %s" % (rc, short(out)))
		problems = sources_stamp.check(stamp, root, {"sdk-version": "9.8.7"})
		check(problems == [], "fresh: expected no problems, got %s" % problems)

		# 4. A file changed: both say it differs.
		(root / "a" / "x.c").write_bytes(b"int y;\n")
		rc, out = cmake_check(stamp, root)
		check(rc != 0, "changed: expected a failure, got exit 0")
		check("a/x.c differs" in " ".join(out.split()),
			"changed: expected 'a/x.c differs', got: %s" % short(out))
		problems = sources_stamp.check(stamp, root)
		check(problems == ["a/x.c differs"], "changed: expected ['a/x.c differs'], got %s" % problems)
		(root / "a" / "x.c").write_bytes(b"int x;\n")

		# 5. A value differs: both say so.
		rc, out = cmake_check(stamp, root, "sdk-version=9.8.8")
		check(rc != 0, "value: expected a failure, got exit 0")
		check("sdk-version is 9.8.7 in it, 9.8.8 in this tree" in " ".join(out.split()),
			"value: expected the difference, got: %s" % short(out))
		problems = sources_stamp.check(stamp, root, {"sdk-version": "9.8.8"})
		check(problems == ["sdk-version is 9.8.7 in it, 9.8.8 in this tree"],
			"value: expected the difference, got %s" % problems)

		# 6. A file gone: both say it is not in the tree.
		(root / "b" / "y.h").unlink()
		rc, out = cmake_check(stamp, root)
		check(rc != 0, "gone: expected a failure, got exit 0")
		check("b/y.h is not in this tree" in " ".join(out.split()),
			"gone: expected 'b/y.h is not in this tree', got: %s" % short(out))
		problems = sources_stamp.check(stamp, root)
		check(problems == ["b/y.h is not in this tree"], "gone: expected ['b/y.h is not in this tree'], got %s" % problems)
		(root / "b" / "y.h").write_bytes(b"")

		# 7. No stamp: both say it is not there.
		none = tmp / "none.sources"
		rc, out = cmake_check(none, root)
		check(rc != 0, "none: expected a failure, got exit 0")
		check("not there" in " ".join(out.split()), "none: expected 'not there', got: %s" % short(out))
		problems = sources_stamp.check(none, root)
		check(len(problems) == 1 and problems[0].startswith("not there"),
			"none: expected a 'not there' problem, got %s" % problems)

		# 8. A damaged line: both refuse it.
		cut = tmp / "cut.sources"
		lines = stamp.read_text(encoding="utf-8").splitlines()
		for i, line in enumerate(lines):
			if re.match(r"^[0-9a-f]{64}  ", line):
				lines[i] = line[1:]
				break
		cut.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
		rc, out = cmake_check(cut, root)
		check(rc != 0, "cut: expected a failure, got exit 0")
		check("a line this file doesn't write" in " ".join(out.split()),
			"cut: expected \"a line this file doesn't write\", got: %s" % short(out))
		problems = sources_stamp.check(cut, root)
		check(any(p.startswith("a line this file doesn't write") for p in problems),
			"cut: expected \"a line this file doesn't write\", got %s" % problems)

		# 10. framecheck's warning (#748): a headless beside a stamp of this tree's emu/CMakeLists.txt passes silently;
		# beside one whose hash is another's, it is warned about on stderr, naming the file.
		lists = "emu/CMakeLists.txt"
		real_hash = sha((REPO / lists).read_bytes())
		for name, digest, want in (("fresh", real_hash, []), ("other", "0" * 64, [lists + " differs"])):
			folder = tmp / ("headless-" + name)
			folder.mkdir()
			(folder / "chevoz_headless.exe").write_bytes(b"")
			(folder / "chevoz_headless.sources").write_bytes(("%s  %s\n" % (digest, lists)).encode())
			err = io.StringIO()
			with contextlib.redirect_stderr(err):
				problems = framecheck.warn_stale_native(folder / "chevoz_headless.exe")
			check(problems == want, "framecheck %s: expected %s, got %s" % (name, want, problems))
			warned = "WARNING" in err.getvalue() and lists + " differs" in err.getvalue()
			check(warned == bool(want), "framecheck %s: warning %r" % (name, short(err.getvalue())))

	# 9. The real tools build, when a build folder is given.
	if len(sys.argv) > 1:
		real = Path(sys.argv[1]) / "host_tools.sources"
		sdk = re.search(r"project\(janus VERSION (\d+\.\d+\.\d+)", (REPO / "sdk/CMakeLists.txt").read_text(encoding="utf-8"))
		check(sdk is not None, "real: no project(janus VERSION ...) in sdk/CMakeLists.txt")
		if sdk:
			rc, out = cmake_check(real, REPO, "sdk-version=" + sdk.group(1))
			check(rc == 0, "real: expected exit 0, got %d: %s" % (rc, short(out)))
			problems = sources_stamp.check(real, REPO, {"sdk-version": sdk.group(1)})
			check(problems == [], "real: expected no problems, got %s" % problems)

	if failures:
		for f in failures:
			print("FAIL: " + f)
		print("%d failures" % len(failures))
		return 1
	print("sources_stamp_test: all passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
