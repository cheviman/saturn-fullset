# Name:         CMakeLists.txt
# Description:  gamemath's fast unit vector test (#588): main.c runs fix16_vec3_normalized_table_newton2,
#               fix16_vec2_normalized_table_newton2, the exact functions and two controls over the edges of every
#               table entry and a sweep across fix16's range, writes them to VDP2 VRAM and times exact against option;
#               fix16_vec_newton.py builds this project from a reference build of the sdk, runs the disc on the native
#               emulator with --dump and --sci-out and checks each unit vector against the exact one.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_vec_newton LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_vec_newton
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 VEC NEWTON"
)
# fix16_vec-internal.h, gamemath's private header, which isn't installed: the controls run its reciprocal with one
# Newton step fewer or another table.
target_include_directories(fix16_vec_newton PRIVATE "${SATURN_SDK}/janus/libjanus/gamemath/fix16")
