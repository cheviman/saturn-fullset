# Name:         CMakeLists.txt
# Description:  gamemath's fix16 cross magnitude test (#303): main.c takes fix16_vec3_cross_mag of pairs of vectors
#               under, around and past where its result fits fix16 and prints the results over the master's SCI;
#               fix16_cross.py builds this project from a reference build of the sdk, runs the disc on the native
#               emulator with --sci-out and checks the results against exact integer math.
# Version:      0.1.0
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_cross LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_cross
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 CROSS"
)
