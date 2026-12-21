# Name:         CMakeLists.txt
# Description:  The Action Replay flash ID test's project (cheviman/saturn-chevoz#295): one disc that reads the
#               cartridge flash's vendor and device words through libjanus's getters, a control read, the ID register
#               and the Comms Link's STATUS. sdk/tests/flash_ids.py configures it and runs it with the native's
#               --cart ar and with the slot empty.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/flash_ids -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(flash_ids LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(flash_ids
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FLASH IDS"
)
