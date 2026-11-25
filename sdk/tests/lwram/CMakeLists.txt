# Name:         CMakeLists.txt
# Description:  The low work RAM allocator's test project (#39): a disc that takes blocks from lwram_*, writes and
#               reads them back and leaves what it saw in VDP2 VRAM; its control on malloc; and the disc whose
#               master's stack is in low work RAM, which gets no heap. sdk/tests/lwram.py configures it, runs it and
#               checks the record.
# Version:      0.1.0
# Created:      25-11-2026
# Modified:     25-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/lwram -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF

cmake_minimum_required(VERSION 3.21)
project(lwram LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(lwram
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET LWRAM"
)

# The control: the same program on malloc, so every check that needs low work RAM must fail and the others pass.
saturn_add_disc(lwram_control_malloc
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET LWRAM CONTROL"
)
target_compile_definitions(lwram_control_malloc PRIVATE LWRAM_CONTROL_MALLOC)

# The master's stack at the top of low work RAM, as the cJSON discs put it (lwram_test.h's LWRAM_STACK_TOP): no heap.
saturn_add_disc(lwram_stack
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET LWRAM STACK"
	IP_MASTER_STACK_ADDR 0x00300000
)
target_compile_definitions(lwram_stack PRIVATE LWRAM_STACK)
