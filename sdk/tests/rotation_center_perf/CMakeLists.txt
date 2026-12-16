# Name:         CMakeLists.txt
# Description:  The two centers a rotation table's translation counts from (#825): a disc that times Janus's
#               vdp2_scrn_rotation_matrix_set and vdp2_scrn_rotation_matrix_center_set, interleaved and
#               counterbalanced, with two controls and libsgl's slScrMatSet for scale.
#               sdk/tests/rotation_center_perf.py configures it, builds it and runs it.
# Version:      0.1.0
# Created:      15-12-2026
# Modified:     15-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/rotation_center_perf -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(rotation_center_perf LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(rotation_center_perf
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET ROT CENTER PERF"
)
