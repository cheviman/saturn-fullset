# Name:         CMakeLists.txt
# Description:  The low work RAM allocator's test project (#39): a disc that takes blocks from lwram_*, writes and
#               reads them back and leaves what it saw in VDP2 VRAM; its control on malloc; the same test with the
#               master's stack at the top of low work RAM, whose heap is the part below the stack (#218); and the
#               disc whose master's stack is all of low work RAM, which gets no heap. sdk/tests/lwram.py configures
#               it, runs it and checks the record.
# Version:      0.2.1
# Created:      25-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/lwram -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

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

# The stacks' top and sizes, from lwram_test.h, the one source lwram.py reads too.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/lwram_test.h" _defines
	REGEX "^#define[ \t]+LWRAM_(STACK_TOP|STACK_SIZE|BELOW_STACK_SIZE)[ \t]")
foreach(_line IN LISTS _defines)
	string(REGEX REPLACE "^#define[ \t]+(LWRAM_[A-Z_]+)[ \t]+(0x[0-9A-Fa-f]+).*$" "\\1;\\2" _pair "${_line}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _value)
	set(${_name} "${_value}")
endforeach()
foreach(_name IN ITEMS LWRAM_STACK_TOP LWRAM_STACK_SIZE LWRAM_BELOW_STACK_SIZE)
	if(NOT DEFINED ${_name})
		message(FATAL_ERROR "lwram_test.h has no ${_name}")
	endif()
endforeach()

# The master's stack at the top of low work RAM with LWRAM_BELOW_STACK_SIZE bytes: the test, whose heap is the part
# of low work RAM below the stack's end (#218).
saturn_add_disc(lwram_below
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET LWRAM BELOW"
	IP_MASTER_STACK_ADDR ${LWRAM_STACK_TOP}
	IP_MASTER_STACK_SIZE ${LWRAM_BELOW_STACK_SIZE}
)

# The master's stack all of low work RAM, as the cJSON discs put it: nothing below it, so no heap.
saturn_add_disc(lwram_stack
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET LWRAM STACK"
	IP_MASTER_STACK_ADDR ${LWRAM_STACK_TOP}
	IP_MASTER_STACK_SIZE ${LWRAM_STACK_SIZE}
)
target_compile_definitions(lwram_stack PRIVATE LWRAM_STACK)
