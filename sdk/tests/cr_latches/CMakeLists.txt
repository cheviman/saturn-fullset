# Name:         CMakeLists.txt
# Description:  The CD block's CR1-CR4 latches and address decode test project (#234): a disc that hands the A-bus
#               back to the console's own CD block through SAROO's switch and shows #234's three rows on the screen.
#               sdk/tests/cr_latches.py configures it, runs it and prints the record.
# Version:      0.1.1
# Created:      29-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cr_latches -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cr_latches LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# No control disc: the disc judges nothing. Its control is the emulator before 27f6f86 (#232), one set of latches,
# where rows 1 and 2 must come out the other way (cr_latches.py --emulator).
saturn_add_disc(cr_latches
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CR LATCHES"
)
