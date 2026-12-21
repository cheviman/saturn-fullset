# Name:         CMakeLists.txt
# Description:  The test of Janus's memcpy, memmove, memcmp and memchr (#926): main.c runs each one over every
#               alignment pair, short length and overlap against byte loops of its own, does the same with functions
#               that must fail, and prints the counts over the master's SCI; string_functions.py builds this project
#               from a reference build of the sdk, runs the disc on the native emulator and reads them.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(string_functions LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(string_functions
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET STRING FUNCS"
)
