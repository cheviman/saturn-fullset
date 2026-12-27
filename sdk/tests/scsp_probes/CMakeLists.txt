# Name:         CMakeLists.txt
# Description:  The sound probes' disc (cheviman/saturn-chevoz#113, #230, #336, #340).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/cd_level is: SATURN_SDK is the repository's sdk/ folder, and the disc's audio
# track is a file sdk/tests/scsp_probes.py writes.
#   cmake -S sdk/tests/scsp_probes -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSP_TRACK=<file>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(scsp_probes LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT SP_TRACK)
	message(FATAL_ERROR "SP_TRACK is not set: the audio track's file (scsp_probes.py writes it)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The DMA probe's kernels are the 68000 timing disc's (#219), and dma68k.c includes its probe.c.
saturn_add_m68k_program(sp_dma68k
	SOURCES vectors.sx dma68k.c ../m68k_timing/kernels.sx
	INCLUDE_DIRECTORIES "${SATURN_SDK}/sound"
)
saturn_add_m68k_program(sp_exts68k
	SOURCES vectors.sx exts68k.c
	INCLUDE_DIRECTORIES "${SATURN_SDK}/sound"
)
saturn_add_disc(scsp_probes
	SOURCES main.c
	AUDIO_TRACKS ${SP_TRACK}
	IP_TITLE "SATURN-FULLSET SCSP PROBES"
)
saturn_embed_m68k_program(scsp_probes sp_dma68k)
saturn_embed_m68k_program(scsp_probes sp_exts68k)
