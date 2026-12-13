# Name:         CMakeLists.txt
# Description:  gamemath's fix16_atan2 over the circle (#735): main.c calls it on a walk around a square, on points
#               of every size from a known sequence and on named edge cases, prints the angles over the master's
#               SCI and the FRT ticks a pass takes; fix16_atan2.py builds this project from a reference build of the
#               sdk, runs the disc on the native emulator and checks each angle against Python's math.atan2.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_atan2 LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_atan2
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 ATAN2"
)
