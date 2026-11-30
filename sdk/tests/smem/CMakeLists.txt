# Name:         CMakeLists.txt
# Description:  The SMEM test's project (#151): one disc that reads the SMPC's SMEM through INTBACK, writes
#               its own bytes with SETSMEM and reads them back. sdk/tests/smem_intback.py configures it and
#               runs it with and without the emulator's --smem and --smem-file.
# Version:      0.1.1
# Created:      22-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/smem -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(smem_intback LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smem_intback
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SMEM"
)
