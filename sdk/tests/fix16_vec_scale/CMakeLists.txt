# Name:         CMakeLists.txt
# Description:  gamemath's vector scale without libgcc's shifts by a count (#627): main.c runs the library's unit
#               vectors and lengths and a copy of them with the scale as it was before #627 over a sweep across
#               fix16's range, writes both to VDP2 VRAM and times before against after; fix16_vec_scale.py builds
#               this project from a reference build of the sdk, runs the disc on the native emulator with --dump
#               and --sci-out, checks that both give the same words and reads the cost.
# Version:      0.1.0
# Created:      10-12-2026
# Modified:     10-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_vec_scale LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_vec_scale
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 VEC SCALE"
)
# fix16_vec-internal.h, gamemath's private header, which isn't installed: the copy of the scale before #627 shares
# its reciprocals and components with the library.
target_include_directories(fix16_vec_scale PRIVATE "${SATURN_SDK}/janus/libjanus/gamemath/fix16")
