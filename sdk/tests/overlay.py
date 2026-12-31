#!/usr/bin/env python3
"""
Name:         overlay.py
Description:  Code overlays (#905): a disc whose resident code loads three overlays in turn, from their files, into the
              region saturn_add_disc's OVERLAY_REGION placed: in low work RAM, and the same program with it in high work
              RAM. A region too small and an overlay that calls another must not link, and a disc with each overlay's
              file damaged in its own way must have each load refused with the loader's own error. And the same program
              loading them in the background while it counts its frames (#908), and a program and its overlays in C++,
              each with its own copy of what C++ shares (#1058). And a program with several regions, whose loads in one
              leave the others' overlays as they were (#1119). And overlays with a library of their own, the program with it too
              (#1155). And overlays of C or C++ and assembly (#1167). And overlays with libjanus's gamemath of their own (#1172). And the slave's cache purged by the load
              (#1201). And an overlay that includes the headers of its program's assets (#1217), and of the project's own (#1232). And overlays that define what runs before a load (#1218), or C++'s operator new or delete (#1219).
Version:      0.14.0
Created:      21-12-2026
Modified:     30-12-2026 (0.13.0: the project's own headers, #1232); 29-12-2026 (0.12.0: C++'s operator new and delete, #1219); 29-12-2026 (0.11.0: what an overlay can't define, #1218); 29-12-2026 (0.10.0: the headers of the program's assets, #1217); 29-12-2026 (0.9.0: the slave's cache purged by the load, #1201); 29-12-2026 (0.8.0: gamemath in the overlays, #1172); 29-12-2026 (0.7.0: overlays of C or C++ and assembly, #1167); 29-12-2026 (0.6.0: libraries in the overlays, #1155); 28-12-2026 (0.5.0: overlay_regions, #1119); 26-12-2026 (0.4.0: overlays in C++, #1058); 26-12-2026 (0.3.0: overlay_unload(), #1059); 21-12-2026 (0.2.0: overlay_background and its damaged disc, #908); 21-12-2026
Author:       Sebastian Toyos

Why (#905): an overlay is linked at the region with the program, in one link, and written as a file of its own with a
32-byte header (overlay_file.h: JOVL, the version, its index, a CRC-8, its size and the program's build id), which
overlay_load() checks before it calls the overlay loaded. sdk/tests/overlay builds:

- overlay: the region in low work RAM, 0x8000 bytes, and three overlays, ALPHA, BETA and GAMMA, each a function, a
  table, data and zeroed data. nm must find the region its size and in low work RAM, each overlay's function in it,
  and each ___janus_overlay_<NAME>_size the size of the <NAME>.OVL the build wrote, whose header must be right and
  which the disc must hold byte for byte; the program's binary must hold none of the overlays. On the native, the
  program's eighteen checks must pass: the three load in turn and their functions give what the program computes from
  the tables in overlay_test.h; ALPHA loaded again is read again (its data is the file's), and loaded while it is in
  it is not (its data is what the call before left); after overlay_unload() no overlay is in, a load that reads another
  overlay's file in ALPHA's place fails and leaves none, and the next reads ALPHA again (#1059); the heap of the RAM
  the region is in starts after it.
- overlay_high: the same program with the region in high work RAM: the same checks.
- overlay_big_fits links a 4 KB overlay in a region of 8 KB; overlay_too_big, the same overlay in 1 KB, must not link,
  ld giving saturn.cmake's message; overlay_cross, an overlay calling another's function, must not link, ld naming the
  cross reference (NOCROSSREFS).
- overlay_damaged: overlay's disc with ALPHA's index, a byte of BETA's code and a byte of GAMMA's build id changed. The
  control is overlay's disc, which passes: each load of the damaged one must fail with its own error (the header's,
  the CRC's, the build id's), leave no overlay loaded, and the checks that need one must not be printed.
- overlay_background (#908): the same program with every load made by overlay_load_start() and ended by
  overlay_load_poll(), a frame of the program's each time: the same loads and checks, and no field lost in any. Then
  DELTA, 64 KB: its load must take 11 frames at least, each in its field, with no overlay loaded in any of them. Its
  control is the same load by overlay_load(), which must lose fields. A load in the background dropped by a blocking
  one must write nothing more, one dropped by overlay_unload() must leave none in and its poll never give 0, and a
  blocking one in the middle of a read of the program's own must leave it right.
- overlay_background_damaged: overlay_damaged's three changes on overlay_background's disc, with the same errors.
- overlay_cxx (#1058): the resident code and the overlays CXXA and CXXB, all in C++, use the same inline function,
  template, inline variable, template's member and virtual table. nm must find each of them three times, once out of
  the region and twice in it, and no weak name in an overlay's object; on the native, the addresses each side sees must
  be its own, CXXA's two files must see the same, and each side's static variables must count its calls alone.
- overlay_cxx_in_c (#1058): a program in C with an overlay in C++ links; overlay_cxx_constructor and
  overlay_cxx_destructor, the same with a static object that has one, and overlay_cxx_atexit, with a function's static
  object that has a destructor, must not build. And saturn_overlay_cxx.cmake's controls: it must refuse CXXA's objects
  as ld -r alone puts them together, for their weak names, and a COMDAT group whose name isn't weak, for the group.

- overlay_regions (#1119): ZONES (ALPHA, BETA) and NEXT (NEAR) in high work RAM and STAGE (GAMMA, DELTA) in low. nm must
  find each region its size, in its RAM, NEXT after ZONES, and each overlay's function in its own; on the native, the
  overlay of one region changed must leave the other's code and data as they were, both ways, by overlay_load() and in
  the background, where the other's runs in every frame; NEAR calls ALPHA, of another region; and what an overlay leaves
  of its region is the program's, which no load writes. The control is overlay_one_region, the same program with the
  four in one region: the checks that need two in must fail, each of them.
- overlay_bytes (#1267): the program brings ALPHA's bytes with overlay_load_begin() and overlay_load_end(), from files
  of its own that the build makes of ALPHA.OVL, as it is and packed in LZ4, and by a background read: each time the
  region must hold what overlay_load() leaves there and ALPHA give the same. A byte changed, another build's, another
  overlay's and a short count must each be refused with its error, with the CRC taken at the end and by the poll; ends
  with nothing begun change nothing; bytes written past the cache are read right; and the slave's purge still comes. The
  control is overlay_bytes_control, which changes nothing before the refusals: those checks, and no other, must fail.
- overlay_slave (#1201): SLAVEA and SLAVEB in one region, where each's function, table and variable are where the
  other's are, run and read by the slave, with overlay_slave_purge_set(true). The slave must get the overlay in after a
  load, a background one, one with the slave busy (the load waits for its job), one whose poll finds the slave waiting
  for the master (OVERLAY_BUSY meanwhile), one with the slave out of the job system's workers, and the file's data after
  overlay_unload(). A load of the overlay already in posts no job. The control is overlay_slave_stale, the same program
  without the call: it must get the overlay before, post no job and not wait.
- overlay_cross_regions (#1119): an overlay calling one of another region links; overlay_cross_within, one calling
  another of its own in a program with two, must not.
- overlay_assets (#1217): an overlay that includes the headers of saturn_add_asset's (C and QOA), saturn_add_button_art's,
  saturn_add_dsp_program's and saturn_asset_file's assets. A clean build of it alone with 16 jobs must work, and after
  each asset is changed its file must hold the new numbers. The control is saturn.cmake before #1217, whose overlay
  compiles before the headers are there. And four headers of the project's own add_custom_command (#1232): listed with
  their command before saturn_add_disc, both after it, listed and made by a target of the project's too, and made in
  another folder; each command must run once in the clean build, none in a second build, and once more when its input
  changes. The control of these is saturn.cmake before #1232.
- overlay_start_* (#1218): an overlay that defines user_init, user_early_init, main, sys_start, malloc or
  watch_progress must not link, the build naming the overlay, the program and the name; so must one of C and assembly
  whose assembly defines user_init, and one with a library. The control is overlay_start_ok, whose overlay has a static
  user_init and calls malloc: it links. With saturn.cmake before #1218 all of them link.
- overlay_operator_* (#1219): an overlay that defines one of C++'s 20 replaceable operator new and delete, in a program
  whose resident code uses new, must not link, the build naming the operator. The control is overlay_operator_ok, whose
  overlay, with a library too, uses them and has a class with its own: it links. With saturn.cmake before #1219 all
  of them link.
- overlay_lib (#1155): LIBA and LIBB with LIBRARIES mic3d, and the program with mic3d too. nm must find libmic3d's
  functions once out of the region and once in each overlay, and none of what nothing uses; the .map must have them in
  each overlay's section; on the native each copy must hold its own texture table and the resident code's must stay.
  The control is overlay_lib_shared, the overlays with no LIBRARIES: the checks of copies must fail. And the resident
  program of overlay_lib_alone (mic3d in the overlays alone) must end below overlay_lib_program's (in the program alone).
- overlay_mixed (#1167): MIXA (C and assembly), MIXB (C++ and assembly) and MIXL (C and assembly, with liblayer2d of
  its own). It must build, its files checked as overlay's; on the native, each gives what its assembly's table and count
  and its C or C++ count make, and MIXA loaded again starts both counts again.
- overlay_math (#1172): STAGE with libmic3d and gamemath of its own, the program with neither. nm must find one sine
  table, in the region, and the program must end at least 0x6000 bytes below overlay_math_resident's, the same with
  libmic3d in the program; on the native both must give the same CRC of the VDP1's commands for STAGE's quad.
  overlay_math_sine, whose resident code calls fix16_sin() too, and overlay_math_two, whose two overlays each call it,
  must each have one sine table, out of the region, and pass, overlay_math_sine with that same CRC.

    py sdk/tests/overlay.py <repository's build of the sdk> [--keep <folder>] [--emulator native|PATH]
        [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]

The sdk, the toolchain and the generator come from the reference's CMakeCache.txt, as lwram_sections.py takes them.
The program's lines go out over the master's SCI (--sci-out, the native's option), read as libgimbal.py reads its
discs.
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import buildlog
import buildtree
import framecheck
from libgimbal import run_disc
from sci_out import read_cache

# The overlays in the order saturn_add_overlay declares them, which is their index in their files' header.
OVERLAYS = (("ALPHA", 0), ("BETA", 1), ("GAMMA", 2))
# Each disc's OVERLAY_REGION, the work RAM as janus.x names it and the size, and its overlays
# (tests/overlay/CMakeLists.txt).
DISCS = {
	"overlay": ("lwram", 0x8000, OVERLAYS),
	"overlay_high": ("hwram", 0x8000, OVERLAYS),
	"overlay_background": ("lwram", 0x18000, OVERLAYS + (("DELTA", 3),)),
	"overlay_mixed": ("lwram", 0x8000, (("MIXA", 0), ("MIXB", 1), ("MIXL", 2))),
}
# overlay_file.h: the magic, the version, the header's size, and the offsets of the index, the size and the build id.
OVL_MAGIC = b"JOVL"
OVL_VERSION = 1
OVL_HEADER_SIZE = 32
OVL_INDEX = 5
OVL_SIZE = 8
OVL_BUILD_ID = 12
# overlay.h's errors: the file's header, its build id, its CRC.
ERROR_HEADER = -0x302
ERROR_BUILD = -0x303
ERROR_CRC = -0x304
# A disc's sector: the overlays' files each start at one.
SECTOR = 2048
# The program's checks, "overlay: <check> PASS|FAIL <value>", and its loads, "overlay: load <NAME> <result>".
CHECKS = ("none_first", "unknown", "addr_alpha", "addr_beta", "addr_gamma", "loaded_alpha", "alpha_1", "alpha_2",
	"loaded_beta", "beta_1", "loaded_gamma", "gamma_1", "alpha_again", "alpha_kept", "unloaded", "reread_failed",
	"reread", "heap_after_region")
LOADS = [("ALPHA", 0), ("BETA", 0), ("GAMMA", 0), ("ALPHA", 0), ("ALPHA", 0), ("ALPHA", 0)]
# The damaged disc: ALPHA's second load fails as its first did, so the third isn't made.
DAMAGED_CHECKS = ("none_first", "unknown", "addr_alpha", "addr_beta", "addr_gamma", "failed_alpha_none",
	"failed_beta_none", "failed_gamma_none", "heap_after_region")
DAMAGED_LOADS = [("ALPHA", ERROR_HEADER), ("BETA", ERROR_CRC), ("GAMMA", ERROR_BUILD), ("ALPHA", ERROR_HEADER)]
# overlay_background's: overlay's, and DELTA's load; its damaged disc stops before DELTA.
BACKGROUND_CHECKS = ("files_found",) + CHECKS + ("loaded_delta", "delta_1", "delta_frames", "delta_none",
	"block_fields", "dropped", "unload_drops", "own_read")
BACKGROUND_LOADS = LOADS + [("DELTA", 0)]
BACKGROUND_DAMAGED_CHECKS = ("files_found",) + DAMAGED_CHECKS
# overlay_bytes' (#1267): the program brings ALPHA's bytes; and what its control, which changes nothing before the loads
# that must be refused, fails.
BYTES_CHECKS = ("disc", "files", "begin", "raw", "end_again", "begin_loaded", "lz4", "end_start", "start_waits",
	"background", "byte",
	"build", "magic", "other", "short", "bg_byte", "bg_build", "unknown", "dropped", "unloaded", "start_over",
	"past_cache", "slave", "slave_poll")
BYTES_CONTROL_FAILS = ("byte", "build", "magic", "other", "short", "bg_byte", "bg_build")
BYTES_LOADS = [("ALPHA", 0)] * 4
# overlay_slave's (#1201), and what its control, without the slave's purge, must fail: the slave keeps what it had.
SLAVE_CHECKS = ("same_place", "a_code", "a_data", "purge_jobs", "b_code", "b_data", "kept_no_job", "bg_code", "bg_data",
	"busy_waited", "busy_code", "busy_data", "held_busy", "held_code", "held_data", "out_code", "out_data", "written",
	"reloaded")
SLAVE_STALE_FAILS = {"purge_jobs", "b_code", "b_data", "busy_waited", "busy_code", "busy_data", "held_busy", "out_code",
	"out_data", "reloaded"}
SLAVE_LOADS = [(name, 0) for name in ("SLAVEA", "SLAVEB", "SLAVEB", "SLAVEA", "SLAVEB", "SLAVEA", "SLAVEB", "SLAVEA",
	"SLAVEA")]
# overlay_cxx's: a check for each address of the resident code's and of CXXA's, CXXB's in one.
CXX_COPIES = ("function", "template", "variable", "member", "vtable", "where")
CXX_CHECKS = tuple(f"main_{c}" for c in CXX_COPIES) + ("main_counts",) + tuple(f"a_{c}" for c in CXX_COPIES) + (
	"a_one_copy", "a_counts", "a_object", "b_copies", "b_counts", "main_kept")
CXX_LOADS = [("CXXA", 0), ("CXXB", 0)]
# overlay_regions': each region's work RAM, size and overlays, in the order of the overlays' declaration.
REGIONS = {
	"ZONES": ("hwram", 0x4000, ("alpha", "beta")),
	"NEXT": ("hwram", 0x1000, ("near",)),
	"STAGE": ("lwram", 0x18000, ("gamma", "delta")),
}
BOTH_CHECKS = ("files_found", "none_first", "both_in", "alpha_1", "gamma_1", "beta_1", "low_kept", "delta_1", "high_kept",
	"unload_one", "low_behind_high", "delta_again", "high_behind_low", "both_background", "not_dropped")
REGIONS_CHECKS = BOTH_CHECKS + ("addresses", "regions", "no_region", "near_calls", "first_region", "room_whole",
	"room_after", "room_filled", "room_kept", "heaps")
ONE_REGION_LOADS = [("ALPHA", 0), ("GAMMA", 0), ("BETA", 0), ("DELTA", 0)]
REGIONS_LOADS = ONE_REGION_LOADS + [("NEAR", 0), ("GAMMA", 0)]
# What must fail with the four in one region: all that needs an overlay of each half in.
ONE_REGION_FAILS = ("both_in", "alpha_1", "low_kept", "high_kept", "unload_one", "low_behind_high", "high_behind_low",
	"both_background", "not_dropped")
# overlay_lib's (#1155): the resident code's table set, then each overlay's three checks, LIBA's twice.
LIB_CHECKS = ("resident_set", "a_own", "a_copy", "a_kept", "b_own", "b_copy", "b_kept", "b_layer2d", "again_own",
	"again_copy", "again_kept")
LIB_LOADS = [("LIBA", 0), ("LIBB", 0), ("LIBA", 0)]
# What must fail with the overlays calling the program's one copy.
LIB_SHARED_FAILS = ("a_copy", "a_kept", "b_copy", "b_kept", "again_copy", "again_kept")
# libmic3d's functions the overlays call, and names of members of it that nothing in them uses.
LIB_USED = ("_mic3d_init", "_tlist_set", "_render_mesh_xform", "_render_end")
LIB_UNUSED = ("_model_draw", "_model_points_place", "_texture_set_")
# What the resident program must be smaller by with libmic3d in the overlays alone, at least: it is some 40 KB (#1155).
LIB_RESIDENT_SAVED = 0x6000
# overlay_mixed's (#1167).
MIXED_CHECKS = ("a_1", "a_2", "b_1", "l_1", "l_layer2d", "a_again")
MIXED_LOADS = [("MIXA", 0), ("MIXB", 0), ("MIXL", 0), ("MIXA", 0)]
# overlay_math's (#1172): the checks of each disc, and whether its one sine table is in the region.
MATH_DISCS = {
	"overlay_math": (("commands", "picture"), [("STAGE", 0)], True),
	"overlay_math_resident": (("commands", "picture"), [("STAGE", 0)], False),
	"overlay_math_sine": (("resident_sine", "commands", "picture"), [("STAGE", 0)], False),
	"overlay_math_two": (("a_sine", "b_sine"), [("MATHA", 0), ("MATHB", 0)], False),
}
# What the resident program must be smaller by with libmic3d and gamemath in STAGE, at least: it is some 57 KB.
MATH_RESIDENT_SAVED = 0x6000
# The same copies' names for the linker, what follows them left out (a type the compiler spells its own way).
CXX_NAMES = ("__Z15cxx_test_inline", "__Z17cxx_test_template", "_cxx_test_variable", "__ZN15cxx_test_member",
	"__ZTV15cxx_test_objectILm1E", "__Z14cxx_test_where")
# assets_ovl.c's mark and the numbers after it, as the assets are before overlay.py changes them: the rock's points, the
# sound's samples, the DSP program's commands, the disc's rock's points and the button's number.
ASSETS_MARK = 0x41535354
# The project's own headers (#1232), each the number of its <name>.txt.
OWN_HEADERS = ("own_before", "own_after", "own_twice", "own_folder")
ASSETS_NAMES = ("rock points", "sound samples", "DSP words", "disc rock points", *OWN_HEADERS, "button")
ASSETS_BEFORE = {"rock points": 4, "sound samples": 9000, "DSP words": 4, "disc rock points": 4,
	"own_before": 11, "own_after": 12, "own_twice": 13, "own_folder": 14, "button": 0}
# Jobs of the clean build: enough for the overlay's compile to start beside the assets' conversion (#1217).
ASSETS_JOBS = 16
# A COMDAT group whose name isn't weak, for saturn_overlay_cxx.cmake's control.
COMDAT_ASM = '\t.section .text.f,"axG",@progbits,_f,comdat\n\t.global _f\n_f:\n\trts\n\tnop\n'
# The overlays that define what runs before a load (#1218): the program, the name it defines and why the build says it
# can't. The one of C and assembly defines user_init in the assembly, and the one with a library in C.
_EARLY = "is used before any overlay is loaded, so it goes in the program"
_WHOLE = "replaces Janus's for the whole program"
START_FAULTS = (("user_init", "user_init", _EARLY), ("user_early_init", "user_early_init", _EARLY),
	("main", "main", _EARLY), ("sys_start", "sys_start", _EARLY), ("malloc", "malloc", _WHOLE),
	("watch_progress", "watch_progress", _WHOLE), ("mixed", "user_init", _EARLY), ("lib", "user_init", _EARLY))
# The overlays that define one of C++'s replaceable operator new and delete (#1219): the program and the operator as the
# build says it. The names libjanus defines weak, all 20 (c++-runtime.cxx).
OPERATOR_FAULTS = (
	("new", "operator new(std::size_t)"),
	("new_array", "operator new[](std::size_t)"),
	("new_nothrow", "operator new(std::size_t, const std::nothrow_t &)"),
	("new_array_nothrow", "operator new[](std::size_t, const std::nothrow_t &)"),
	("new_aligned", "operator new(std::size_t, std::align_val_t)"),
	("new_array_aligned", "operator new[](std::size_t, std::align_val_t)"),
	("new_aligned_nothrow", "operator new(std::size_t, std::align_val_t, const std::nothrow_t &)"),
	("new_array_aligned_nothrow", "operator new[](std::size_t, std::align_val_t, const std::nothrow_t &)"),
	("delete", "operator delete(void *)"),
	("delete_array", "operator delete[](void *)"),
	("delete_sized", "operator delete(void *, std::size_t)"),
	("delete_array_sized", "operator delete[](void *, std::size_t)"),
	("delete_nothrow", "operator delete(void *, const std::nothrow_t &)"),
	("delete_array_nothrow", "operator delete[](void *, const std::nothrow_t &)"),
	("delete_aligned", "operator delete(void *, std::align_val_t)"),
	("delete_array_aligned", "operator delete[](void *, std::align_val_t)"),
	("delete_sized_aligned", "operator delete(void *, std::size_t, std::align_val_t)"),
	("delete_array_sized_aligned", "operator delete[](void *, std::size_t, std::align_val_t)"),
	("delete_aligned_nothrow", "operator delete(void *, std::align_val_t, const std::nothrow_t &)"),
	("delete_array_aligned_nothrow", "operator delete[](void *, std::align_val_t, const std::nothrow_t &)"))
# Those that must not build, and what the build must say.
CXX_STATIC = "saturn.cmake: an overlay holds sections it can't: constructors or destructors"
NO_LINK = (("overlay_too_big_bin", "saturn.cmake: overlay BIG is bigger than its program's OVERLAY_REGION"),
	("overlay_cross_bin", "prohibited cross reference from .overlay.CROSSA to `_cross_b_run' in .overlay.CROSSB"),
	("overlay_cross_within_bin",
		"prohibited cross reference from .overlay.CROSSA to `_cross_b_run' in .overlay.CROSSB"),
	("overlay_cxx_constructor_bin", CXX_STATIC), ("overlay_cxx_destructor_bin", CXX_STATIC),
	("overlay_cxx_atexit_bin", "the overlay calls atexit()"),
	*((f"overlay_start_{fault}_bin", f"saturn.cmake: overlay START of overlay_start_{fault}: {name} {why}")
		for fault, name, why in START_FAULTS),
	*((f"overlay_operator_{form}_bin",
		f"saturn.cmake: overlay START of overlay_operator_{form}: {operator} {_WHOLE}")
		for form, operator in OPERATOR_FAULTS))
# SDK discs reach the program near frame 855 (#832); the runs stop at the end of the frame the program's last line went
# out in (#621), FRAMES is only the cap.
FRAMES = 1680
# overlay_background's cap: its loads wait for the V blank, and DELTA's file is read five times, one of them cut.
BACKGROUND_FRAMES = 2700
LAST_LINE = "overlay: end"
LINE = re.compile(r"^overlay: (\w+) (PASS|FAIL) ([0-9A-F]{8})$")
LOAD = re.compile(r"^overlay: load (\w+) (-?\d+)$")
# A load in the background: its frames, the fields they took and the longest a frame's work was, in microseconds.
TIME = re.compile(r"^overlay: time (\w+) (\d+) (\d+) (\d+)$")


def nm_symbols(nm, elf):
	"""{name: address} of the .elf's symbols."""
	r = subprocess.run([nm, str(elf)], capture_output=True, text=True)
	symbols = {}
	for line in r.stdout.splitlines():
		f = line.split()
		if len(f) == 3:
			symbols[f[2]] = int(f[0], 16)
	return symbols


def program_lines(text):
	"""{check: (PASS or FAIL, value)}, [(name, result)] of the loads, and whether the program said it ended."""
	found = {}
	loads = []
	ended = False
	for line in text.splitlines():
		m = LINE.match(line)
		if m:
			found[m.group(1)] = (m.group(2), int(m.group(3), 16))
			continue
		m = LOAD.match(line)
		if m:
			loads.append((m.group(1), int(m.group(2))))
			continue
		if line == LAST_LINE:
			ended = True
	return found, loads, ended


def find_overlay(iso, data):
	"""The offset in the disc's image of the sector that starts with the file data, if exactly one does."""
	offsets = [o for o in range(0, len(iso) - len(data) + 1, SECTOR) if iso[o:o + len(data)] == data]
	return offsets[0] if len(offsets) == 1 else None


def check_link(out, n, nm):
	"""nm's addresses, the overlays' files and the disc's copies of n; returns whether they are right."""
	ram, region_size, overlays = DISCS[n]
	entries = [f"_{name.lower()}_run" for name, _ in overlays]
	symbols = nm_symbols(nm, out / f"{n}.elf")
	need = ["___janus_overlay_region_start", "___janus_overlay_region_end", "___janus_lwram_start",
		"___janus_lwram_size", "___janus_hwram_start", "___janus_hwram_size"] + entries
	missing = [s for s in need if s not in symbols]
	if missing:
		print(f"FAIL {n}: no {', '.join(missing)} in its .elf (nm)")
		return False
	start, end = symbols["___janus_overlay_region_start"], symbols["___janus_overlay_region_end"]
	# The work RAM OVERLAY_REGION names, as janus.x gives it.
	ram_start, ram_size = symbols[f"___janus_{ram}_start"], symbols[f"___janus_{ram}_size"]
	if end - start != region_size or not ram_start <= start < end <= ram_start + ram_size:
		print(f"FAIL {n}: the region 0x{start:08X}..0x{end:08X}, not {region_size:#x} bytes in {ram} "
			f"(0x{ram_start:08X}, {ram_size:#x} bytes)")
		return False
	outside = [f for f in entries if not start + OVL_HEADER_SIZE <= symbols[f] < end]
	if outside:
		print(f"FAIL {n}: {', '.join(outside)} not in the region past its header")
		return False

	binary = (out / f"{n}.bin").read_bytes()
	for name, index in overlays:
		size = symbols.get(f"___janus_overlay_{name}_size")
		path = out / f"{n}.overlays" / f"{name}.OVL"
		data = path.read_bytes() if path.is_file() else b""
		if size != len(data) or len(data) <= OVL_HEADER_SIZE:
			print(f"FAIL {n}: ___janus_overlay_{name}_size {size}, {path.name} {len(data)} bytes")
			return False
		if (data[:4] != OVL_MAGIC or data[4] != OVL_VERSION or data[OVL_INDEX] != index
				or int.from_bytes(data[OVL_SIZE:OVL_SIZE + 4], "big") != len(data)):
			print(f"FAIL {n}: {path.name}'s header {data[:12].hex()} isn't JOVL, version {OVL_VERSION}, index {index} "
				f"and its size")
			return False
		copy = out / f"{n}.cd" / f"{name}.OVL"
		if not copy.is_file() or copy.read_bytes() != data:
			print(f"FAIL {n}: the disc's {name}.OVL isn't the one the build wrote")
			return False
		# The binary is the resident code alone: an overlay's code and data, past its header, aren't in it.
		if data[OVL_HEADER_SIZE:] in binary:
			print(f"FAIL {n}: {n}.bin holds {name}'s code")
			return False
	print(f"PASS {n}: the region 0x{start:08X}..0x{end:08X} in {ram}, the {len(overlays)} overlays' functions in it, their "
		f"files and the disc's copies, and {n}.bin ({len(binary)} bytes) without them")
	return True


def check_regions(out, nm):
	"""overlay_regions' regions and its overlays' functions in them; returns whether they are right."""
	n = "overlay_regions"
	symbols = nm_symbols(nm, out / f"{n}.elf")
	place = {}
	for name, (ram, size, overlays) in REGIONS.items():
		start = symbols.get(f"___janus_overlay_region_{name}_start", 0)
		end = symbols.get(f"___janus_overlay_region_{name}_end", 0)
		ram_start = symbols[f"___janus_{ram}_start"]
		if end - start != size or not ram_start <= start < end <= ram_start + symbols[f"___janus_{ram}_size"]:
			print(f"FAIL {n}: {name} 0x{start:08X}..0x{end:08X}, not {size:#x} bytes in {ram}")
			return False
		outside = [f for f in overlays if not start + OVL_HEADER_SIZE <= symbols[f"_{f}_run"] < end]
		if outside:
			print(f"FAIL {n}: {', '.join(outside)} not in {name}")
			return False
		place[name] = (start, end)
	if place["NEXT"][0] < place["ZONES"][1] or symbols["___end"] != place["NEXT"][1]:
		print(f"FAIL {n}: NEXT isn't between ZONES and the heap")
		return False
	print(f"PASS {n}: " + ", ".join(f"{name} 0x{a:08X}..0x{b:08X}" for name, (a, b) in place.items())
		+ ", each with its overlays' functions")
	return True


def weak_names(nm, path):
	"""The weak names an object defines."""
	r = subprocess.run([nm, "-P", "-g", "--defined-only", str(path)], capture_output=True, text=True, check=True)
	return [f[0] for f in map(str.split, r.stdout.splitlines()) if len(f) > 1 and f[1] in "WVu"]


def check_cxx(out, base, sdk, cmake, nm):
	"""overlay_cxx's names and objects, and the control of saturn_overlay_cxx.cmake; returns whether they are right."""
	n = "overlay_cxx"
	r = subprocess.run([nm, str(out / f"{n}.elf")], capture_output=True, text=True, check=True)
	symbols = [(f[2], int(f[0], 16)) for f in map(str.split, r.stdout.splitlines()) if len(f) == 3]
	where = dict(symbols)
	start, end = where["___janus_overlay_region_start"], where["___janus_overlay_region_end"]
	for name in CXX_NAMES:
		inside = [start <= a < end for s, a in symbols if s.startswith(name)]
		if sorted(inside) != [False, True, True]:
			print(f"FAIL {n}: {name} {inside.count(False)} times out of the region and {inside.count(True)} in it, not "
				f"once and twice")
			return False
	for name in ("CXXA", "CXXB"):
		weak = weak_names(nm, out / f"{n}.overlays" / f"{name}.o")
		if weak:
			print(f"FAIL {n}: weak names in {name}.o: {' '.join(weak)}")
			return False
	print(f"PASS {n}: each of the {len(CXX_NAMES)} shared names once in the resident code and once in each overlay, and "
		f"no weak name in the overlays' objects")

	# The control: the same objects without what the build does to them, which have weak names, and a COMDAT group with a
	# name that isn't weak, which nothing would make the overlay's own.
	objects = sorted(p for p in out.rglob("cxx_a*.o*") if p.suffix in (".o", ".obj") and "_CXXA.dir" in str(p.parent))
	if len(objects) != 2:
		print(f"FAIL {n}: CXXA's objects are {len(objects)}, not 2")
		return False
	tool = {t: Path(nm).with_name(Path(nm).name.replace("-nm", "-" + t)).as_posix()
		for t in ("nm", "objdump", "objcopy", "ld", "as")}
	weak, group = base / "control-weak.o", base / "control-group.o"
	subprocess.run([tool["ld"], "-r", "-o", str(weak), *map(str, objects)], check=True)
	subprocess.run([tool["as"], "-o", str(group), "-"], check=True, text=True, input=COMDAT_ASM)
	for path, message in ((weak, "weak names left in the overlay"), (group, "COMDAT groups left in the overlay")):
		r = subprocess.run([cmake, f"-DOBJECT={path.as_posix()}", f"-DPROGRAM={n}", "-DOVERLAY=CXXA", "-DCHECK_ONLY=ON",
			f"-DNM={tool['nm']}", f"-DOBJDUMP={tool['objdump']}", f"-DOBJCOPY={tool['objcopy']}",
			"-P", str(sdk / "cmake" / "saturn_overlay_cxx.cmake")], capture_output=True, text=True)
		# CMake breaks its messages' lines.
		text = " ".join((r.stdout + r.stderr).split())
		if r.returncode == 0 or message not in text:
			print(f"FAIL {n}: the control {path.name}: exit {r.returncode}, without {message!r} in:\n{text[-2000:]}")
			return False
	print(f"PASS {n}: the controls are refused: CXXA's objects as ld -r leaves them, for their weak names, and a COMDAT "
		f"group with none, for the group")
	return True


def check_libraries(out, nm):
	"""The overlays' libraries (#1155), read back from the .elf and the .map; returns whether they are right."""
	n = "overlay_lib"
	r = subprocess.run([nm, str(out / f"{n}.elf")], capture_output=True, text=True, check=True)
	symbols = [(f[2], int(f[0], 16)) for f in map(str.split, r.stdout.splitlines()) if len(f) == 3]
	where = dict(symbols)
	start, end = where["___janus_overlay_region_start"], where["___janus_overlay_region_end"]
	# The program's copy and each overlay's, told by libmic3d's state: LTO may inline the resident code's functions and
	# give its names a suffix, so the functions are asked of the overlays alone.
	for name, copies in (("___state", [False, True, True]), ("_mic3d_init", [True, True]),
			("_tlist_set", [True, True]), ("_render_mesh_xform", [True, True])):
		inside = sorted(start <= a < end for s, a in symbols
			if s == name or (name == "___state" and s.startswith(name + ".")))
		if inside != copies:
			print(f"FAIL {n}: {name} {inside.count(False)} times out of the region and {inside.count(True)} in it, not "
				f"{copies.count(False)} and {copies.count(True)}")
			return False
	unused = sorted({s for s, _ in symbols if s.startswith(LIB_UNUSED)})
	if unused:
		print(f"FAIL {n}: what nothing uses is linked: {' '.join(unused)}")
		return False
	# The .map, past what the link discarded: each overlay's section has the library's input sections.
	placed = (out / f"{n}.map").read_text(errors="replace").split("Linker script and memory map", 1)[-1]
	for ovl in ("LIBA", "LIBB"):
		missing = [s for s in LIB_USED if f".overlay.{ovl}.text.{s[1:]}" not in placed]
		if missing:
			print(f"FAIL {n}: {n}.map has no {', '.join(missing)} in .overlay.{ovl}")
			return False
	# The resident size: ___bss_end with libmic3d in the overlays alone and in the program alone.
	ends = {p: nm_symbols(nm, out / f"{p}.elf")["___bss_end"] for p in ("overlay_lib_alone", "overlay_lib_program")}
	saved = ends["overlay_lib_program"] - ends["overlay_lib_alone"]
	if saved < LIB_RESIDENT_SAVED:
		print(f"FAIL {n}: the resident program ends at 0x{ends['overlay_lib_alone']:08X} with libmic3d in the overlays "
			f"and 0x{ends['overlay_lib_program']:08X} with it in the program: {saved} bytes less, not {LIB_RESIDENT_SAVED}")
		return False
	print(f"PASS {n}: the program and each overlay have their own libmic3d, nothing unused is linked, and in the "
		f"overlays alone the resident program is {saved} bytes smaller")
	return True


def check_math(out, nm):
	"""The sine tables of the programs with gamemath in their overlays (#1172); returns whether they are right."""
	ends = {}
	for n, (_, _, inside) in MATH_DISCS.items():
		r = subprocess.run([nm, str(out / f"{n}.elf")], capture_output=True, text=True, check=True)
		symbols = [(f[2], int(f[0], 16)) for f in map(str.split, r.stdout.splitlines()) if len(f) == 3]
		where = dict(symbols)
		start, end = where["___janus_overlay_region_start"], where["___janus_overlay_region_end"]
		ends[n] = where["___bss_end"]
		# A local of one file, to which LTO may add a suffix.
		tables = [start <= a < end for s, a in symbols if s.startswith("__lut_brads_sin")]
		if tables != [inside]:
			print(f"FAIL {n}: {len(tables)} sine tables, {sum(tables)} in the region: not one, "
				f"{'in' if inside else 'out of'} it")
			return False
	saved = ends["overlay_math_resident"] - ends["overlay_math"]
	if saved < MATH_RESIDENT_SAVED:
		print(f"FAIL overlay_math: the resident program is {saved} bytes smaller than overlay_math_resident, not "
			f"{MATH_RESIDENT_SAVED}")
		return False
	print(f"PASS overlay_math: one sine table in each program, in the overlay's region only where nothing resident "
		f"calls it, and the resident program {saved} bytes smaller than with libmic3d in it")
	return True


def assets_values(out):
	"""The numbers ASSETS.OVL holds after ASSETS_MARK: its headers' as it was compiled with them."""
	data = (out / "overlay_assets.overlays" / "ASSETS.OVL").read_bytes()
	at = data.find(ASSETS_MARK.to_bytes(4, "big"))
	return None if at < 0 else dict(zip(ASSETS_NAMES, struct.unpack_from(f">{len(ASSETS_NAMES)}I", data, at + 4)))


def check_assets(out, cmake):
	"""#1217, #1232: the overlay's headers are its program's. A clean build of it alone, many jobs at once, a second one,
	and then each asset and header changed: the overlay must be compiled again with the new numbers."""
	build = [cmake, "--build", str(out), "--target", "overlay_assets_disc", "--parallel", str(ASSETS_JOBS)]
	r = subprocess.run(build, capture_output=True, text=True)
	if r.returncode:
		print("FAIL overlay_assets: a clean build of an overlay that includes its program's assets:")
		print(buildlog.command_failure(build, r))
		return False
	before = assets_values(out)
	if before != ASSETS_BEFORE:
		print(f"FAIL overlay_assets: ASSETS.OVL holds {before}, not {ASSETS_BEFORE}")
		return False
	print(f"PASS overlay_assets: a clean build with {ASSETS_JOBS} jobs compiles the overlay after its program's headers")
	runs = lambda: [len((out / "own_headers" / f"{n}.h.runs").read_text().split()) for n in OWN_HEADERS]
	if runs() != [1] * len(OWN_HEADERS):
		print(f"FAIL overlay_assets: the clean build ran the project's header commands {runs()} times, not once each")
		return False
	image = out / "overlay_assets.overlays" / "ASSETS.OVL"
	made = image.stat().st_mtime_ns
	r = subprocess.run(build, capture_output=True, text=True)
	if r.returncode or image.stat().st_mtime_ns != made or "Overlay ASSETS of" in r.stdout or runs() != [1] * len(OWN_HEADERS):
		print("FAIL overlay_assets: a second build with nothing changed did something:")
		print(buildlog.command_failure(build, r))
		return False
	print("PASS overlay_assets: each of the project's own headers is made once, and a second build does nothing")
	source = out / "assets_src"
	for name in OWN_HEADERS:
		(source / f"{name}.txt").write_text(f"{ASSETS_BEFORE[name] + 100}\n")
	# A point and a face more in each model, a shorter sound and one command more in the DSP's program.
	for name in ("rock.obj", "rockfile.obj"):
		(source / name).write_text((source / name).read_text() + "v 0 0 -20\nf 1 4 5\n")
	with wave.open(str(source / "coin.wav"), "rb") as sound:
		params, frames = sound.getparams(), sound.readframes(sound.getnframes() // 2)
	with wave.open(str(source / "coin.wav"), "wb") as sound:
		sound.setparams(params)
		sound.writeframes(frames)
	program = (source / "add.dsp").read_text()
	(source / "add.dsp").write_text(program.replace("\tEND", "\tMOV 0,CT3\n\tEND"))
	r = subprocess.run(build, capture_output=True, text=True)
	if r.returncode:
		print(buildlog.command_failure(build, r))
		return False
	after = assets_values(out)
	# The button's number is Janus's own art's: nothing here changes it.
	stale = [n for n in ASSETS_NAMES[:-1] if after is None or after[n] == before[n]]
	if stale:
		print(f"FAIL overlay_assets: the assets changed and ASSETS.OVL still has the old {', '.join(stale)}: {after}")
		return False
	if runs() != [2] * len(OWN_HEADERS):
		print(f"FAIL overlay_assets: the headers' inputs changed and their commands have run {runs()} times, not twice")
		return False
	print("PASS overlay_assets: each asset changed compiles the overlay again: " +
		", ".join(f"{n} {before[n]} to {after[n]}" for n in ASSETS_NAMES[:-1]))
	return True


def damage(out, base, n):
	"""n's disc with ALPHA's, BETA's and GAMMA's files each damaged in its own way, as <n>_damaged.iso and .cue in base;
	returns whether it was made."""
	iso = (out / f"{n}.iso").read_bytes()
	damaged = bytearray(iso)
	for name, index in OVERLAYS:
		data = (out / f"{n}.overlays" / f"{name}.OVL").read_bytes()
		at = find_overlay(iso, data)
		if at is None:
			print(f"FAIL {n}_damaged: {name}.OVL isn't at one sector of {n}.iso")
			return False
		if name == "ALPHA":
			damaged[at + OVL_INDEX] ^= 0x40	# the header's index: another overlay's file
		elif name == "BETA":
			damaged[at + OVL_HEADER_SIZE] ^= 0x01	# the first byte of its code: the CRC
		else:
			damaged[at + OVL_BUILD_ID] ^= 0x01	# the build id: another build's file
	(base / f"{n}_damaged.iso").write_bytes(damaged)
	cue = (out / f"{n}.cue").read_text(encoding="ascii")
	if cue.count(f'"{n}.iso"') != 1:
		print(f"FAIL {n}_damaged: {n}.cue doesn't name {n}.iso once")
		return False
	(base / f"{n}_damaged.cue").write_text(cue.replace(f'"{n}.iso"', f'"{n}_damaged.iso"'), encoding="ascii")
	return True


def check_bytes(out, nm):
	"""overlay_bytes' own files (#1267): the ones the build made from the overlays' of its own link, and in the disc."""
	n = "overlay_bytes"
	for name in ("ALPHA", "BETA"):
		made = (out / f"{n}.overlays" / f"{name}.OVL").read_bytes()
		copy = out / f"{n}.cd" / f"{name}.RAW"
		if not copy.is_file() or copy.read_bytes() != made:
			print(f"FAIL {n}: the disc's {name}.RAW isn't the {name}.OVL the build wrote")
			return False
	print(f"PASS {n}: the program's own files hold the overlays of its own link")
	return True


def check_run(run, name, cue, base, want_loads, want_checks, frames, want_fails=(), values=None):
	"""Run the disc and compare its loads and checks; returns whether they are right. want_fails are a control's: the
	checks that must fail, and no other. values, if given, gets each check's value."""
	failed, report, text = run_disc(run, name, cue, frames, base, LAST_LINE)
	print(report)
	if failed:
		return False
	found, loads, ended = program_lines(text)
	if values is not None:
		values.update({c: v for c, (_, v) in found.items()})
	if not ended:
		print(f"FAIL {name}: the program didn't say {LAST_LINE!r}")
		return False
	for m in filter(None, map(TIME.match, text.splitlines())):
		print(f"     {name}: {m.group(1)} loaded in the background in {m.group(2)} frames, {m.group(3)} fields, the longest "
			f"a frame's reads and poll took {m.group(4)} us")
	if loads != want_loads:
		print(f"FAIL {name}: the loads {loads}, expected {want_loads}")
		return False
	if set(found) != set(want_checks):
		print(f"FAIL {name}: the checks {sorted(found)}, expected {sorted(want_checks)}")
		return False
	bad = [c for c in want_checks if (found[c][0] == "PASS") == (c in want_fails)]
	if bad:
		print(f"FAIL {name}: " + ", ".join(f"{c} {found[c][0]} {found[c][1]:08X}" for c in bad))
		return False
	if want_fails:
		print(f"PASS {name}: the control: {', '.join(want_fails)} fail, and the other "
			f"{len(want_checks) - len(want_fails)} checks pass")
		return True
	print(f"PASS {name}: the {len(want_loads)} loads gave {[r for _, r in want_loads]}, and the {len(want_checks)} "
		f"checks passed")
	return True


def main():
	parser = argparse.ArgumentParser(description="A disc's resident code loads its overlays into their region (#905).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"overlay.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("overlay.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	cache = Path(args.build).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR", "SATURN_TOOLCHAIN"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	project = sdk / "tests" / "overlay"
	nm = shutil.which("sh2eb-elf-nm", path=str(Path(entries["SATURN_TOOLCHAIN"]) / "bin"))
	if nm is None:
		print(f"FAIL: no sh2eb-elf-nm in {entries['SATURN_TOOLCHAIN']}/bin")
		return 1
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-overlay-"))
	base.mkdir(parents=True, exist_ok=True)
	out = base / "build"
	try:
		configure = [cmake, "-S", str(project), "-B", str(out), "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		# 1. What must build, in one build.
		for cmd in (configure, [cmake, "--build", str(out), "--target", "overlay_disc", "overlay_high_disc",
				"overlay_background_disc", "overlay_cxx_disc", "overlay_big_fits_bin", "overlay_cxx_in_c_bin",
				"overlay_regions_disc", "overlay_one_region_disc", "overlay_slave_disc", "overlay_slave_stale_disc",
				"overlay_cross_regions_bin", "overlay_start_ok_bin", "overlay_operator_ok_bin", "overlay_lib_disc",
				"overlay_lib_shared_disc", "overlay_lib_alone_bin", "overlay_lib_program_bin", "overlay_mixed_disc",
				"overlay_bytes_disc", "overlay_bytes_control_disc", *(f"{n}_disc" for n in MATH_DISCS)]):
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1
		print("PASS overlay_big_fits: a 4 KB overlay links in a region of 8 KB")
		print("PASS overlay_cxx_in_c: an overlay in C++ links in a program in C")
		print("PASS overlay_cross_regions: an overlay that calls one of another region links")
		print("PASS overlay_start_ok: an overlay with a static user_init of its own, or that calls malloc, links")
		print("PASS overlay_operator_ok: an overlay that uses new and delete, with a class's own operators, links")

		# 2. The headers of the program's assets (#1217), which no build above made.
		ok = check_assets(out, cmake)
		# 3. Those that must not link, each target alone, so that nothing else fails in its build.
		for name, message in NO_LINK:
			r = subprocess.run([cmake, "--build", str(out), "--target", name], capture_output=True, text=True)
			text = (r.stdout or "") + (r.stderr or "")
			if r.returncode != 0 and message in text:
				print(f"PASS {name}: the build stops: {message}")
			else:
				ok = False
				print(f"FAIL {name}: exit {r.returncode}, without {message!r} in:\n{text[-2000:]}")

		# 4. What linked, read back.
		for n in DISCS:
			ok = check_link(out, n, nm) and ok
		ok = check_cxx(out, base, sdk, cmake, nm) and ok
		ok = check_regions(out, nm) and ok
		ok = check_libraries(out, nm) and ok
		ok = check_math(out, nm) and ok
		ok = check_bytes(out, nm) and ok

		# 5. The discs on the native.
		discs = [("overlay", out / "overlay.cue", LOADS, CHECKS, FRAMES),
			("overlay_high", out / "overlay_high.cue", LOADS, CHECKS, FRAMES),
			("overlay_background", out / "overlay_background.cue", BACKGROUND_LOADS, BACKGROUND_CHECKS, BACKGROUND_FRAMES),
			("overlay_cxx", out / "overlay_cxx.cue", CXX_LOADS, CXX_CHECKS, FRAMES),
			("overlay_mixed", out / "overlay_mixed.cue", MIXED_LOADS, MIXED_CHECKS, FRAMES)]
		for n, want_checks, frames in (("overlay", DAMAGED_CHECKS, FRAMES),
				("overlay_background", BACKGROUND_DAMAGED_CHECKS, BACKGROUND_FRAMES)):
			if damage(out, base, n):
				discs.append((f"{n}_damaged", base / f"{n}_damaged.cue", DAMAGED_LOADS, want_checks, frames))
			else:
				ok = False
		for name, cue, want_loads, want_checks, frames in discs:
			ok = check_run(run, name, cue, base, want_loads, want_checks, frames) and ok
		ok = check_run(run, "overlay_regions", out / "overlay_regions.cue", base, REGIONS_LOADS, REGIONS_CHECKS,
			BACKGROUND_FRAMES) and ok
		ok = check_run(run, "overlay_one_region", out / "overlay_one_region.cue", base, ONE_REGION_LOADS, BOTH_CHECKS,
			BACKGROUND_FRAMES, ONE_REGION_FAILS) and ok
		ok = check_run(run, "overlay_lib", out / "overlay_lib.cue", base, LIB_LOADS, LIB_CHECKS, FRAMES) and ok
		ok = check_run(run, "overlay_lib_shared", out / "overlay_lib_shared.cue", base, LIB_LOADS, LIB_CHECKS, FRAMES,
			LIB_SHARED_FAILS) and ok
		ok = check_run(run, "overlay_bytes", out / "overlay_bytes.cue", base, BYTES_LOADS, BYTES_CHECKS,
			BACKGROUND_FRAMES) and ok
		ok = check_run(run, "overlay_bytes_control", out / "overlay_bytes_control.cue", base, BYTES_LOADS, BYTES_CHECKS,
			BACKGROUND_FRAMES, BYTES_CONTROL_FAILS) and ok
		ok = check_run(run, "overlay_slave", out / "overlay_slave.cue", base, SLAVE_LOADS, SLAVE_CHECKS,
			BACKGROUND_FRAMES) and ok
		ok = check_run(run, "overlay_slave_stale", out / "overlay_slave_stale.cue", base, SLAVE_LOADS, SLAVE_CHECKS,
			BACKGROUND_FRAMES, SLAVE_STALE_FAILS) and ok
		pictures = {}
		for n, (want_checks, want_loads, _) in MATH_DISCS.items():
			values = {}
			ok = check_run(run, n, out / f"{n}.cue", base, want_loads, want_checks, FRAMES, values=values) and ok
			if "picture" in want_checks:
				pictures[n] = values.get("picture")
		if None in pictures.values() or len(set(pictures.values())) != 1:
			ok = False
			print("FAIL overlay_math: STAGE's commands differ: " + ", ".join(f"{n} {v}" for n, v in pictures.items()))
		else:
			print(f"PASS overlay_math: STAGE's commands are the same in {', '.join(pictures)}")

		if not ok:
			return 1
		print("overlay: the resident code loads its three overlays in turn into the region, in low work RAM and in high "
			"work RAM, and in the background with no frame lost; a region too small and a cross reference don't link; each "
			"damaged file is refused with its error; in C++ each side has its own copy of what it shares; and with "
			"several regions a load in one leaves the others' overlays as they were; and the slave's cache is purged when asked")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
