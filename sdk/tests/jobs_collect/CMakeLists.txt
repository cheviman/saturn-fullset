# Name:         CMakeLists.txt
# Description:  jobs_collect's project (#949): one disc whose DSP jobs' collects call the job system, and its control,
#               the same disc with the cpu_job.c of before #949. sdk/tests/jobs_collect.py configures it, runs both and
#               judges them.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/jobs_collect -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(jobs_collect LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The control's cpu_job.c, made from the real one at configure time (tests/jobs): without the line that keeps the DSP
# for the job whose collect is running, it does what the file did before #949.
set(_job_source "${SATURN_SDK}/janus/libjanus/scu/bus/cpu/cpu_job.c")
file(READ "${_job_source}" _job)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_job_source}")
set(_kept "_own.dsp_collecting = true;")
string(FIND "${_job}" "${_kept}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "jobs_collect_control: ${_job_source} has no '${_kept}' to leave out")
endif()
string(REPLACE "${_kept}" "/* jobs_collect_control: left out (CMakeLists.txt) */" _old "${_job}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_old.c" CONTENT "${_old}" @ONLY NEWLINE_STYLE UNIX)

saturn_add_disc(jobs_collect
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET JOBS COLLECT"
)
saturn_add_dsp_program(jobs_collect add.dsp)
saturn_add_disc(jobs_collect_control
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_old.c"
	IP_TITLE "SATURN-FULLSET JOBS COLLECT CONTROL"
)
saturn_add_dsp_program(jobs_collect_control add.dsp)
