# Name:         CMakeLists.txt
# Description:  programs.py's discs beside the programs sample (#1138): programs_zeros_left, the sample with a loader that
#               doesn't write the zeros a .PRG leaves out, which must fail the sample's check; and programs_refused, a program
#               whose calls must all come back with their own error.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

set(_sample "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/programs")
set(_libjanus "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus")

# libjanus's own program.c in the program, with its control's macro: ld takes it before the library's.
saturn_add_program(zeros_left_level SOURCES "${_sample}/level.c" "${_sample}/programs.c" "${_libjanus}/kernel/sys/program.c")
saturn_add_disc(programs_zeros_left
	SOURCES "${_sample}/menu.c" "${_sample}/programs.c" "${_libjanus}/kernel/sys/program.c"
	PROGRAMS LEVEL zeros_left_level MENU programs_zeros_left
	IP_TITLE "SATURN-FULLSET PROGRAMS CTRL"
)
foreach(_program IN ITEMS zeros_left_level programs_zeros_left)
	saturn_add_sound_driver(${_program})
	target_compile_definitions(${_program} PRIVATE PROGRAM_CONTROL_ZEROS_LEFT=1)
	target_include_directories(${_program} PRIVATE "${_libjanus}" "${_libjanus}/kernel")
endforeach()

# QUIET never asks for its message; DAMAGED.PRG is QUIET's file with a byte changed, and NOTPRG.PRG no program.
saturn_add_program(refused_quiet SOURCES quiet.c)
set(_quiet "${CMAKE_CURRENT_BINARY_DIR}/programs_refused.programs/QUIET.PRG")
get_property(_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT _multi_config)
	set(_damaged "${CMAKE_CURRENT_BINARY_DIR}/DAMAGED.PRG")
	find_package(Python3 COMPONENTS Interpreter REQUIRED)
	add_custom_command(OUTPUT "${_damaged}"
		COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/damage.py" "${_quiet}" "${_damaged}"
		DEPENDS "${_quiet}" "${CMAKE_CURRENT_SOURCE_DIR}/damage.py"
		VERBATIM)
	saturn_add_disc(programs_refused
		SOURCES refused.c
		FILES "${_damaged}" NOTPRG.PRG
		PROGRAMS QUIET refused_quiet
		IP_TITLE "SATURN-FULLSET PROGRAMS REFUSED"
	)
endif()
