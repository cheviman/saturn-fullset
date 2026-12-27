# Name:         CMakeLists.txt
# Description:  The copy timing disc (cheviman/saturn-chevoz#218): a copy from a source in the cache and from one
#               not in it, and VDP1 VRAM read right after a write, shown on one screen for a console.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/copy_timing -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(copy_timing LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# control_copy is the memcpy control's loop (sdk/tests/compress), so the cached rows are the console's known figures.
saturn_add_disc(copy_timing
	SOURCES main.c loops.sx ../compress/control_copy.sx
	IP_TITLE "SATURN-FULLSET COPY TIMING"
)
