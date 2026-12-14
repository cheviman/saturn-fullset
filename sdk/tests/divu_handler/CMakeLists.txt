# Name:         CMakeLists.txt
# Description:  Who may divide with the DIVU in an interrupt (#765): main.c divides with fix16_div and fix16_atan2
#               while the FRT's compare match handler divides with C's division, with fix16_div, or with fix16_div
#               while the program masks each of its divisions, and prints the quotients that came out wrong over the
#               master's SCI. divu_handler.py builds this project from a reference build of the sdk, runs the disc on
#               the native emulator and checks them.
# Version:      0.1.0
# Created:      14-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(divu_handler LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(divu_handler
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DIVU HANDLER"
)
target_compile_options(divu_handler PRIVATE -Werror)
