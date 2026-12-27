# Name:         CMakeLists.txt
# Description:  The SCU DSP probe disc: how long its commands and its DMA take (cheviman/saturn-chevoz#224), what its
#               DMA moves at each address add (#214, #239), its DMA against a level's (#255, #277) and PPAF's PC (#225).
#               0.2.0 (cheviman/saturn-chevoz#277): page 6, DSTA with two users at once.
# Version:      0.2.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/scu_dsp_timing -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(scu_dsp_timing LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(scu_dsp_timing
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU DSP TIMING"
)
