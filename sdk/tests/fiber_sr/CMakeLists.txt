# Name:         CMakeLists.txt
# Description:  The SR a fiber starts with (#767): main.c makes a fiber from a 0xFF-filled fiber_t on its stack and
#               one from a zero-filled fiber_t while it holds its mask at the FRT's priority, runs each while the
#               FRT's compare match interrupt ticks, and prints the SR each entry read first and the ticks it saw
#               over the master's SCI. fiber_sr.py builds this project from a reference build of the sdk, runs the
#               disc on the native emulator and checks them.
# Version:      0.1.0
# Created:      14-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fiber_sr LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fiber_sr
	SOURCES main.c
	LIBRARIES fiber
	IP_TITLE "SATURN-FULLSET FIBER SR"
)
target_compile_options(fiber_sr PRIVATE -Werror)
