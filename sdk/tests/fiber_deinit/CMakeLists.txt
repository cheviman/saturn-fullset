# Name:         CMakeLists.txt
# Description:  libfiber's deinit and header (#732, #733): main.c gives fiber_fiber_init its own stack allocator,
#               runs a fiber, deinitializes it and one that never ran, and prints the block each got and the pointer
#               the free callback was handed over the master's SCI; header_only.c includes fiber.h and nothing else,
#               so the disc doesn't build if the header needs another header first. fiber_deinit.py builds this
#               project from a reference build of the sdk, runs the disc on the native emulator and checks them.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fiber_deinit LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fiber_deinit
	SOURCES main.c header_only.c
	LIBRARIES fiber
	IP_TITLE "SATURN-FULLSET FIBER DEINIT"
)
