# Name:         CMakeLists.txt
# Description:  The cartridge code test's project (#156): one disc that reads OREG8 through INTBACK and the
#               cartridge's ID register on the A-bus. sdk/tests/cart_intback.py configures it and runs it with
#               no cartridge and with each of the emulator's --cart backup cartridges.
# Version:      0.1.1
# Created:      23-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cartcode -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cart_intback LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cart_intback
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CARTCODE"
)
