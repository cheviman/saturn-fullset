# Name:         CMakeLists.txt
# Description:  The 68000 timing disc (cheviman/saturn-chevoz#219).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/m68k_timing -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(m68k_timing LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_m68k_program(m68k_timing_probe
	SOURCES vectors.sx probe.c kernels.sx
	INCLUDE_DIRECTORIES "${SATURN_SDK}/sound"
)
saturn_add_disc(m68k_timing
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET 68K TIMING"
)
saturn_embed_m68k_program(m68k_timing m68k_timing_probe)
