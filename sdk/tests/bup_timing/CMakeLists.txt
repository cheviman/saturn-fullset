# Name:         CMakeLists.txt
# Description:  The backup RAM timing disc (cheviman/saturn-chevoz#188): an SH-2's byte read and write of the internal
#               backup RAM, the writes only inside a file of the disc's own and of the value already there.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/bup_timing -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(bup_timing LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(bup_timing
	SOURCES main.c loops.sx
	IP_TITLE "SATURN-FULLSET BUP TIMING"
)
