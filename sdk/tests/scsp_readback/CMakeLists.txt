# Name:         CMakeLists.txt
# Description:  The SCSP readback disc (#291): the common control registers $400-$42F written with known patterns
#               and read back from the master SH-2 and from the 68000 (m68k.c, built by saturn_add_m68k_program and
#               embedded in the disc), shown on the screen for a console.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as tests/m68k is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/scsp_readback -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   cmake --build <build> --target scsp_readback_disc

cmake_minimum_required(VERSION 3.21)
project(scsp_readback LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_m68k_program(rb68k
	SOURCES vectors.sx m68k.c
)

saturn_add_disc(scsp_readback
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP READBACK"
)
saturn_embed_m68k_program(scsp_readback rb68k)
