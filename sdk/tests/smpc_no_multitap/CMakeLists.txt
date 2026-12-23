# Name:         CMakeLists.txt
# Description:  The pads read with no multitap (#919): main.c twice, with SMPC_PERIPHERAL_NO_MULTITAP() and, as the
#               control, without it; smpc_no_multitap.py builds this project from a reference build of the sdk, sizes
#               the driver's data with nm and runs the discs on the native emulator.
# Version:      0.1.0
# Created:      22-12-2026
# Modified:     22-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(smpc_no_multitap LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
# Debug lines, so that nm can say which source file each symbol is from
add_compile_options(-g)
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smpc_no_multitap
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET NO MULTITAP"
)
target_compile_definitions(smpc_no_multitap PRIVATE NO_MULTITAP=1)

saturn_add_disc(smpc_no_multitap_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET NO MULTITAP"
)
target_compile_definitions(smpc_no_multitap_control PRIVATE NO_MULTITAP=0)
