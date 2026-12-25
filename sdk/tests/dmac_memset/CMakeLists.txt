# Name:         CMakeLists.txt
# Description:  cpu_dmac_memset's count (#1054): a disc that sets every count of bytes from 0 to 100 and says what was
#               written, and its control, with a cpu_dmac.c that leaves the last bytes out
# Version:      0.1.0
# Created:      25-12-2026
# Modified:     25-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
# sdk/tests/dmac_memset.py configures it.

cmake_minimum_required(VERSION 3.21)
project(dmac_memset LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: sdk/tests/dmac_memset.py configures this project")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The control's cpu_dmac.c: cpu_dmac_memset without its last bytes, as before #1054 but for counts below 4, which then
# wrote 16777216 longwords.
set(_folder "${SATURN_SDK}/janus/libjanus/scu/bus/cpu")
set(_source "${_folder}/cpu_dmac.c")
set(_from "    _transfer_rest(dst, (const void *)&clear_value, size);\n")
file(READ "${_source}" _text)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_source}")
string(FIND "${_text}" "${_from}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "the control: ${_source} has no '${_from}' to change")
endif()
string(REPLACE "${_from}" "" _text "${_text}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cpu_dmac_control.c" CONTENT "${_text}" @ONLY)

saturn_add_disc(dmac_memset SOURCES main.c IP_TITLE "SATURN-FULLSET DMAC MEMSET")
saturn_add_disc(dmac_memset_control
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cpu_dmac_control.c"
	IP_TITLE "SATURN-FULLSET DMAC MEMSET"
)
target_include_directories(dmac_memset_control PRIVATE "${_folder}" "${SATURN_SDK}/janus/libjanus/scu")
