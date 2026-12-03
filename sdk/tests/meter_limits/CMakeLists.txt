# Name:         CMakeLists.txt
# Description:  The performance meter's limits (#29): meter_limits_fields shows frames of 999 and 1005 fields, and
#               meter_limits_mic3d runs a frame with mic3d_init() in its middle, with libmic3d built with
#               MIC3D_PERF=1 (the only build in which it starts the FRT's counting, #415), whose figures must be those
#               of a frame without it; its control calls cpu_perf_init() after mic3d_init(), what libmic3d did.
#               sdk/tests/meter_limits.py configures it, builds the discs and runs them.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/meter_limits -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(meter_limits LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# libmic3d with its own counters: without MIC3D_PERF its __perf_init is empty (libmic3d/perf.h).
target_compile_definitions(janus_mic3d PRIVATE MIC3D_PERF=1)

saturn_add_disc(meter_limits_fields
	SOURCES fields.c
	LIBRARIES meter layer2d
	IP_TITLE "SATURN-FULLSET METER FIELDS"
)

saturn_add_disc(meter_limits_mic3d
	SOURCES mic3d.c
	LIBRARIES meter layer2d mic3d
	IP_TITLE "SATURN-FULLSET METER MIC3D"
)

saturn_add_disc(meter_limits_mic3d_control
	SOURCES mic3d.c
	LIBRARIES meter layer2d mic3d
	IP_TITLE "SATURN-FULLSET METER MIC3D CONTROL"
)
target_compile_definitions(meter_limits_mic3d_control PRIVATE METER_LIMITS_CONTROL)
