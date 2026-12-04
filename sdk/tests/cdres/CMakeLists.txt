# Name:         CMakeLists.txt
# Description:  The CDRES test's project (#420): one disc that reads the SMPC's INTBACK status as the first thing
#               its program does, then again after CDOFF and after CDON, and shows OREG10, OREG11 and CDRES on the
#               screen. sdk/tests/cdres.py configures it, runs it and prints the record.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cdres -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cdres LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cdres
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CDRES"
)
