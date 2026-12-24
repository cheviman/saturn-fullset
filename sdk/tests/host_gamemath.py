"""
Name:         host_gamemath.py
Description:  gamemath on the PC for the checks that build Saturn sources with the PC's compiler (#960): the include
              path and the objects of gamemath's own sources over sdk/host, as saturn_add_host builds them (#27)
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

For sgl_list.py, sgl_registers.py, sgl_math_records.py, screen_plane.py and mic3d_model.py. sdk/host has the SH-2's side
in C (the division unit, MACH:MACL, the macros of Janus's sys/cdefs.h), and tests/host.py checks it against the SH-2, so
no check has a copy of gamemath's arithmetic of its own.
"""

import os
import subprocess
from pathlib import Path

SDK = Path(__file__).resolve().parent.parent
HOST = SDK / "host"
GAMEMATH = SDK / "janus" / "libjanus" / "gamemath"
# scu/map.h, which some of gamemath's sources include; after a check's own folders, which may stand in for it.
SCU = SDK / "janus" / "libjanus" / "scu"
# The folder of share()'s objects, for the runs it starts.
SHARED = "HOST_GAMEMATH_OBJECTS"


def flags(gamemath=GAMEMATH):
	"""The compiler's flags, before any other folder's: sdk/host's headers first, then gamemath's (`gamemath`, a
	control's changed copy)."""
	# glibc's fortified functions are inline by glibc's own __always_inline, which sdk/host's sys/cdefs.h replaces
	# (saturn_host.cmake).
	out = ["-U_FORTIFY_SOURCE", "-I", str(HOST / "include"), "-I", str(gamemath), "-idirafter", str(SCU)]
	if os.name == "nt":
		out += ["-I", str(HOST / "include-windows")]
	return out


def sources(gamemath=GAMEMATH):
	"""gamemath's sources, all of them but the C++ operators, and sdk/host's registers: saturn_host.cmake's list."""
	gamemath = Path(gamemath)
	found = sorted(p for folder in ("", "fix16", "color") for p in (gamemath / folder).glob("*.c"))
	if not found:
		raise SystemExit(f"host_gamemath.py: no gamemath sources in {gamemath}")
	return found + [HOST / "gamemath_host.c"]


def objects(cc, folder, gamemath=GAMEMATH):
	"""Compiles them once into `folder`, or takes the ones share() built: (the objects, the compiler's errors, empty
	when it built)."""
	if os.environ.get(SHARED):
		return [str(Path(os.environ[SHARED]) / (p.stem + ".o")) for p in sources(gamemath)], ""
	folder = Path(folder) / "gamemath-objects"
	folder.mkdir(parents=True, exist_ok=True)
	files = [p.resolve() for p in sources(gamemath)]
	# The asserts stay, as in the SDK's libraries (saturn_host.cmake).
	r = subprocess.run([cc, "-std=gnu11", "-O1", "-UNDEBUG", *flags(Path(gamemath).resolve()), "-c",
		*[str(p) for p in files]], cwd=folder, capture_output=True, text=True)
	if r.returncode:
		return None, (r.stdout + r.stderr)[-3000:]
	return [str(folder / (p.stem + ".o")) for p in files], ""


def share(cc, folder):
	"""For a run that starts others of the same compiler (a check's controls): built once, and the ones it starts take
	them through the environment. Returns the compiler's errors."""
	built, log = objects(cc, folder)
	if built:
		os.environ[SHARED] = str(Path(folder).resolve() / "gamemath-objects")
	return log


def libraries():
	"""After the objects, for glibc, whose maths are apart."""
	return [] if os.name == "nt" else ["-lm"]
