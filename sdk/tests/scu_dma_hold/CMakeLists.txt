# Name:         CMakeLists.txt
# Description:  What the SCU DMA's indirect hold stops, what it made first, and when the illegal interrupt rises
#               (cheviman/saturn-chevoz#216).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/scu_dma_hold -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(scu_dma_hold LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(scu_dma_hold SOURCES main.c IP_TITLE "SATURN-FULLSET SCU HOLD")
target_compile_options(scu_dma_hold PRIVATE -Werror)
