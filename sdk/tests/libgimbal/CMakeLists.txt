# Name:         CMakeLists.txt
# Description:  libGimbal's own unit tests on Janus (#95): the fork's GimbalTests, built by the fork's CMake with its
#               Saturn platform (GBL_SATURN) into one disc, whose report goes out through printf and --sci-out.
#               sdk/tests/libgimbal.py configures it, runs the disc and compares the report with the host's.
# Version:      0.1.0
# Created:      05-12-2026
# Modified:     05-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/cjson is the same): SATURN_SDK is the repository's sdk/ folder, added
# as subdirectory, and LIBGIMBAL_DIR is a checkout of the fork (cheviman/libgimbal, branch saturn) with its three
# submodules (tinycthread, tiny-regex-c, lz4).
#   cmake -S sdk/tests/libgimbal -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DLIBGIMBAL_DIR=<fork>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
# LIBGIMBAL_CONTROL=ON builds the control instead (below).

cmake_minimum_required(VERSION 3.21)
project(libgimbal_suite LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT LIBGIMBAL_DIR OR NOT EXISTS "${LIBGIMBAL_DIR}/lib/lib/lz4/lib/lz4.c")
	message(FATAL_ERROR "LIBGIMBAL_DIR is not a checkout of the fork with its submodules: "
		"git clone -b saturn https://github.com/cheviman/libgimbal && git submodule update --init")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

option(LIBGIMBAL_CONTROL "Build the control: the unaligned loads libGimbal's Saturn platform takes away" OFF)

#? The master's stack is the top of low work RAM, as tests/cjson's (map.h's LWRAM, 1 MB that libjanus doesn't use),
#  not the default 8.5 KB below the program: libGimbal takes its strings' and its tests' buffers with alloca
#  (GBL_ALLOCA), and its test scenario nests every suite's cases under its own frames. How deep it goes on the
#  Saturn is not measured; the whole of low work RAM leaves the question out of the test.
set(GBL_SATURN_DISC_OPTIONS
	IP_TITLE "SATURN-FULLSET LIBGIMBAL"
	IP_MASTER_STACK_ADDR 0x00300000
	IP_MASTER_STACK_SIZE 0x00100000)

#? clock_gap.c: the calls picolibc's time() and timespec_get() make, which Janus doesn't give (the issue proposed in
#  #95's report). libGimbal's tests ask the time; the file says no clock is there. Every disc of the fork's
#  GimbalTests takes it (GBL_SATURN_DISC_SOURCES).
set(GBL_SATURN_DISC_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/clock_gap.c")

set(GBL_ENABLE_TESTS ON CACHE BOOL "Enable LibGimbal unit tests" FORCE)
add_subdirectory("${LIBGIMBAL_DIR}" libgimbal)

#? libGimbal's libraries take Janus's compile, as a program's sources do in saturn_add_disc (_saturn_program): its
#  compile options, its Release or Debug flags, janus.specs and janus-assert.specs. The SDK has no function that
#  gives a library of its own the program's compile (the issue proposed in #95's report); this is that function's
#  body, written once here. GimbalTestSuites is the fork's object library of the suites, which every range's disc
#  links (its test/CMakeLists.txt).
get_property(_options GLOBAL PROPERTY SATURN_PROGRAM_COMPILE_OPTIONS)
get_property(_janus_flags GLOBAL PROPERTY SATURN_PROGRAM_JANUS_FLAGS)
foreach(_lib IN ITEMS libGimbal tinycthread TinyRegexC lz4_static GimbalTestSuites)
	target_compile_options(${_lib} PRIVATE "${_options}" "${_janus_flags}" "-B${SATURN_JANUS_STAGE}/lib" -specs=janus.specs
		"-specs=${SATURN_SDK}/cmake/janus-assert.specs")
	# saturn_program's include folders, and the stage built before the library compiles (the plain signature,
	# as libGimbal's own CMakeLists.txt links its libraries).
	target_link_libraries(${_lib} saturn_program)
endforeach()

# What the type registry takes (ram.c): the program that initializes it, and the same program without the call, whose
# sections' difference is libGimbal's code and data in a program. Both take clock_gap.c, so it is not in the difference.
saturn_add_disc(libgimbal_ram SOURCES ram.c clock_gap.c IP_TITLE "SATURN-FULLSET LIBGIMBAL RAM")
target_link_libraries(libgimbal_ram PRIVATE libGimbal)
saturn_add_disc(libgimbal_ram_baseline SOURCES ram.c clock_gap.c IP_TITLE "SATURN-FULLSET LIBGIMBAL RAM")
target_compile_definitions(libgimbal_ram_baseline PRIVATE RAM_BASELINE)

# The control: libGimbal built with GBL_STRICT_ALIGNMENT at 0, the load gblHashMurmur's body makes as every other
# platform does, a longword read from wherever the key's bytes are. The SH-2 takes an address error on a longword
# access off a 4-byte boundary (SH7604 hardware manual, table 4.6, p. 71), so the hash suite, which hashes words
# at any offset, must stop the program at the first such load, where the platform's memcpy path runs on.
if(LIBGIMBAL_CONTROL)
	target_compile_definitions(libGimbal PUBLIC GBL_STRICT_ALIGNMENT=0)
endif()
