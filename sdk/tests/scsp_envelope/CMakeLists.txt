# Name:         CMakeLists.txt
# Description:  The SCSP envelope's project (#202): an SH-2 program that plays every AR, D1R, D2R and RR value on
#               slot 0, counts the SCSP's samples and records the monitor word's low bits, for a console's screen, its
#               audio output and stdout.
# Version:      0.2.2
# Created:      26-11-2026
# Modified:     02-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/scsp_envelope -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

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

# Key rate scaling (#202): a release at RR 08H for KRS 0, 1, 2, 4, 8, E and F at each OCT, with FNS's top bit 0 and 1
# (main.c, SCSP_ENVELOPE_KRS); about 5 minutes, then a page for each KRS.
saturn_add_disc(scsp_envelope_krs
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP KRS"
)
target_compile_definitions(scsp_envelope_krs PRIVATE SCSP_ENVELOPE_KRS)

# Timer A alone (#221): every slot keyed off, timer A's requests timed by the FRT as the tests time them, 8 runs of
# 64 ticks printed on stdout; the SH-2's side of the cycles a sample with no envelope in the loop. About 4 s.
saturn_add_disc(scsp_envelope_timer
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP TIMER A"
)
target_compile_definitions(scsp_envelope_timer PRIVATE SCSP_ENVELOPE_TIMER)
