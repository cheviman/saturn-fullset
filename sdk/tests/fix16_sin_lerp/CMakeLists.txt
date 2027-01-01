# Name:         CMakeLists.txt
# Description:  gamemath's interpolated sine and cosine test (#1268): main.c runs every one of the 65536 angles
#               through fix16_sin_lerp, fix16_cos_lerp and fix16_sincos_lerp and through their controls, hashes the
#               results by blocks and prints them over the master's SCI; fix16_sin_lerp.py builds this project from a
#               reference build of the sdk, runs the disc on the native emulator with --sci-out and compares each hash
#               with the rule's values.
# Version:      0.1.0
# Created:      01-01-2027
# Modified:     01-01-2027
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_sin_lerp LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_sin_lerp
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 SIN LERP"
)
