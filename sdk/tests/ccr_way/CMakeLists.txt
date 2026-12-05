# Name:         CMakeLists.txt
# Description:  The CCR way select test project (#422): a disc that measures which way a read of the cache address
#               array sees after a write of CCR's W1-W0. sdk/tests/ccr_way.py configures it, runs it and checks the
#               record.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/ccr_way -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(ccr_way LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(ccr_way
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CCR WAY"
)
