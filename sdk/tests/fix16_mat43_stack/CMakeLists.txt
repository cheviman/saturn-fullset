# Name:         CMakeLists.txt
# Description:  gamemath's matrix stack and in-place transforms test (#569): main.c runs the cases of cases.h, which
#               fix16_mat43_stack.py writes with their exact results into TEST_CASES_DIR, through gamemath's functions
#               and a control rounded to the nearest, and prints what it compared over the master's SCI;
#               fix16_mat43_stack.py builds this project from a reference build of the sdk and runs the disc on the
#               native emulator with --sci-out.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_mat43_stack LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT TEST_CASES_DIR OR NOT EXISTS "${TEST_CASES_DIR}/cases.h")
	message(FATAL_ERROR "TEST_CASES_DIR is not set or has no cases.h: fix16_mat43_stack.py writes it")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_mat43_stack
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 MAT43 STACK"
)
target_include_directories(fix16_mat43_stack PRIVATE "${TEST_CASES_DIR}")
