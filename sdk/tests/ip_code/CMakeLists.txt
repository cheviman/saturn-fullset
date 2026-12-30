# Name:         CMakeLists.txt
# Description:  The IP_CODE test project (cheviman/saturn-bios#3): the region test's program on three discs that differ
#               only in whose code their IP.BIN carries: none said, SEGA and OWN. sdk/tests/ip_code.py builds it.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as tests/region is, with the same options.

cmake_minimum_required(VERSION 3.21)
project(ip_code LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_case IN ITEMS "default" "sega\;IP_CODE\;SEGA" "own\;IP_CODE\;OWN")
	list(POP_FRONT _case _name)
	saturn_add_disc(ip_code_${_name}
		SOURCES ../region/main.c
		IP_TITLE "SATURN-FULLSET IP CODE"
		${_case}
	)
endforeach()
