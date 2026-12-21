# Name:         CMakeLists.txt
# Description:  The software blending sample's test project (#79): sdk/samples/blend's disc, or with
#               BLEND_CONTROL_EXAMPLE_CLAMP the control, the sample with the example's own clamp.
#               BLEND_CHANGE_WAIT_FIELDS sets the fields the sample waits after a frame buffer change, for the
#               console run without that wait. sdk/tests/blend_sample.py configures it and checks its frames.
# Version:      0.1.1
# Created:      03-12-2026
# Modified:     21-12-2026 (0.1.1: BLEND_CHANGE_WAIT_FIELDS, #79), 03-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/blend_sample -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(blend_sample LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

option(BLEND_CONTROL_EXAMPLE_CLAMP "The test's control: the flare clamped as libyaul-examples' example does" OFF)

saturn_add_disc(blend
	SOURCES ../../samples/blend/main.c
	IP_TITLE "SATURN-FULLSET BLEND"
)
if(BLEND_CONTROL_EXAMPLE_CLAMP)
	target_compile_definitions(blend PRIVATE BLEND_CONTROL_EXAMPLE_CLAMP)
endif()
# The console's run without the extra field wait (#79): CHANGE_WAIT_FIELDS given, 0 for none.
set(BLEND_CHANGE_WAIT_FIELDS "" CACHE STRING "The fields the sample waits after a frame buffer change (empty: the sample's own)")
if(NOT BLEND_CHANGE_WAIT_FIELDS STREQUAL "")
	target_compile_definitions(blend PRIVATE CHANGE_WAIT_FIELDS=${BLEND_CHANGE_WAIT_FIELDS})
endif()
