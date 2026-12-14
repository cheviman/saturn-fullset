# Name:         CMakeLists.txt
# Description:  The pad dump disc (#747): every field, the port status, ID and data bytes the SMPC gives for each
#               port, and the last bytes of every ID seen, for a console run through SAROO with a 3D pad switched
#               between its two modes (a standard pad on the other port is the control: its ID is ST-169-R1's).
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/smpc_pad_dump -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(smpc_pad_dump LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smpc_pad_dump SOURCES main.c IP_TITLE "SATURN-FULLSET PAD DUMP")
target_compile_options(smpc_pad_dump PRIVATE -Werror)
