# Name:         CMakeLists.txt
# Description:  gamemath's 4x4 matrix and 4-vector test (#96): main.c runs the cases of cases.h, which fix16_mat44.py writes
#               with their exact results into TEST_CASES_DIR, and prints what it compared over the master's SCI
# Version:      0.1.0
# Created:      24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_mat44 LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT TEST_CASES_DIR OR NOT EXISTS "${TEST_CASES_DIR}/cases.h")
	message(FATAL_ERROR "TEST_CASES_DIR is not set or has no cases.h: fix16_mat44.py writes it")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_mat44
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 MAT44"
)
target_include_directories(fix16_mat44 PRIVATE "${TEST_CASES_DIR}")
