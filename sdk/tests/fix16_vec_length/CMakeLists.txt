# Name:         CMakeLists.txt
# Description:  gamemath's vector lengths (#1270): main.c runs the library's and a copy of them as before #1270 over
#               vectors of each range of length, writes both to VDP2 VRAM and times before against after;
#               fix16_vec_length.py builds this project from a reference build of the sdk, runs the disc on the native
#               emulator with --dump and --sci-out and checks both against the integer root.
# Version:      0.1.0
# Created:      01-01-2027
# Modified:     01-01-2027
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_vec_length LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_vec_length
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 VEC LENGTH"
)
# gamemath's private headers, which aren't installed: before.h takes the scale and the scaled vector's root from them.
target_include_directories(fix16_vec_length PRIVATE "${SATURN_SDK}/janus/libjanus/gamemath/fix16")
