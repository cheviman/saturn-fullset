# Name:         CMakeLists.txt
# Description:  The SMPC's CDOFF and CDON test project (#280): a disc that hands the A-bus back to the console's own CD
#               block through SAROO's switch, turns it off and on, and shows what it reads at each step.
#               sdk/tests/cd_onoff.py configures it, runs it and prints the record.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cd_onoff -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cd_onoff LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# No control disc: the controls are on the disc itself (OREG31's echo and INTBACK's fixed bits, ST-169-R1), and the
# disc judges nothing else.
saturn_add_disc(cd_onoff
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CD ON OFF"
)
