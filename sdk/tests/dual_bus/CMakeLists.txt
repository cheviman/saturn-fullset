# Name:         CMakeLists.txt
# Description:  The dual bus disc (cheviman/saturn-chevoz#307, #127): both SH-2 on the C-bus, timed for a console;
#               sdk/tests/dual_bus.py builds it and runs it on the native emulator.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as bus_timing is, with its kernels.
#   cmake -S sdk/tests/dual_bus -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(dual_bus LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(dual_bus
	SOURCES main.c kernels.sx ../bus_timing/loops.sx
	IP_TITLE "SATURN-FULLSET DUAL BUS"
)
