# Name:         CMakeLists.txt
# Description:  plane_scroll_set's jumps (#861): one disc, which plane_jump.py builds, runs and reads.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(plane_jump LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(plane_jump SOURCES main.c LIBRARIES layer2d IP_TITLE "SATURN-FULLSET PLANE JUMP")
