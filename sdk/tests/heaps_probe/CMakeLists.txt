# Name:         CMakeLists.txt
# Description:  heaps_probe's project (cheviman/saturn-chevoz#263): the disc the native emulator's heap reader is
#               checked on, and its control. Each needs a RAM cartridge in the slot.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/heaps_probe -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(heaps_probe LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(heaps_probe
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET HEAPS"
)
# The control: the scene frees the block the other one leaks.
saturn_add_disc(heaps_probe_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET HEAPS C"
)
target_compile_definitions(heaps_probe_control PRIVATE HEAPS_PROBE_CONTROL)
