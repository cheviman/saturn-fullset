# Name:         CMakeLists.txt
# Description:  VCNT line by line, TVSTAT and H-Blank-IN against HCNT, and V-Blank-IN to an SCU list
#               (cheviman/saturn-chevoz#170, #302, #301).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/line_timing -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(line_timing LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(line_timing SOURCES main.c IP_TITLE "SATURN-FULLSET LINE TIMING")
target_compile_options(line_timing PRIVATE -Werror)
