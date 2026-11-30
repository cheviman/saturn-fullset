# Name:         CMakeLists.txt
# Description:  The bus timing disc (#117): an SH-2's access to each area timed by the FRT counters (#114), on the
#               master alone and with the slave at once, shown on the screen for a console and left in VDP2 VRAM for
#               sdk/tests/bus_timing.py, which runs it on the native emulator.
# Version:      0.1.1
# Created:      27-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/bus_timing -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(bus_timing LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(bus_timing
	SOURCES main.c loops.sx
	IP_TITLE "SATURN-FULLSET BUS TIMING"
)
