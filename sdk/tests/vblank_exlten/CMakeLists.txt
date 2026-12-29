# Name:         CMakeLists.txt
# Description:  The test of #1199: the waits and a blocking read with the display off and a Stunner's latch on, and a
#               shot not yet taken across them. sdk/tests/vblank_exlten.py configures it and reads its disc's debug port.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# Part of the SDK's build, and a project outside sdk/ for the script, as vblank_late is.
#   cmake -S sdk/tests/vblank_exlten -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
	cmake_minimum_required(VERSION 3.21)
	project(vblank_exlten LANGUAGES C CXX ASM)

	if(NOT SATURN_SDK)
		message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
	endif()
	add_subdirectory("${SATURN_SDK}" sdk)
endif()

saturn_add_disc(vblank_exlten
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VBLANK EXLTEN"
)
