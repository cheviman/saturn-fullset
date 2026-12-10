# Name:         CMakeLists.txt
# Description:  A data read with no Auth Device, asked of the console's own CD block (#651): a disc that turns the block
#               off and on (through SAROO's switch on a console), makes the boot ROM 1.003's read, then Auth Device and
#               the same read, and shows what each left in partition 0. sdk/tests/cd_auth.py configures it, runs it
#               and prints the record.
# Version:      0.1.0
# Created:      10-12-2026
# Modified:     10-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cd_auth -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cd_auth LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# No control disc: the controls are on the disc itself (OREG31's echo and INTBACK's fixed bits, ST-169-R1, and the
# read after Auth Device, which must give the disc's first 16 sectors), and the disc judges nothing else.
saturn_add_disc(cd_auth
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CD AUTH"
)
