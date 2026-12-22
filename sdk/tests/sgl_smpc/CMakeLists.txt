# Name:         CMakeLists.txt
# Description:  The SMPC's functions on libsgl (#932): the discs sdk/tests/sgl_smpc.py runs, listed by it in SGL_SMPC_DISCS
#               as <disc>=<calls>=<control>: the file of calls main.c makes, or "none" for the peripherals and the
#               status, and the function it leaves out, or "none"
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory. SGL_SMPC_FOLDER
# is the folder of the files of calls, which sgl_smpc.py writes from spec/sgl/records/smpc_ports.txt.

cmake_minimum_required(VERSION 3.21)
project(sgl_smpc LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_SMPC_DISCS SGL_SMPC_FOLDER)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_smpc.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_item IN LISTS SGL_SMPC_DISCS)
	string(REPLACE "=" ";" _item "${_item}")
	list(POP_FRONT _item _disc _calls _control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL SMPC"
	)
	target_include_directories(${_disc} PRIVATE "${SGL_SMPC_FOLDER}")
	target_compile_options(${_disc} PRIVATE -Werror)
	target_compile_definitions(${_disc} PRIVATE CONTROL_${_control})
	if(NOT _calls STREQUAL "none")
		target_compile_definitions(${_disc} PRIVATE "SGL_SMPC_CALLS=\"${_calls}\"")
	endif()
endforeach()
