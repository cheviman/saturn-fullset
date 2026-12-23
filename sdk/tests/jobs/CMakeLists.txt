# Name:         CMakeLists.txt
# Description:  The job system's test project (#49): one disc that does a workload through Janus's job system the
#               master alone, with the slave, and with the slave and the SCU DSP, whose program satdsp assembles,
#               and leaves each way's time and results' hash in VDP2 VRAM; and its three controls, the same disc
#               with one of the job system's two cache purges left out, or with its slave handed no more than two
#               jobs. sdk/tests/jobs.py configures it, runs the discs and checks the record.
# Version:      0.2.0
# Created:      29-11-2026
# Modified:     22-12-2026 (0.2.0: jobs_depth, #976)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/jobs -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(jobs LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(jobs
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET JOBS"
)
saturn_add_dsp_program(jobs transform.dsp)

# The controls of the caches' coherence (cpu/job.h): the same disc with libjanus's cpu_job.c built into the
# program without one of its two purges, so the program's copy is linked in place of the library's. Without the
# slave's purge of a job's argument block the slave reads the block its cache kept from an earlier job (the SH-2's
# cache has no snoop function, SH7604 hardware manual 8.5.2 and 8.5.3, p.227) and does that job's work again;
# without the master's purge of what a job wrote the master reads its own cache's copy, the poison main.c puts
# there. Either way the results' hash must differ where another worker took part. The copies are made from
# cpu_job.c at configure time, and a cpu_job.c without the line stops the configure: the controls follow the real
# code.
set(_job_source "${SATURN_SDK}/janus/libjanus/scu/bus/cpu/cpu_job.c")
file(READ "${_job_source}" _job)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_job_source}")
foreach(_control IN ITEMS arg out)
	if(_control STREQUAL "arg")
		set(_purge "cpu_cache_area_purge(arg, arg_size);")
		set(_title "stale argument")
	else()
		set(_purge "cpu_cache_area_purge(e->job.out, e->job.out_size);")
		set(_title "stale results")
	endif()
	string(FIND "${_job}" "${_purge}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "jobs_stale_${_control}: ${_job_source} has no '${_purge}' to leave out")
	endif()
	string(REPLACE "${_purge}" "/* jobs_stale_${_control}: the purge left out (CMakeLists.txt) */" _stale "${_job}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_stale_${_control}.c" CONTENT "${_stale}" @ONLY
		NEWLINE_STYLE UNIX)
	saturn_add_disc(jobs_stale_${_control}
		SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_stale_${_control}.c"
		IP_TITLE "SATURN-FULLSET JOBS"
	)
	saturn_add_dsp_program(jobs_stale_${_control} transform.dsp)
	target_compile_definitions(jobs_stale_${_control} PRIVATE "JOBS_CONTROL=\"${_title}\"")
endforeach()

# The control of what the slave is handed (#976): the job system of before, which hands the slave a job only while it
# holds fewer than two, whoever may run it. The loop that hands it the others is made to do nothing, and the cases of
# the master away (jobs.h) must leave the third job on waiting.
set(_past_depth "while (_own.slave_pending != 0) {")
string(FIND "${_job}" "${_past_depth}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "jobs_depth: ${_job_source} has no '${_past_depth}' to leave out")
endif()
string(REPLACE "${_past_depth}" "while (false) { /* jobs_depth: nothing past the depth (CMakeLists.txt) */" _depth
	"${_job}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_depth.c" CONTENT "${_depth}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(jobs_depth
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_depth.c"
	IP_TITLE "SATURN-FULLSET JOBS"
)
saturn_add_dsp_program(jobs_depth transform.dsp)
target_compile_definitions(jobs_depth PRIVATE "JOBS_CONTROL=\"two jobs deep\"")
