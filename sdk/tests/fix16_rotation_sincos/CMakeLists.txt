# Name:         CMakeLists.txt
# Description:  gamemath's entries that take the sine and cosine from the caller (#590): main.c runs each entry over
#               its cases and each angle function over the 65536 angles, each with its control, hashes the results by
#               blocks and prints them over the master's SCI; fix16_rotation_sincos.py builds this project from a
#               reference build of the sdk, runs the disc on the native emulator with --sci-out and compares each
#               hash with the one the headers' arithmetic gives.
# Version:      0.1.0
# Created:      10-12-2026
# Modified:     10-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_rotation_sincos LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_rotation_sincos
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 ROT SINCOS"
)

# The angle functions alone, for a tree before #590 (fix16_rotation_sincos.py --angles-only): main.c's
# FIX16_ROTATION_SINCOS_ANGLES_ONLY.
option(FIX16_ROTATION_SINCOS_ANGLES_ONLY "Build the angle functions' sweep and cost alone" OFF)
if(FIX16_ROTATION_SINCOS_ANGLES_ONLY)
	target_compile_definitions(fix16_rotation_sincos PRIVATE FIX16_ROTATION_SINCOS_ANGLES_ONLY=1)
endif()
