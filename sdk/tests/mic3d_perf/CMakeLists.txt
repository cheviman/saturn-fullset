# Name:         CMakeLists.txt
# Description:  libmic3d's init and a program's cpu_perf interval (#415): a disc that measures two intervals, one with
#               mic3d_init() in its middle, with libmic3d built with MIC3D_PERF=1 (its own counters, the only build
#               in which it starts the FRT's counting), and its control, the same program compiled with
#               MIC3D_PERF_CONTROL so it calls cpu_perf_init() after mic3d_init() (what libmic3d did before #415),
#               which must show the wraps lost. sdk/tests/mic3d_perf.py configures it, builds both and runs them.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/mic3d_perf -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(mic3d_perf LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# libmic3d with its own counters: without MIC3D_PERF its __perf_init is empty (libmic3d/perf.h).
target_compile_definitions(janus_mic3d PRIVATE MIC3D_PERF=1)

saturn_add_disc(mic3d_perf
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D PERF"
)

saturn_add_disc(mic3d_perf_control
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D PERF CONTROL"
)
target_compile_definitions(mic3d_perf_control PRIVATE MIC3D_PERF_CONTROL)
