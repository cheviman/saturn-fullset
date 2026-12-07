# Name:         CMakeLists.txt
# Description:  sdk/tests/lwram_sections.py's project (#502): a disc with code and data in low work RAM, placed in
#               the source and by name (LOW_WORK_RAM_SECTIONS), its control with nothing there, and two programs
#               that must not link: sections there without LOW_WORK_RAM, and a stack over them.
# Version:      0.1.0
# Created:      07-12-2026
# Modified:     07-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/tls is the same): SATURN_SDK is the repository's sdk/ folder.
#   cmake -S sdk/tests/lwram_sections -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
# lwram_sections.py builds lwram_sections_disc and lwram_sections_control_disc, then each of the two that must not
# link alone.

cmake_minimum_required(VERSION 3.21)
project(lwram_sections LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The by-name half: the function and the table main.c names lwram_sections_by_name_*, each a section of its own
# (janus.specs' -ffunction-sections and -fdata-sections).
set(_by_name ".text.*lwram_sections_by_name*" ".rodata.*lwram_sections_by_name*")

# The master's stack at the top of low work RAM, 512 KB of it, above the program's sections there (janus.x checks
# it), so the heap is what is between them.
set(_stack IP_MASTER_STACK_ADDR 0x00300000 IP_MASTER_STACK_SIZE 0x00080000)

saturn_add_disc(lwram_sections
	SOURCES main.c
	LOW_WORK_RAM_SECTIONS ${_by_name}
	IP_TITLE "SATURN-FULLSET LWRAM SECTIONS"
	${_stack})

# The control: the same program with nothing in low work RAM, everything where janus.x puts a program. The checks of
# what only the loader gives must fail there: the six addresses, the data (user_early_init's pattern stays) and the
# zeroed data (the same); the calls, the constructor, the read-only data and the heap pass.
saturn_add_disc(lwram_sections_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET LWRAM CONTROL"
	${_stack})
target_compile_definitions(lwram_sections_control PRIVATE LWRAM_SECTIONS_CONTROL)

# Sections in low work RAM without LOW_WORK_RAM: janus.x must stop the link, since nothing would load them.
saturn_add_disc(lwram_sections_no_loader
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET LWRAM NO LOADER"
	${_stack})

# A stack over the sections: the master's is all of low work RAM, as the cJSON discs' is. janus.x must stop it.
saturn_add_disc(lwram_sections_over_stack
	SOURCES main.c
	LOW_WORK_RAM_SECTIONS ${_by_name}
	IP_TITLE "SATURN-FULLSET LWRAM OVER STACK"
	IP_MASTER_STACK_ADDR 0x00300000
	IP_MASTER_STACK_SIZE 0x00100000)
