# Name:         CMakeLists.txt
# Description:  The test project of Janus's V-blank handlers (vdp_sync.c): a vdp2_sync() asked for inside the
#               V-blank-in callback (#617) and by the program (its known answer, and the commit's time, #667), and
#               lists started late in a field in the fixed and variable interval modes (#553).
#               sdk/tests/vdp_sync.py configures it and reads its discs' events, VDP2 registers and debug port.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/vdp_sync -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(vdp_sync LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# #617: the V-blank-in callback asks for vdp2_sync() at every field; the program, as the known answer
foreach(kind IN ITEMS callback:TEST_KIND_CALLBACK program:TEST_KIND_PROGRAM)
	string(REPLACE ":" ";" parts "${kind}")
	list(GET parts 0 tag)
	list(GET parts 1 define)
	saturn_add_disc(vdp_sync_${tag}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET VDP SYNC"
	)
	target_compile_definitions(vdp_sync_${tag} PRIVATE "TEST_KIND=(${define})")
endforeach()

# #553: lists started late in a field, in the fixed modes 1 and 2 and the variable mode with no cap (-1), the known
# answer (#527 gave it the order). Each list's polygons make it end one field before the field change's V-blank-in
# (main.c's LATE_POLYGONS): the field after its start in -1 and 1, the second after it in 2.
foreach(mode IN ITEMS f1:1 f2:2 m1:-1)
	string(REPLACE ":" ";" parts "${mode}")
	list(GET parts 0 tag)
	list(GET parts 1 interval)
	saturn_add_disc(vdp_sync_late_${tag}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET VDP SYNC LATE"
	)
	target_compile_definitions(vdp_sync_late_${tag} PRIVATE "TEST_KIND=(TEST_KIND_LATE)"
		"TEST_INTERVAL=(${interval})")
endforeach()
