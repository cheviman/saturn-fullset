# Name:         CMakeLists.txt
# Description:  gamemath's 5-bit to 8-bit colour widening test (#44): main.c runs RGB1555_RGB888 and
#               rgb1555_rgb888_conv over every 5-bit value of each channel and prints the results over the master's
#               SCI; rgb1555_rgb888.py builds this project from a reference build of the sdk, runs the disc on the
#               native emulator with --sci-out and checks each channel against x << 3 | x >> 2.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(rgb1555_rgb888 LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(rgb1555_rgb888
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET RGB1555 RGB888"
)
