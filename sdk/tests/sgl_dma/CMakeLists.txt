# Name:         CMakeLists.txt
# Description:  slDMACopy's and DMA_ScuMemCopy's cache test (#938): one disc on libsgl, whose lines
#               sdk/tests/sgl_dma.py reads over the SCI. SGL_DMA_CONTROL builds it as one of main.c's controls:
#               NOPURGE, ROUNDED or SCUPURGE.
# Version:      0.2.0
# Created:      22-12-2026
# Modified:     25-12-2026 (0.2.0: three controls, #981 and #1042)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/sgl_dma -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sgl_dma LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(SGL_DMA_CONTROL "" CACHE STRING "the control: NOPURGE, ROUNDED or SCUPURGE (main.c), or none")

saturn_add_disc(sgl_dma
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL DMA"
)
target_compile_options(sgl_dma PRIVATE -Werror)
if(SGL_DMA_CONTROL)
	target_compile_definitions(sgl_dma PRIVATE SGL_DMA_CONTROL_${SGL_DMA_CONTROL})
endif()
