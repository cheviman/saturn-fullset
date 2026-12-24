# Name:         CMakeLists.txt
# Description:  The frame a press is seen in by a loop whose frames differ in length (#998). sdk/tests/pad_frame.py
#               builds it and runs it.
# Version:      0.1.0
# Created:      23-12-2026
# Modified:     23-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(pad_frame LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(pad_frame SOURCES main.c IP_TITLE "SATURN-FULLSET PAD FRAME")
target_compile_options(pad_frame PRIVATE -Werror)
