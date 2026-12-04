# Name:         CMakeLists.txt
# Description:  CRASH_SYMBOLS' default (#25): programs saturn_add_program makes, which crash_symbols_default.py
#               configures with and without satsym, in single and several configurations, and reads each .bin's
#               commands. `plain` takes the default; `own_specs` has SPECS, so its default is OFF in Debug too;
#               `asked`, with CRASH_ASKED ON, asks for the symbols. `sgl_plain`, on libsgl, takes the default
#               too: under Ninja Multi-Config it and `plain` are built in Debug and in Release (#433).
# Version:      0.1.1
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(crash_symbols_default LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# A program has no IP.BIN to name the stacks' symbols, so it gives them (saturn.cmake, saturn_add_program):
# saturn_add_disc's defaults.
set(_stacks
	-Wl,--defsym=___master_stack=0x06004000
	-Wl,--defsym=___slave_stack=0x06001E00
	-Wl,--defsym=___master_stack_end=0x06001E00
	-Wl,--defsym=___slave_stack_end=0x06000E00)

saturn_add_program(plain SOURCES main.c)
target_link_options(plain PRIVATE ${_stacks})

saturn_add_program(own_specs SOURCES main.c SPECS janus.specs janus-main.specs)
target_link_options(own_specs PRIVATE ${_stacks})

# A program on the SGL face (#433): libsgl's archive and start file are built in each configuration too.
saturn_add_program(sgl_plain SOURCES sgl_main.c LIBRARIES sgl)
target_link_options(sgl_plain PRIVATE ${_stacks})

option(CRASH_ASKED "A program that asks for CRASH_SYMBOLS" OFF)
if(CRASH_ASKED)
	saturn_add_program(asked SOURCES main.c CRASH_SYMBOLS ON)
	target_link_options(asked PRIVATE ${_stacks})
endif()
