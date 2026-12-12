# Name:         CMakeLists.txt
# Description:  The bound gamemath's exact unit vectors meet (#628): main.c runs fix16_vec3_normalized and
#               fix16_vec2_normalized (and their in-place forms), a control and a variant rounded exactly to the
#               nearest step over a sweep across fix16's range, writes them to VDP2 VRAM and times the library
#               against the variant; fix16_vec_unit_bound.py builds this project from a reference build of the sdk,
#               runs the disc on the native emulator with --dump and --sci-out and checks each unit vector against
#               the exact one and the headers' stated bound.
# Version:      0.1.0
# Created:      10-12-2026
# Modified:     10-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_vec_unit_bound LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_vec_unit_bound
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 VEC BOUND"
)
# fix16_vec-internal.h, gamemath's private header, which isn't installed: the control and the variant share its
# scale, reciprocal and components with the library.
target_include_directories(fix16_vec_unit_bound PRIVATE "${SATURN_SDK}/janus/libjanus/gamemath/fix16")
