# Name:         CMakeLists.txt
# Description:  The pads' readings at one field a frame (#423): pad_rate, for a console's screen, and its control, a
#               field more each frame. sdk/tests/pad_rate.py builds and runs them.
# Version:      0.1.0
# Created:      23-12-2026
# Modified:     23-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(pad_rate LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS pad_rate pad_rate_control)
	saturn_add_disc(${_disc} SOURCES main.c IP_TITLE "SATURN-FULLSET PAD RATE")
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(pad_rate_control PRIVATE PAD_RATE_CONTROL)
