# Name:         CMakeLists.txt
# Description:  The Action Replay's Comms Link exchanged with a PC (cheviman/saturn-chevoz#317): a disc that runs
#               arp_byte_xchg 256 times. sdk/tests/comms_link.py configures it and is its PC side.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.

cmake_minimum_required(VERSION 3.21)
project(comms_link LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: sdk/tests/comms_link.py configures this project")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(comms_link SOURCES main.c IP_TITLE "SATURN-FULLSET COMMS LINK")
