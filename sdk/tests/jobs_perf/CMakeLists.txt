# Name:         CMakeLists.txt
# Description:  The jobs performance counters fix (#390): a disc that measures two intervals, one with
#               cpu_jobs_perf_set(true) in its middle, and its control, the same program compiled with
#               JOBS_PERF_CONTROL so it calls cpu_perf_init() instead (what the function did before #390),
#               which must show the wraps lost. sdk/tests/jobs_perf.py configures it, builds both and runs
#               them.
# Version:      0.1.0
# Created:      02-12-2026
# Modified:     02-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/jobs_perf -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(jobs_perf LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(jobs_perf
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET JOBS PERF"
)

# The control: JOBS_PERF_CONTROL makes TEST_CALL() call cpu_perf_init(), as it was before #390, so the interval
# spans the reset and the wraps counted before it are lost.
saturn_add_disc(jobs_perf_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET JOBS PERF CONTROL"
)
target_compile_definitions(jobs_perf_control PRIVATE JOBS_PERF_CONTROL)
