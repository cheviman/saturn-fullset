# Name:         CMakeLists.txt
# Description:  gamemath's layouts, axis turn, cofactor inverse, look-at, stack start, 64-bit root and ratio test
#               (#585): main.c runs the cases of cases.h, which fix16_mat43_affine.py writes with their results under
#               the header's rule and under each control's into TEST_CASES_DIR, through gamemath's functions, and
#               prints over the master's SCI how many cases each set misses; fix16_mat43_affine.py builds this project
#               from a reference build of the sdk and runs the disc on the native emulator with --sci-out.
# Version:      0.1.0
# Created:      09-12-2026
# Modified:     09-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_mat43_affine LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT TEST_CASES_DIR OR NOT EXISTS "${TEST_CASES_DIR}/cases.h")
	message(FATAL_ERROR "TEST_CASES_DIR is not set or has no cases.h: fix16_mat43_affine.py writes it")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_mat43_affine
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 MAT43 AFFINE"
)
target_include_directories(fix16_mat43_affine PRIVATE "${TEST_CASES_DIR}")
