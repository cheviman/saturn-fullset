# Name:         CMakeLists.txt
# Description:  A notification between the two SH-2 that is lost (#992): notify_lost loses one on each side by hand
#               while a job runs, and the job system must go on; it also puts notifications between a read and a write
#               of FTCSR and counts those the write loses, which the console has to say. notify_lost_old is the
#               control, with the waits of before #992. sdk/tests/notify_lost.py builds this project and runs both.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(notify_lost LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(notify_lost
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET NOTIFY LOST"
)
target_compile_options(notify_lost PRIVATE -Werror)

# The control's cpu_job.c and cpu_dual.c, made from the real ones at configure time (tests/jobs): with neither look at
# what is in memory, both wait on the notification's flag alone, as before #992. A file without the line stops the
# configure: the control follows the real code. Linked in place of the library's.
set(_cpu "${SATURN_SDK}/janus/libjanus/scu/bus/cpu")
set(_look_cpu_job "if (--turns == 0) {")
set(_look_cpu_dual "if (look != NULL) {")
foreach(_file IN ITEMS cpu_job cpu_dual)
	set(_look "${_look_${_file}}")
	file(READ "${_cpu}/${_file}.c" _text)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_cpu}/${_file}.c")
	string(FIND "${_text}" "${_look}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "notify_lost_old: ${_file}.c has no '${_look}' to leave out")
	endif()
	string(REPLACE "${_look}" "if (false) { /* notify_lost_old: no look (CMakeLists.txt) */" _text "${_text}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_file}_old.c" CONTENT "${_text}" @ONLY NEWLINE_STYLE UNIX)
endforeach()
saturn_add_disc(notify_lost_old
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_old.c" "${CMAKE_CURRENT_BINARY_DIR}/cpu_dual_old.c"
	IP_TITLE "SATURN-FULLSET NOTIFY LOST OLD"
)
target_compile_definitions(notify_lost_old PRIVATE NOTIFY_LOST_OLD)
# cpu_dual.c includes libjanus's internal headers
target_include_directories(notify_lost_old PRIVATE "${SATURN_SDK}/janus/libjanus/scu" "${_cpu}")
