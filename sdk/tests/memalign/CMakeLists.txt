# Name:         CMakeLists.txt
# Description:  The memalign and aligned_alloc test's project (#334): a program that calls both with no declaration
#               of its own, built with -Werror, and its control, whose blocks miss their alignment by 4 bytes.
#               sdk/tests/memalign.py configures it, runs both discs with --sci-out and checks the lines the
#               program prints.
# Version:      0.1.1
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/memalign -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(memalign LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# -Werror on top of the SDK's -std=c11 -Wall -Wextra: an implicit declaration of either function stops the build.
saturn_add_disc(memalign
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET MEMALIGN"
)
target_compile_options(memalign PRIVATE -Werror)

# The control: the same program, its blocks CONTROL_SHIFT bytes past their alignment (main.c).
saturn_add_disc(memalign_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET MEMALIGN CONTROL"
)
target_compile_options(memalign_control PRIVATE -Werror)
target_compile_definitions(memalign_control PRIVATE MEMALIGN_CONTROL)
