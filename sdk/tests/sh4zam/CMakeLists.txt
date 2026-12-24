# Name:         CMakeLists.txt
# Description:  sh4zam's own unit tests on Janus (#96): the fork's Sh4zamTests, built by the fork's CMake on the
#               Saturn target (SHZ_SH2) into a disc per suite, with the libGimbal fork (#95) as their framework and
#               cglm as their reference; each report goes out through printf and --sci-out.
# Version:      0.5.0
# Created:      05-12-2026
# Modified:     24-12-2026 (0.5.0: the fixed-point API's tests on the host, #96; MEMORY_PEAKS, #535),
#               16-12-2026 (0.4.1: frames counted from power on with the console drive's boot, #832),
#               08-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as tests/libgimbal is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory;
# SH4ZAM_DIR is a checkout of the fork (cheviman/sh4zam, branch saturn), LIBGIMBAL_DIR one of the libGimbal fork
# (#95) with its submodules, and CGLM_DIR one of cglm at the commit sh4zam's test/cglm submodule pins (b9b570b).
#   cmake -S sdk/tests/sh4zam -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSH4ZAM_DIR=<fork> -DLIBGIMBAL_DIR=<fork>
#   	-DCGLM_DIR=<cglm> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
# Without SATURN_SDK and the toolchain it is the host's control: the same suites in one Sh4zamTests executable, with
# the host's compiler and the same three checkouts (sdk/tests/sh4zam.py builds both).

cmake_minimum_required(VERSION 3.21)
project(sh4zam_suite LANGUAGES C CXX ASM)

set(_saturn OFF)
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "sh2")
	set(_saturn ON)
	if(NOT SATURN_SDK)
		message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
	endif()
endif()
foreach(_dir_file IN ITEMS "SH4ZAM_DIR;include/sh4zam/shz_sh4zam.h" "LIBGIMBAL_DIR;lib/lib/lz4/lib/lz4.c"
		"CGLM_DIR;include/cglm/cglm.h")
	list(GET _dir_file 0 _dir)
	list(GET _dir_file 1 _file)
	if(NOT ${_dir} OR NOT EXISTS "${${_dir}}/${_file}")
		message(FATAL_ERROR "${_dir} is not a checkout with ${_file}")
	endif()
endforeach()
if(_saturn)
	add_subdirectory("${SATURN_SDK}" sdk)
else()
	# The host has the same threadless libGimbal the Saturn has, so both run the same code.
	set(TINYCTHREAD_ENABLE_THREADS OFF CACHE BOOL "" FORCE)
	set(GBL_LZ4_FROM_SOURCE ON CACHE BOOL "" FORCE)
	# The fixed-point API's host run (sh4zam_fixed.py) is over gamemath, which takes GCC or clang (sdk/host).
	option(SH4ZAM_FIXED_HOST "Build the fixed-point tests for the PC" OFF)
	if(SH4ZAM_FIXED_HOST)
		get_filename_component(_sdk "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
		set(SATURN_HOST_DIR "${_sdk}/host")
		set(SATURN_HOST_JANUS_DIR "${_sdk}/janus")
		include("${_sdk}/cmake/saturn_host.cmake")
	endif()
endif()

# The XMTRX suite's disc is larger than high work RAM (#502): 1,213,812 bytes of .text, .rodata and .eh_frame at
# Release, 183,120 past ram's end (its link, 07-12-2026). Every function and table whose name holds xmtrx, the suite's
# and sh4zam's XMTRX functions, goes to low work RAM (saturn.cmake's LOW_WORK_RAM_SECTIONS): 241,740 bytes of code
# and 21,463 of tables in that disc. With those alone it linked and stopped at its first case, libGimbal's allocator
# failing: malloc's heap, from the program's end to high work RAM's, had 21,124 bytes, where the six discs that run
# had 217,876 to 316,724. So libstdc++'s ryu tables (std::to_chars for floats, floating_to_chars.o, 137,623 bytes) go
# there too, which leaves it 138,308. Its low work RAM section is 379,484 bytes (07-12-2026). Every disc takes the
# same patterns, the ryu tables and a few KB of the rest in the others.
# As tests/libgimbal: the master's stack at the top of low work RAM, now above those sections (janus.x checks it):
# 640 KB of it, its end at 00260000H, leaves them 384 KB.
# The stack goes 6,612 bytes down in seven of the discs and 18,444 in the complex numbers' (Sh4zamTests_7): 64 KB would
# do. The peak of malloc's heap, its used blocks with their headers, is 45,732 to 48,612 bytes, the most the XMTRX
# suite's (Sh4zamTests_4), so 21,124 weren't enough and 138,308 were; the least room is the memory suite's, 103,128
# bytes (sdk/tests/memory_peaks.py, #535, the native, 24-12-2026; a build moves the heap's up to 36 bytes).
# The memory suite's .bss ran 93,132 bytes past high work RAM's end (___end 06116BCCH, its map, 08-12-2026): its
# buffers are the function-local statics of its memcpy templates, .bss._ZZ<...>memcpy_verify<...>, memcpy_bench and
# memcpy_offset_bench, 211,456 bytes. Their .bss patterns put them in low work RAM's zeroed part, in no file (#532),
# beside the 119,536 bytes of the loaded patterns, below the stack's end. Not the alignment sweeps' 4,608 bytes, which
# a wider .bss._ZZ*memcpy* also took: memcpy_alignment_sweep_full's 33,792 copies over them ran 1,667 frames from low
# work RAM, its 16-bit bus, and 1,224 from high work RAM, and the suite ended at frame 4,769 against 4,144 with the
# ODE (the native, 08-12-2026).
#? Low work RAM's speed against high work RAM's is the native's; the console's is not measured (#117).
set(SHZ_SATURN_DISC_OPTIONS
	IP_TITLE "SATURN-FULLSET SH4ZAM"
	IP_MASTER_STACK_ADDR 0x00300000
	IP_MASTER_STACK_SIZE 0x000A0000
	LOW_WORK_RAM_SECTIONS .text.*xmtrx* .text.*XMTRX* .rodata.*xmtrx* .rodata.*XMTRX* .rodata.*ryu*
		.bss._ZZ*memcpy_verify* .bss._ZZ*memcpy_bench* .bss._ZZ*memcpy_offset_bench*)

# The control: every float product one unit in the last place off (control_mulsf3.c), which the scalar suite must
# fail; sdk/tests/sh4zam.py builds only that suite's disc with it.
option(SH4ZAM_CONTROL "Build the control: float products one unit in the last place off" OFF)
if(SH4ZAM_CONTROL)
	list(APPEND SHZ_SATURN_DISC_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/control_mulsf3.c")
endif()

# Each disc prints its peak heap and its stack's deepest use at its end (#535, sdk/tests/memory_peaks.py).
option(MEMORY_PEAKS "Measure the discs' peak heap and stack" OFF)
option(MEMORY_PEAKS_CONTROL "Its control: a block and a call more, of known sizes" OFF)
if(MEMORY_PEAKS)
	if(MEMORY_PEAKS_CONTROL)
		list(APPEND SHZ_SATURN_DISC_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../memory_peaks/peaks_control.c")
	else()
		list(APPEND SHZ_SATURN_DISC_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../memory_peaks/peaks.c")
	endif()
endif()

# The benchmarks time each function with the host's clock (std::chrono) or the SH-4's performance counters; the
# Saturn has neither yet, so the correctness run leaves them out (one iteration each).
# The host's control leaves them out too, so both run the same cases the same number of times.
set(SHZ_DISABLE_BENCHMARKS ON CACHE BOOL "Disable SH4ZAM test benchmarks" FORCE)

set(GBL_ENABLE_TESTS OFF CACHE BOOL "Enable LibGimbal unit tests" FORCE)
add_subdirectory("${LIBGIMBAL_DIR}" libgimbal)
set(CGLM_SHARED OFF CACHE BOOL "" FORCE)
set(CGLM_STATIC ON CACHE BOOL "" FORCE)
set(CGLM_USE_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory("${CGLM_DIR}" cglm)
set(SHZ_ENABLE_TESTS ON CACHE BOOL "Enable SH4ZAM Unit Tests" FORCE)
add_subdirectory("${SH4ZAM_DIR}" sh4zam)
if(NOT _saturn)
	return()
endif()

# The libraries take Janus's compile, as a program's sources do (saturn_target_compile, #500), cglm too: it installs
# and exports its target, which the function's properties leave as it is.
saturn_target_compile(libGimbal tinycthread TinyRegexC lz4_static cglm sh4zam)
