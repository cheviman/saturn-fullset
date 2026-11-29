# Name:         CMakeLists.txt
# Description:  gamemath's fix16 vec3 test (#136): main.c normalizes and measures vectors of every length fix16 holds
#               and prints the results over the master's SCI; fix16_vec3.py builds this project from a reference
#               build of the sdk, runs the disc on the native emulator with --sci-out and checks the results
#               against floating point.
# Version:      0.1.0
# Created:      28-11-2026
# Modified:     28-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_vec3 LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_vec3
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 VEC3"
)
