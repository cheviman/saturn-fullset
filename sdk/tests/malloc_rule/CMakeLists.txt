# Name:         CMakeLists.txt
# Description:  The malloc rule's test project (#1202): a disc that sets a rule over high work RAM, low work RAM and the
#               RAM cartridge and records where malloc, calloc, realloc and free put and take each block; its control
#               with no rule; and the same test with the master's stack over all of low work RAM, which then has no
#               heap. sdk/tests/malloc_rule.py configures it, runs it and checks the record.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/malloc_rule -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(malloc_rule LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(malloc_rule
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET MALLOC RULE"
)

# The control: the same program with no rule, so every block comes from high work RAM.
saturn_add_disc(malloc_rule_control
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET MALLOC CONTROL"
)
target_compile_definitions(malloc_rule_control PRIVATE MALLOC_RULE_CONTROL)

# The master's stack all of low work RAM, as tests/lwram's stack disc: its heap isn't there.
saturn_add_disc(malloc_rule_no_lwram
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET MALLOC NOLWRAM"
	IP_MASTER_STACK_ADDR 0x00300000
	IP_MASTER_STACK_SIZE 0x00100000
)
