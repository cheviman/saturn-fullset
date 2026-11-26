# Name:         CMakeLists.txt
# Description:  The SCSP envelope's project (#202): an SH-2 program that plays every AR, D1R, D2R and RR value on
#               slot 0, counts the SCSP's samples and records the monitor word's low bits, for a console's screen, its
#               audio output and stdout.
# Version:      0.1.0
# Created:      26-11-2026
# Modified:     26-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/scsp_envelope -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF

cmake_minimum_required(VERSION 3.21)
project(scsp_envelope LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(scsp_envelope
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP ENVELOPE"
)

# The same program with every window 4 ticks: the native emulator reaches its result pages in about a minute, to see
# them laid out (main.c, SCSP_ENVELOPE_QUICK). Not for the console: it measures nothing.
saturn_add_disc(scsp_envelope_quick
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP ENVELOPE Q"
)
target_compile_definitions(scsp_envelope_quick PRIVATE SCSP_ENVELOPE_QUICK)
