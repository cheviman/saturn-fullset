# Name:         CMakeLists.txt
# Description:  The discs of sdk/tests/wheel_force_disc.py (#1071): the input sample asking both ports for forces every
#               frame, its control, which leaves the port of the wheel's test in direct mode, and the message's time.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(wheel_force_disc LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The sample's own main.c, whose input_update() is force.c's
foreach(name IN ITEMS input_force input_force_kept)
	saturn_add_disc(${name}
		SOURCES "${SATURN_SDK}/samples/input/main.c" force.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET INPUT FORCE"
	)
	target_compile_definitions(${name} PRIVATE input_update=input_force_update)
	target_compile_options(${name} PRIVATE -Werror)
endforeach()
target_compile_definitions(input_force_kept PRIVATE FORCE_KEEPS_PORT=1)

saturn_add_disc(wheel_force_time SOURCES time.c IP_TITLE "SATURN-FULLSET WHEEL FORCE TIME")
target_include_directories(wheel_force_time PRIVATE "${SATURN_SDK}/janus/libjanus/scu/bus/cpu/smpc" "${SATURN_SDK}/janus/libjanus/scu")
