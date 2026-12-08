# Name:         CMakeLists.txt
# Description:  sdk/tests/lwram_sections.py's project (#502, #532): a disc with code and data in low work RAM,
#               placed in the source and by name (LOW_WORK_RAM_SECTIONS, zeroed data too), its control with nothing
#               there, the as_data control with the zeroed data in LWRAM.BIN as #502 put it, and two programs that
#               must not link: sections there without LOW_WORK_RAM, and a stack over them.
# Version:      0.2.0
# Created:      07-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/tls is the same): SATURN_SDK is the repository's sdk/ folder.
#   cmake -S sdk/tests/lwram_sections -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
# lwram_sections.py builds lwram_sections_disc, lwram_sections_control_disc and lwram_sections_as_data, then each of
# the two that must not link alone.

cmake_minimum_required(VERSION 3.21)
project(lwram_sections LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The by-name half: the function, the table and the zeroed array main.c names lwram_sections_by_name_*, each a section
# of its own (janus.specs' -ffunction-sections and -fdata-sections). The .bss pattern goes to .lwram.bss (#532).
set(_by_name ".text.*lwram_sections_by_name*" ".rodata.*lwram_sections_by_name*" ".bss.*lwram_sections_by_name*")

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

# The as_data control (#532): the zeroed array where #502 put a .bss pattern, in the loaded .lwram.sections with the
# rest, so its zeros are part of LWRAM.BIN. Its script is janus.x with every pattern in .lwram.sections, as #502's
# saturn.cmake wrote it; each marker must be there once, or the control would not be that rule.
set(_janus_x "${SATURN_SDK}/janus/libjanus/common/ldscripts/janus.x")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_janus_x}")
file(READ "${_janus_x}" _script)
string(JOIN " " _patterns ${_by_name})
function(_lwram_sections_marker marker placed)
	string(FIND "${_script}" "/* ${marker} */" _first)
	string(FIND "${_script}" "/* ${marker} */" _last REVERSE)
	if(_first EQUAL -1 OR NOT _first EQUAL _last)
		message(FATAL_ERROR "${_janus_x}: '/* ${marker} */' must be there once")
	endif()
	string(REPLACE "/* ${marker} */" "${placed}" _script "${_script}")
	set(_script "${_script}" PARENT_SCOPE)
endfunction()
_lwram_sections_marker(LOW_WORK_RAM_SECTIONS "*(${_patterns}) . = ALIGN (4);")
_lwram_sections_marker(LOW_WORK_RAM_SECTIONS_BSS "")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/as_data.x" "${_script}")
saturn_add_program(lwram_sections_as_data
	SOURCES main.c
	LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/as_data.x"
	LOW_WORK_RAM)
# A program has no IP.BIN, so it gives the four stack symbols the disc's would: the disc's master stack, the slave's
# default (saturn_add_disc's IP_SLAVE_STACK_ADDR and SATURN_SLAVE_STACK_SIZE).
target_link_options(lwram_sections_as_data PRIVATE "-Wl,--defsym=___master_stack=0x00300000"
	"-Wl,--defsym=___master_stack_end=0x00280000" "-Wl,--defsym=___slave_stack=0x06001E00"
	"-Wl,--defsym=___slave_stack_end=0x06000E00")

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

# A pattern that could name both zeroed and loaded sections (#532): lwram_sections.py configures with this on, and the
# configure must stop, saturn.cmake saying so. Without it, the configure above is the control.
option(LWRAM_SECTIONS_AMBIGUOUS "Add a program whose LOW_WORK_RAM_SECTIONS pattern names .bss and .text alike" OFF)
if(LWRAM_SECTIONS_AMBIGUOUS)
	saturn_add_disc(lwram_sections_ambiguous
		SOURCES main.c
		LOW_WORK_RAM_SECTIONS "*lwram_sections_by_name*"
		IP_TITLE "SATURN-FULLSET LWRAM AMBIGUOUS"
		${_stack})
endif()
