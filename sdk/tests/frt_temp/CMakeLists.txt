# Name:         CMakeLists.txt
# Description:  The FRT's shared TEMP register (#837): main.c reads and writes FRC, ICR, OCRA and OCRB while the
#               watchdog's interrupt reads FRC, and prints the values that came out wrong over the master's SCI;
#               frt_temp_unmasked is its control, the same accesses with no interrupt mask. frt_temp.py builds this
#               project from a reference build of the sdk, runs both discs on the native emulator and checks them.
# Version:      0.1.0
# Created:      16-12-2026
# Modified:     16-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(frt_temp LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(frt_temp
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FRT TEMP"
)
target_compile_options(frt_temp PRIVATE -Werror)

saturn_add_disc(frt_temp_unmasked
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FRT TEMP NO MASK"
)
target_compile_options(frt_temp_unmasked PRIVATE -Werror)
target_compile_definitions(frt_temp_unmasked PRIVATE FRT_TEMP_UNMASKED)
