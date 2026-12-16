# Name:         CMakeLists.txt
# Description:  The disc of sdk/tests/cd_replay (#652): a Play with the same start while that play still reads it,
#               built and run by sdk/tests/cd_replay.py, which writes the pattern file and passes its folder as
#               CD_PROBE_DATA.
# Version:      0.2.0
# Created:      16-12-2026
# Modified:     16-12-2026 (0.2.0: ZFILL.BIN after PAT.BIN, room for FAR to go far)
# Author:       Sebastian Toyos
#
#   cmake -S sdk/tests/cd_replay -B <build> -G <generator> --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DCD_PROBE_DATA=<folder with PAT.BIN>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cd_replay LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT CD_PROBE_DATA OR NOT EXISTS "${CD_PROBE_DATA}/PAT.BIN" OR NOT EXISTS "${CD_PROBE_DATA}/ZFILL.BIN")
	message(FATAL_ERROR "CD_PROBE_DATA is not a folder holding PAT.BIN and ZFILL.BIN: sdk/tests/cd_replay.py writes them")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cd_replay
	SOURCES main.c ../cd_probe/cd_probe.c
	FILES "${CD_PROBE_DATA}/PAT.BIN" "${CD_PROBE_DATA}/ZFILL.BIN"
	IP_TITLE "SATURN-FULLSET CD REPLAY"
)
