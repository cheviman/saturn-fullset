# Name:         CMakeLists.txt
# Description:  The slave's entry set just before each notification (#391): a disc whose master sets an entry,
#               notifies the slave and waits, four times in a row (main.c), and its control, the same program
#               linked with cpu_dual.c as it was before #391 (cpu_dual_before_391.c), which must not print
#               "rounds ABAB". sdk/tests/cpu_dual_entry.py configures it, builds both and runs them.
# Version:      0.1.0
# Created:      01-12-2026
# Modified:     01-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cpu_dual_entry -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cpu_dual_entry LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cpu_dual_entry
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CPU DUAL ENTRY"
)

# The control: the program defines every symbol libjanus's cpu_dual.o does, so ld never takes that member from the
# archive and the slave runs the old code. It includes libjanus's internal headers, as cpu_dual.c does.
saturn_add_disc(cpu_dual_entry_control
	SOURCES main.c cpu_dual_before_391.c
	IP_TITLE "SATURN-FULLSET CPU DUAL CONTROL"
)
target_include_directories(cpu_dual_entry_control PRIVATE
	"${SATURN_SDK}/janus/libjanus/scu"
	"${SATURN_SDK}/janus/libjanus/scu/bus/cpu"
)
