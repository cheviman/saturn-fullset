# Name:         CMakeLists.txt
# Description:  The sound driver's copy (#1136): ring_test.c runs sdk/sound/ring.h on the 68000 and the disc says
#               what it counted. The disc also builds the sound driver, whose loops sdk/tests/sound_copy.py reads.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sound_copy LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_m68k_program(ring_test
	SOURCES vectors.sx ring_test.c
	INCLUDE_DIRECTORIES "${SATURN_SDK}/sound"
	COMPILE_OPTIONS -Werror
)

saturn_add_disc(sound_copy
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SOUND COPY"
)
saturn_embed_m68k_program(sound_copy ring_test)
saturn_add_sound_driver(sound_copy)
target_compile_options(sound_copy PRIVATE -Werror)
