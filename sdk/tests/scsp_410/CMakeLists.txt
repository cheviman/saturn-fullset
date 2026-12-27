# Name:         CMakeLists.txt
# Description:  The $410 disc (cheviman/saturn-chevoz#202).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/scsp_readback is: SATURN_SDK is the repository's sdk/ folder.
#   cmake -S sdk/tests/scsp_410 -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(scsp_410 LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_m68k_program(scsp_410_probe
	SOURCES vectors.sx m68k.c
)
saturn_add_disc(scsp_410
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP 410"
)
saturn_embed_m68k_program(scsp_410 scsp_410_probe)
