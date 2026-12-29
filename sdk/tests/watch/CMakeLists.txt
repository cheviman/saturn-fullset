# Name:         CMakeLists.txt
# Description:  The watch for waits that never end (#1203): one program, main.c, in a disc for each case, and the
#               controls of what each shows: Janus's waits without their names (cpu_job.c's, cd-block_read.c's)
#               and a watch that doesn't count the sectors that come. sdk/tests/watch.py builds and runs them all.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(watch LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# What fills the discs: main.c reads 256 sectors from the disc's 16th on, whatever they hold
string(REPEAT "watch..........\n" 40960 _fill)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN" CONTENT "${_fill}" @ONLY NEWLINE_STYLE UNIX)

function(watch_disc name case)
	saturn_add_disc(${name}
		SOURCES main.c ${ARGN}
		FILES "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN"
		IP_TITLE "SATURN-FULLSET WATCH"
	)
	target_compile_definitions(${name} PRIVATE "WATCH_CASE=${case}")
	target_compile_options(${name} PRIVATE -Werror)
endfunction()

watch_disc(watch_master 1)
watch_disc(watch_slave 2)
watch_disc(watch_read 3)
watch_disc(watch_slow 4)
watch_disc(watch_program 5)
watch_disc(watch_cost 6)
watch_disc(watch_off 7)

# The controls' copies of Janus's files, made at configure time (tests/jobs) and linked in place of the library's: a
# file without the line stops the configure.
set(_janus "${SATURN_SDK}/janus/libjanus")
set(_private "${_janus}/kernel" "${_janus}/scu" "${_janus}/scu/bus/cpu" "${_janus}/scu/bus/b/vdp"
	"${_janus}/scu/bus/a/cs2/cd-block")

function(watch_copy source line with out)
	file(READ "${source}" _text)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
	string(FIND "${_text}" "${line}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "watch: ${source} has no '${line}' to leave out")
	endif()
	string(REPLACE "${line}" "${with}" _text "${_text}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${out}" CONTENT "${_text}" @ONLY NEWLINE_STYLE UNIX)
endfunction()

watch_copy("${_janus}/scu/bus/cpu/cpu_job.c" "WATCH_SCOPE(\"cpu_jobs: a slave or DSP job\");" "" cpu_job_unnamed.c)
watch_disc(watch_master_unnamed 1 "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_unnamed.c")

watch_copy("${_janus}/scu/bus/a/cs2/cd-block/cd-block_read.c" "WATCH_SCOPE(\"cd_read_wait: a read\");" ""
	cd-block_read_unnamed.c)
watch_disc(watch_read_unnamed 3 "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_unnamed.c")

watch_copy("${_janus}/kernel/watch/watch.c" "sectors = reads.sectors;" "sectors = 0U * reads.sectors;" watch_blind.c)
watch_disc(watch_slow_blind 4 "${CMAKE_CURRENT_BINARY_DIR}/watch_blind.c")
# The other half: the blocking read's sectors, which watch_progress() counts
watch_copy("${_janus}/kernel/watch/watch.c" "	_sign();\n}\n\nvoid\nwatch_alive" "}\n\nvoid\nwatch_alive"
	watch_blind_sync.c)
watch_disc(watch_slow_blind_sync 4 "${CMAKE_CURRENT_BINARY_DIR}/watch_blind_sync.c")

foreach(_copy IN ITEMS watch_master_unnamed watch_read_unnamed watch_slow_blind
		watch_slow_blind_sync)
	target_include_directories(${_copy} PRIVATE ${_private})
endforeach()
