# Name:         CMakeLists.txt
# Description:  What libsgl's list costs the master SH-2 (#579): the disc sgl_list_cost.py builds and reads (cost.c)
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_list_cost LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(sgl_list_cost
	SOURCES cost.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL LIST COST"
)
# list_internal.h's _sgl_list_close, _sgl_list_send and _sgl_list_upload: slSynch's parts, timed alone.
target_include_directories(sgl_list_cost PRIVATE "${SATURN_SDK}/janus/libsgl")
