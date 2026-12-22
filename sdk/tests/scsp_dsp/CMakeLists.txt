# Name:         CMakeLists.txt
# Description:  The test of the SCSP's DSP stopped by scsp_init() (#973): a disc that calls it, fills sound RAM with a
#               pattern and compares it whole 300 fields later, and its control, the same program with the DSP left
#               running as scsp_init() left it before. sdk/tests/scsp_dsp.py configures it, runs both and checks them.
# Version:      0.1.0
# Created:      22-12-2026
# Modified:     22-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/scsp_dsp -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(scsp_dsp LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(scsp_dsp
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP DSP"
)

# The control: the BIOS's DSP program left running, so 0x30000 to 0x3FFFF of sound RAM must come out changed.
saturn_add_disc(scsp_dsp_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP DSP CONTROL"
)
target_compile_definitions(scsp_dsp_control PRIVATE SCSP_DSP_CONTROL=1)
