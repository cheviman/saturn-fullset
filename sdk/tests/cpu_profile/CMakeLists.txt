# Name:         CMakeLists.txt
# Description:  The CPU profile disc (cheviman/saturn-chevoz#229 and #292): loops whose states the SH7604 manual's
#               tables give, one a NOP longer than the other, and a loop whose fetches miss the cache by construction,
#               run forever with interrupts masked, for sdk/tests/cpu_profile.py to read with the native emulator's
#               --profile and --counts.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cpu_profile -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cpu_profile LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cpu_profile
	SOURCES main.c loops.sx
	IP_TITLE "SATURN-FULLSET CPU PROFILE"
)
