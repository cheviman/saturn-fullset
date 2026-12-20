# Name:         CMakeLists.txt
# Description:  The SAROO's switch to the console's own drive test project (#902): one disc that, with a SAROO in the
#               slot, hands the CD block to the console's drive, plays the music CD's track 1, stops, takes the block
#               back and reads a file from the SD; with no SAROO (the native), checks Janus's refusal and track 1
#               against the disc's own TOC. Its data track holds PATTERN.BIN and its track 2 is a short audio track,
#               both written by sdk/tests/saroo_cd.py, which configures it, runs it and prints the record.
# Version:      0.1.0
# Created:      20-12-2026
# Modified:     20-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/cdda is: the sound driver needs the 68000's toolchain, which the SDK's own
# build doesn't.
#   cmake -S sdk/tests/saroo_cd -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSAROO_CD_DATA=<folder with PATTERN.BIN and track.raw>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(saroo_cd LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT SAROO_CD_DATA OR NOT EXISTS "${SAROO_CD_DATA}/PATTERN.BIN" OR NOT EXISTS "${SAROO_CD_DATA}/track.raw")
	message(FATAL_ERROR "SAROO_CD_DATA is not a folder holding PATTERN.BIN and track.raw: sdk/tests/saroo_cd.py writes them")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# No control disc: the controls are on the disc itself (track 1 refused on the disc's own data, track 2 played; the
# file read before the switch; the block read held before cd_block_on()).
saturn_add_disc(saroo_cd
	SOURCES main.c
	FILES "${SAROO_CD_DATA}/PATTERN.BIN"
	AUDIO_TRACKS "${SAROO_CD_DATA}/track.raw"
	IP_TITLE "SATURN-FULLSET SAROO CD"
)
saturn_add_sound_driver(saroo_cd)
