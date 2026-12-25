# Name:         CMakeLists.txt
# Description:  save_end's project (#1027): main.c saves and reads back in rounds, the backup library's work memory at
#               another address in each and overwritten between them. save_rounds.py builds it from a reference build
#               of the sdk and runs it on the native emulator. SAVE_ROUNDS_NO_END leaves save_end out: its control.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(save_rounds LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(save_rounds
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SAVE ROUNDS"
)
saturn_add_disc(save_rounds_no_end
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SAVE ROUNDS"
)
target_compile_definitions(save_rounds_no_end PRIVATE SAVE_ROUNDS_NO_END=1)
