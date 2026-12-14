# Name:         CMakeLists.txt
# Description:  The SMPC command race's discs (#556): main.c as Janus sends a program's commands (smpc_race) and as it
#               sent them before #556 (smpc_race_control); the same from the slave (#745) as Janus sends them
#               (smpc_race_slave) and as it sent them before #745 (smpc_race_slave_control); and each of the four
#               again with every shot's first command ending at VBLANK-IN instead of starting there (#757: the
#               _tail discs, SMPC_RACE_TAIL). tests/smpc_race.py builds them and reads each run's --events and
#               --sci-out.
# Version:      0.3.0
# Created:      13-12-2026
# Modified:     13-12-2026
#               13-12-2026 (0.2.0: the slave's discs, #745)
#               14-12-2026 (0.3.0: the tail discs, #757)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/smpc_race -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(smpc_race LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smpc_race SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race PRIVATE -Werror)

saturn_add_disc(smpc_race_control SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race_control PRIVATE -Werror)
target_compile_definitions(smpc_race_control PRIVATE SMPC_RACE_CONTROL)

saturn_add_disc(smpc_race_slave SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race_slave PRIVATE -Werror)
target_compile_definitions(smpc_race_slave PRIVATE SMPC_RACE_SLAVE)

saturn_add_disc(smpc_race_slave_control SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race_slave_control PRIVATE -Werror)
target_compile_definitions(smpc_race_slave_control PRIVATE SMPC_RACE_SLAVE SMPC_RACE_CONTROL)

saturn_add_disc(smpc_race_tail SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race_tail PRIVATE -Werror)
target_compile_definitions(smpc_race_tail PRIVATE SMPC_RACE_TAIL)

saturn_add_disc(smpc_race_tail_control SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race_tail_control PRIVATE -Werror)
target_compile_definitions(smpc_race_tail_control PRIVATE SMPC_RACE_TAIL SMPC_RACE_CONTROL)

saturn_add_disc(smpc_race_slave_tail SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race_slave_tail PRIVATE -Werror)
target_compile_definitions(smpc_race_slave_tail PRIVATE SMPC_RACE_SLAVE SMPC_RACE_TAIL)

saturn_add_disc(smpc_race_slave_tail_control SOURCES main.c IP_TITLE "SATURN-FULLSET SMPC RACE")
target_compile_options(smpc_race_slave_tail_control PRIVATE -Werror)
target_compile_definitions(smpc_race_slave_tail_control PRIVATE SMPC_RACE_SLAVE SMPC_RACE_TAIL SMPC_RACE_CONTROL)
