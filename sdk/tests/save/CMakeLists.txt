# Name:         CMakeLists.txt
# Description:  The save test's project (#35): one disc that lists, writes, verifies, reads and deletes files in
#               the internal backup memory and a backup cartridge through Janus's save API. sdk/tests/save.py
#               configures it and runs it twice on the emulator, the second time from the first run's images.
# Version:      0.1.1
# Created:      29-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/save -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(save_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(save_test
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SAVE"
)
