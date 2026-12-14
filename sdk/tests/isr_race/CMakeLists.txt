# Name:         CMakeLists.txt
# Description:  The test project of #761, #762 and #781: a setter racing the interrupt that reads what it sets. The
#               timer disc fires an SCU timer while masked and then sets its handler; the callback disc sets a
#               callback_t in a loop against a fast FRT interrupt that calls it; the dual disc sets one from the slave
#               while the master's FRT interrupt calls it, and adds to a list the master's interrupt takes. One disc
#               each (main.c's TEST_DISC). sdk/tests/isr_race.py configures it and reads its discs' debug port.
# Version:      0.2.0
# Created:      14-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/isr_race -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(isr_race LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The discs isr_race.py runs, each with main.c's TEST_DISC
foreach(disc IN ITEMS timer:TIMER callback:CALLBACK dual:DUAL)
	string(REPLACE ":" ";" parts "${disc}")
	list(GET parts 0 tag)
	list(GET parts 1 define)
	saturn_add_disc(isr_race_${tag}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET ISR RACE"
	)
	target_compile_definitions(isr_race_${tag} PRIVATE "TEST_DISC=(TEST_DISC_${define})")
endforeach()
