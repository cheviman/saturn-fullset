# Name:         CMakeLists.txt
# Description:  libsgl's math test (#18): main.c makes the calls of spec/sgl/math.md's records and prints what each
#               shows over the master's SCI; sgl_math.py builds this project from a reference build of the sdk,
#               runs the disc on the native emulator with --sci-out and compares the lines with the records.
# Version:      0.2.0
# Created:      28-11-2026
# Modified:     31-12-2026 (0.2.0: records.h's folder, TEST_RECORDS_DIR, #1254)
#               28-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_math LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

if(NOT TEST_RECORDS_DIR OR NOT EXISTS "${TEST_RECORDS_DIR}/records.h")
	message(FATAL_ERROR "TEST_RECORDS_DIR is not set or has no records.h: sgl_math.py writes it")
endif()

saturn_add_disc(sgl_math
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL MATH"
)
target_include_directories(sgl_math PRIVATE "${TEST_RECORDS_DIR}")
