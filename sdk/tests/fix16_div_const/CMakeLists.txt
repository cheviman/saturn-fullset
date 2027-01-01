# Name:         CMakeLists.txt
# Description:  gamemath's fix16_div_const test (#1269): the disc calls its C and C++ functions of each divisor beside
#               fix16_div and prints over the master's SCI; fix16_div_const.py builds this project from a reference
#               build of the sdk, runs it on the native emulator, and with the same folder's other files reads the
#               object code, tries the divisors that don't build and runs every dividend on the PC.
# Version:      0.1.0
# Created:      01-01-2027
# Modified:     01-01-2027
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_div_const LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_div_const
	SOURCES main.c shapes.c shapes_cxx.cxx
	IP_TITLE "SATURN-FULLSET FIX16 DIV CONST"
)
