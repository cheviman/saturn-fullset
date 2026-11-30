# Name:         CMakeLists.txt
# Description:  gamemath's fix16 cross product test (#338): main.c takes fix16_vec3_cross, and libyaul's code as
#               the control, of pairs of vectors from whole steps to half-step ties, the edges of fix16 and past
#               them, prints both over the master's SCI with the FRT ticks of each; fix16_vec3_cross.py builds this
#               project from a reference build of the sdk, runs the disc on the native emulator with --sci-out and
#               checks the results against exact integer math.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_vec3_cross LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_vec3_cross
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 VEC3 CROSS"
)
