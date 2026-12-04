# Name:         CMakeLists.txt
# Description:  The cache timing disc (#227): loads and stores that hit the SH-2's cache at different spacings, timed
#               by the FRT counters (#114), shown on the screen for a console and left in VDP2 VRAM for
#               sdk/tests/cache_timing.py, which runs it on the native emulator.
# Version:      0.2.0
# Created:      29-11-2026
# Modified:     02-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cache_timing -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cache_timing LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cache_timing
	SOURCES main.c loops.sx
	IP_TITLE "SATURN-FULLSET CACHE TIMING"
)

# Bytes of NOPs in the program, another layout of it (#404); cache_timing.py's --pad.
set(CT_PADDING 0 CACHE STRING "bytes of NOPs linked into the program")
target_compile_definitions(cache_timing PRIVATE CT_PADDING=${CT_PADDING})
