# Name:         CMakeLists.txt
# Description:  The INTBACK's batches raw (#752): SR and OREGs of every batch, both ports 255-byte and 15-byte.
#               Refreshed every pass, for a console run through SAROO; its SCI lines let the native run it once.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/smpc_intback_raw -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(smpc_intback_raw LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smpc_intback_raw SOURCES main.c IP_TITLE "SATURN-FULLSET INTBACK RAW")
target_compile_options(smpc_intback_raw PRIVATE -Werror)
