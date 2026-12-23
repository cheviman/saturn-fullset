# Name:         CMakeLists.txt
# Description:  What libtask's calls cost the master SH-2 (#620): the disc task_list_cost.py builds and reads (cost.c)
# Version:      0.1.0
# Created:      22-12-2026
# Modified:     22-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(task_list_cost LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(task_list_cost
	SOURCES cost.c
	LIBRARIES task
	IP_TITLE "SATURN-FULLSET TASK COST"
)
