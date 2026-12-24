# Name:         CMakeLists.txt
# Description:  libGimbal's own unit tests on Janus (#95): the fork's GimbalTests, built by the fork's CMake with its
#               Saturn platform (GBL_SATURN) into one disc, whose report goes out through printf and --sci-out.
#               sdk/tests/libgimbal.py configures it, runs the disc and compares the report with the host's.
# Version:      0.5.0
# Created:      05-12-2026
# Modified:     24-12-2026 (0.5.0: MEMORY_PEAKS, #535; 0.4.0: the fork is the submodule libgimbal/ unless LIBGIMBAL_DIR, #845),
#               08-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/cjson is the same): SATURN_SDK is the repository's sdk/ folder, added
# as subdirectory. The fork (cheviman/libgimbal, branch saturn) is the submodule libgimbal/ beside this file, with its
# own three (tinycthread, tiny-regex-c, lz4); LIBGIMBAL_DIR names another checkout of it (#845).
#   cmake -S sdk/tests/libgimbal -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
# LIBGIMBAL_CONTROL=ON builds the control instead (below).

cmake_minimum_required(VERSION 3.21)
project(libgimbal_suite LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
set(LIBGIMBAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libgimbal" CACHE PATH "The libGimbal fork's checkout")
if(NOT EXISTS "${LIBGIMBAL_DIR}/lib/lib/lz4/lib/lz4.c")
	message(FATAL_ERROR "LIBGIMBAL_DIR is not a checkout of the fork with its submodules: "
		"git submodule update --init --recursive sdk/tests/libgimbal/libgimbal")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

option(LIBGIMBAL_CONTROL "Build the control: the unaligned loads libGimbal's Saturn platform takes away" OFF)

# The master's stack is the top of low work RAM, as tests/cjson's (map.h's LWRAM, 1 MB that libjanus doesn't use),
#  not the default 8.5 KB below the program: libGimbal takes its strings' and its tests' buffers with alloca
#  (GBL_ALLOCA), and its test scenario nests every suite's cases under its own frames. The deepest
#  disc goes 28,092 bytes down (GimbalTests_0_6, the lists, trees and hashes), then 18,092 (GimbalTests_49_51) and
#  7,272, and the other ten 6,612 to 6,820, over the default in the first two; so 64 KB would do, and the megabyte is
#  free of anything else. libgimbal_ram has the default 8.5 KB and goes 3,504.
# The peak of malloc's heap, its used blocks with their headers: 126,584 bytes of the 236,296 there are in
#  GimbalTests_0_6, 121,764 of 462,728 in GimbalTests_48_48 (the random numbers) and 44,780 to 55,524 in the others,
#  whose smallest heap is GimbalTests_31_32's 201,944; libgimbal_ram's 15,560 (sdk/tests/memory_peaks.py, #535, the
#  native, 24-12-2026).
set(GBL_SATURN_DISC_OPTIONS
	IP_TITLE "SATURN-FULLSET LIBGIMBAL"
	IP_MASTER_STACK_ADDR 0x00300000
	IP_MASTER_STACK_SIZE 0x00100000)

# Each disc prints its peak heap and its stack's deepest use at its end (#535, sdk/tests/memory_peaks.py).
option(MEMORY_PEAKS "Measure the discs' peak heap and stack" OFF)
option(MEMORY_PEAKS_CONTROL "Its control: a block and a call more, of known sizes" OFF)
set(_peaks "")
if(MEMORY_PEAKS)
	set(_peaks "${CMAKE_CURRENT_SOURCE_DIR}/../memory_peaks/peaks.c")
	set(GBL_SATURN_DISC_SOURCES ${_peaks})
	if(MEMORY_PEAKS_CONTROL)
		set(GBL_SATURN_DISC_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../memory_peaks/peaks_control.c")
	endif()
endif()

set(GBL_ENABLE_TESTS ON CACHE BOOL "Enable LibGimbal unit tests" FORCE)
add_subdirectory("${LIBGIMBAL_DIR}" libgimbal)

# libGimbal's libraries take Janus's compile, as a program's sources do (saturn_target_compile, #500).
# GimbalTestSuites is the fork's object library of the suites, which every range's disc links (its test/CMakeLists.txt).
saturn_target_compile(libGimbal tinycthread TinyRegexC lz4_static GimbalTestSuites)

# What the type registry takes (ram.c): the program that initializes it, and the same program without the call, whose
# sections' difference is libGimbal's code and data in a program.
saturn_add_disc(libgimbal_ram SOURCES ram.c ${_peaks} IP_TITLE "SATURN-FULLSET LIBGIMBAL RAM")
target_link_libraries(libgimbal_ram PRIVATE libGimbal)
saturn_add_disc(libgimbal_ram_baseline SOURCES ram.c IP_TITLE "SATURN-FULLSET LIBGIMBAL RAM")
target_compile_definitions(libgimbal_ram_baseline PRIVATE RAM_BASELINE)

# The control: libGimbal built with GBL_STRICT_ALIGNMENT at 0, the load gblHashMurmur's body makes as every other
# platform does, a longword read from wherever the key's bytes are. The SH-2 takes an address error on a longword
# access off a 4-byte boundary (SH7604 hardware manual, table 4.6, p. 71), so the hash suite, which hashes words
# at any offset, must stop the program at the first such load, where the platform's memcpy path runs on.
if(LIBGIMBAL_CONTROL)
	target_compile_definitions(libGimbal PUBLIC GBL_STRICT_ALIGNMENT=0)
endif()
