# Name:         CMakeLists.txt
# Description:  SETTIME then INTBACK (#749): the disc sets the RTC with Janus's SETTIME and reads it back field by
#               field, then with the parameters as before #749 (the control), and puts the console's clock back.
#               tests/smpc_settime.py builds it and reads its --sci-out on the native; the same disc runs on the
#               console through SAROO.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/smpc_settime -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(smpc_settime LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smpc_settime SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC SETTIME")
target_compile_options(smpc_settime PRIVATE -Werror)
