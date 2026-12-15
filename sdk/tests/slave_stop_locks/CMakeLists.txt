# Name:         CMakeLists.txt
# Description:  The test project of #793: the master stops the slave while the slave holds one of the locks both CPUs
#               take, then takes it. The callback disc holds callback-list.c's lock, the atomic disc atomic.c's (main.c's
#               TEST_DISC). sdk/tests/slave_stop_locks.py configures it and reads its discs' debug port.
# Version:      0.1.0
# Created:      15-12-2026
# Modified:     15-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/slave_stop_locks -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(slave_stop_locks LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The discs slave_stop_locks.py runs, each with main.c's TEST_DISC
foreach(disc IN ITEMS callback:CALLBACK atomic:ATOMIC)
	string(REPLACE ":" ";" parts "${disc}")
	list(GET parts 0 tag)
	list(GET parts 1 define)
	saturn_add_disc(slave_stop_locks_${tag}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SLAVE STOP"
	)
	target_compile_definitions(slave_stop_locks_${tag} PRIVATE "TEST_DISC=(TEST_DISC_${define})")
endforeach()
