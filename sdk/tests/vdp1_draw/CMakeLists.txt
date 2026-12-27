# Name:         CMakeLists.txt
# Description:  VDP1 lines past 2047 dots, slanted lines, ENDR and a list with no end
#               (cheviman/saturn-chevoz#168, #175, #234, #227).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/vdp1_draw -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(vdp1_draw LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(vdp1_draw SOURCES main.c IP_TITLE "SATURN-FULLSET VDP1 DRAW")
target_compile_options(vdp1_draw PRIVATE -Werror)
