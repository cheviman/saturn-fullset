# Name:         CMakeLists.txt
# Description:  sdk/tests/high_stack.py's project (#1128): discs that take all of malloc's heap with the master's or the
#               slave's stack at the top of high work RAM, with the default stacks, and with a heap's end of their own;
#               one on the SGL face; and two Debug-like programs with crash symbols, one of which the symbols don't fit below the stack.
# Version:      0.1.0
# Created:      28-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/tls is the same): SATURN_SDK is the repository's sdk/ folder.

cmake_minimum_required(VERSION 3.21)
project(high_stack LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# 40 KB at the top of high work RAM, as cheviman/diablo-saturn's disc has it: it ends at 060F6000H.
set(_master IP_MASTER_STACK_ADDR 0x06100000 IP_MASTER_STACK_SIZE 0xA000)
set(_slave IP_SLAVE_STACK_ADDR 0x06100000 IP_SLAVE_STACK_SIZE 0xA000)
# Below the stack's end, so it is the pool's end.
set(HIGH_STACK_HEAP_END 0x060F0000)

function(_high_stack_disc name)
	cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "STACK;DEFINES;OPTIONS")
	saturn_add_disc(high_stack_${name}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET HIGH STACK"
		${arg_OPTIONS}
		${arg_STACK})
	if(arg_DEFINES)
		target_compile_definitions(high_stack_${name} PRIVATE ${arg_DEFINES})
	endif()
endfunction()

_high_stack_disc(master STACK ${_master})
_high_stack_disc(slave STACK ${_slave} DEFINES HIGH_STACK_SLAVE)
_high_stack_disc(default)
_high_stack_disc(heap_end STACK ${_master} DEFINES HIGH_STACK_HEAP_END=${HIGH_STACK_HEAP_END})
# libsgl's start, whose stack's end isn't known when the heap is made: malloc must still give (sgl.c).
saturn_add_disc(high_stack_sgl SOURCES sgl.c LIBRARIES sgl IP_TITLE "SATURN-FULLSET HIGH STACK SGL")

# The crash symbols' cases: high_stack.py gives HIGH_STACK_FILL, the array that ends the program 16 KB below the
# stack's end. symbols must not build, satsym refusing; symbols_default, the control, the same program with
# the default stacks, must.
if(DEFINED HIGH_STACK_FILL)
	_high_stack_disc(symbols STACK ${_master} DEFINES HIGH_STACK_FILL=${HIGH_STACK_FILL} OPTIONS CRASH_SYMBOLS ON)
	_high_stack_disc(symbols_default DEFINES HIGH_STACK_FILL=${HIGH_STACK_FILL} OPTIONS CRASH_SYMBOLS ON)
endif()
