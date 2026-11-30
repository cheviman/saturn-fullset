# Name:         CMakeLists.txt
# Description:  The FRT counters' test project (#114): one disc that runs calibrated loops on the master and the slave
#               between Janus's cpu_perf counters and leaves the ticks in VDP2 VRAM. sdk/tests/frt_perf.py configures
#               it, runs it and checks the ticks against the SH7604 manual's cycles.
# Version:      0.1.1
# Created:      23-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/frt_perf -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(frt_perf LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(frt_perf
	SOURCES main.c loops.sx
	IP_TITLE "SATURN-FULLSET FRT PERF"
)
