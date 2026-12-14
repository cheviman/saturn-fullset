# Name:         CMakeLists.txt
# Description:  gamemath's rgb888_hsv_conv (#734): main.c converts every grey, a lattice of colors and a known
#               sequence of colors and prints each hsv_t over the master's SCI; color_hsv.py builds this project from
#               a reference build of the sdk, runs the disc on the native emulator and checks each against Python's
#               colorsys.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(color_hsv LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(color_hsv
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET COLOR HSV"
)
