# Name:         CMakeLists.txt
# Description:  The disc that shows where Janus writes the V blank's erase (TVMR's VBE, #977). Built with the SDK's
#               tests, for a console, or as a project of its own, which sdk/tests/vdp1_vbe.py configures against the
#               SDK tree it is given: the control is a tree before #977.
# Version:      0.1.0
# Created:      22-12-2026
# Modified:     22-12-2026
# Author:       Sebastian Toyos

# As a project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/vdp1_vbe -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
	project(vdp1_vbe LANGUAGES C CXX ASM)

	if(NOT SATURN_SDK)
		message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
	endif()
	add_subdirectory("${SATURN_SDK}" sdk)
endif()

saturn_add_disc(vdp1_vbe
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 VBE"
)
