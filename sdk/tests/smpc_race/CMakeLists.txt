# Name:         CMakeLists.txt
# Description:  The SMPC command race's discs (#556): main.c as Janus sends a program's commands (smpc_race) and as it
#               sent them before #556 (smpc_race_control). tests/smpc_race.py builds them and reads each run's
#               --events and --sci-out.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/smpc_race -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(smpc_race LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smpc_race SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race PRIVATE -Werror)

saturn_add_disc(smpc_race_control SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race_control PRIVATE -Werror)
target_compile_definitions(smpc_race_control PRIVATE SMPC_RACE_CONTROL)
