# Name:         CMakeLists.txt
# Description:  The cartridge read probe's project (#29): one disc for a console with a RAM cartridge in the slot (a
#               SAROO is one by default) that writes the whole cartridge and reads it back under three A-bus settings
#               of the SCU, CS0's external wait off and on, and counts the reads that came back wrong.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cart_reads -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cart_reads LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# A console disc: a crash's screen is all there is to read, so it gives functions and lines (#29).
saturn_add_disc(cart_reads
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CART READS"
	CRASH_SYMBOLS ON
)
