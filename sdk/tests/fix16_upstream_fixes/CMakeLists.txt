# Name:         CMakeLists.txt
# Description:  The four gamemath fixes Janus took from libyaul (#496): main.c calls fix16_overflow_add/_sub,
#               fix16_lerp8, fix16_high_mul and fix16_atan2 on their cases and prints what they gave over the
#               master's SCI; fix16_upstream_fixes.py builds this project from a reference build of the sdk, runs the
#               disc on the native emulator with --sci-out and checks each against the exact value.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_upstream_fixes LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_upstream_fixes
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 FIXES"
)
