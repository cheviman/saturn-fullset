# Name:         CMakeLists.txt
# Description:  gamemath's fix16_sqrt test (#301): main.c takes the root of named values and of a sweep over every
#               non-negative fix16, times a pass of them with the FRT, and prints both over the master's SCI;
#               fix16_sqrt.py builds this project from a reference build of the sdk, runs the disc on the native
#               emulator with --sci-out and checks each root against the exact integer root.
# Version:      0.1.0
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_sqrt LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_sqrt
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIX16 SQRT"
)
