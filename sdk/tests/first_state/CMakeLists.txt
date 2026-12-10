# Name:         CMakeLists.txt
# Description:  The first state disc (#584): Janus's first_state_set with a description of every step kind, for
#               sdk/tests/first_state.py; the control changes one thing of each part after the init and asks for the
#               320 family's clock, so every part must fail. A project of its own, built from the SDK's build as
#               sdk/tests/sgl_system is: first_state.py configures it with the reference's toolchain and settings.
# Version:      0.1.0
# Created:      09-12-2026
# Modified:     09-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(first_state LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(first_state
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIRST STATE"
)

saturn_add_disc(first_state_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIRST STATE CONTROL"
)
target_compile_definitions(first_state_control PRIVATE FS_CONTROL=1)
