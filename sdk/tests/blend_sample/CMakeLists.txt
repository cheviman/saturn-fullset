# Name:         CMakeLists.txt
# Description:  The software blending sample's test project (#79): sdk/samples/blend's disc, or with
#               BLEND_CONTROL_EXAMPLE_CLAMP the control, the sample with the example's own clamp.
#               sdk/tests/blend_sample.py configures it and checks its frames.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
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
