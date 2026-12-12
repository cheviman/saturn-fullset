# Name:         CMakeLists.txt
# Description:  The profiling zones' test project (#693): the sample with three zones of known length on both SH-2,
#               built three ways: with PROFILE (profile_on), without it (profile_off), and from a copy of main.c
#               without the zones' lines (profile_stripped). sdk/tests/profile_zones.py configures it, runs it and
#               checks the trace, the frames and the binaries.
# Version:      0.1.0
# Created:      12-12-2026
# Modified:     12-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/profile_zones -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DPROFILE_ZONES_STRIPPED=<the copy of main.c without the zones' lines>

cmake_minimum_required(VERSION 3.21)
project(profile_zones LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT PROFILE_ZONES_STRIPPED)
	message(FATAL_ERROR "PROFILE_ZONES_STRIPPED is not set: the copy of main.c without the zones' lines")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The loops are frt_perf's (#114): the same code, whose cycles that test checks against the manual.
set(_loops "${CMAKE_CURRENT_SOURCE_DIR}/../frt_perf/loops.sx")

saturn_add_disc(profile_on
	SOURCES main.c "${_loops}"
	PROFILE
	IP_TITLE "SATURN-FULLSET PROFILE ZONES"
)
saturn_add_disc(profile_off
	SOURCES main.c "${_loops}"
	IP_TITLE "SATURN-FULLSET PROFILE ZONES"
)
# The copy lives in the build's folder: its include of profile_zones_test.h is found here.
saturn_add_disc(profile_stripped
	SOURCES "${PROFILE_ZONES_STRIPPED}" "${_loops}"
	IP_TITLE "SATURN-FULLSET PROFILE ZONES"
)
target_include_directories(profile_stripped PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
