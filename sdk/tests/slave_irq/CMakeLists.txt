# Name:         CMakeLists.txt
# Description:  The slave SH-2's interrupts disc (cheviman/saturn-chevoz#191): the slave runs with its mask low and a
#               handler on every vector 40H-7FH, and the screen shows how many times each was taken in 8 frames and on
#               which lines.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/slave_irq -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(slave_irq LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(slave_irq
	SOURCES main.c stubs.sx
	IP_TITLE "SATURN-FULLSET SLAVE IRQ"
)
