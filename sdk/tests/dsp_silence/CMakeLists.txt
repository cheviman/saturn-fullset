# Name:         CMakeLists.txt
# Description:  The test of what a DSP program finds when it is loaded (scsp/dsp.h, #1238): the disc, its two controls with
#               a changed loader, and the console's probe of the float format. sdk/tests/dsp_silence.py
#               configures it and runs the four.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.

cmake_minimum_required(VERSION 3.21)
project(dsp_silence LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: sdk/tests/dsp_silence.py configures this project")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The controls' loaders, each the library's own file with one thing as it was before #1238.
set(_scsp "${SATURN_SDK}/janus/libjanus/scu/bus/b/scsp")
set(_loader "${_scsp}/scsp_dsp_program.c")
file(READ "${_loader}" _source)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_loader}")

# Replaces in out, a copy of the loader, a text it must have.
function(_loader_change out text with)
	string(FIND "${${out}}" "${text}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "${out}: ${_loader} has no '${text}' to change")
	endif()
	string(REPLACE "${text}" "${with}" _changed "${${out}}")
	set(${out} "${_changed}" PARENT_SCOPE)
endfunction()

# TEMP and MEMS left as they were.
set(_uncleared "${_source}")
_loader_change(_uncleared "_words_put(DSP_TEMP, NULL, 0, DSP_TEMP_WORDS);" "/* left out (CMakeLists.txt) */")
_loader_change(_uncleared "_words_put(DSP_MEMS, NULL, 0, DSP_MEMS_WORDS);" "/* left out (CMakeLists.txt) */")
# Each step's words written in the registers' order: the accesses before their format.
set(_ordered "${_source}")
_loader_change(_ordered "{ 0, 1, 3, STEP_WORD_MEMORY }" "{ 0, 1, STEP_WORD_MEMORY, 3 }")

# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
foreach(_copy IN ITEMS uncleared ordered)
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/scsp_dsp_program_${_copy}.c" CONTENT "${_${_copy}}" @ONLY
		NEWLINE_STYLE UNIX)
endforeach()

saturn_add_disc(dsp_silence
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DSP SILENCE"
)
foreach(_copy IN ITEMS uncleared ordered)
	saturn_add_disc(dsp_silence_${_copy}
		SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/scsp_dsp_program_${_copy}.c"
		IP_TITLE "SATURN-FULLSET DSP SILENCE"
	)
	# The copy's private headers: the one beside the file it was made from, and the SCU's, which that one includes.
	target_include_directories(dsp_silence_${_copy} PRIVATE "${_scsp}" "${SATURN_SDK}/janus/libjanus/scu")
endforeach()
foreach(_disc IN ITEMS dsp_silence dsp_silence_uncleared dsp_silence_ordered)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()

saturn_add_disc(dsp_float
	SOURCES probe.c
	IP_TITLE "SATURN-FULLSET DSP FLOAT"
)
target_compile_options(dsp_float PRIVATE -Werror)
