# Name:         CMakeLists.txt
# Description:  janus.h in a C++ program under C++20 and C++17 (#339): main.cxx builds fix16_mat33_t from nine
#               values and from three rows (#354) and prints its rows over the master's SCI, as two discs,
#               -std=c++20 and the SDK's -std=c++17, each with -Wsystem-headers so janus.h's warnings show; the
#               controls, the constructor as it was before #339 (control.cxx), __noreturn where #353 found it
#               (control_noreturn.cxx) and the constructor from rows declared and defined nowhere as before #354
#               (control_rows.cxx), are not in the default build: fix16_mat33_cxx.py builds each and it must
#               fail. The script builds this project from a reference build of the sdk, reads each compile's
#               warnings and runs the discs on the native emulator with --sci-out.
# Version:      0.2.1
# Created:      30-11-2026
# Modified:     07-12-2026 (#502: the rows control is a disc)
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_mat33_cxx LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# A program's own options come after the SDK's (saturn.cmake), so its -std is the one in effect. Janus's headers
# reach a program from -isystem folders, where GCC keeps their warnings to itself: the C++17 warning on
# fix16_mat33_t's old constructor showed only with -Wsystem-headers (30-11-2026), so the discs ask for it.
saturn_add_disc(fix16_mat33_cxx20
	SOURCES main.cxx
	IP_TITLE "SATURN-FULLSET FIX16 MAT33 C++20"
)
target_compile_options(fix16_mat33_cxx20 PRIVATE -std=c++20 -Wsystem-headers)

saturn_add_disc(fix16_mat33_cxx17
	SOURCES main.cxx
	IP_TITLE "SATURN-FULLSET FIX16 MAT33 C++17"
)
target_compile_options(fix16_mat33_cxx17 PRIVATE -Wsystem-headers)

saturn_add_program(fix16_mat33_cxx20_control
	SOURCES control.cxx
)
target_compile_options(fix16_mat33_cxx20_control PRIVATE -std=c++20 -Werror)
# The program and its binary, which saturn_add_program adds to the default build.
set_target_properties(fix16_mat33_cxx20_control fix16_mat33_cxx20_control_bin PROPERTIES EXCLUDE_FROM_ALL TRUE)

saturn_add_program(fix16_mat33_cxx17_control
	SOURCES control.cxx
)
target_compile_options(fix16_mat33_cxx17_control PRIVATE -Werror)
# The program and its binary, which saturn_add_program adds to the default build.
set_target_properties(fix16_mat33_cxx17_control fix16_mat33_cxx17_control_bin PROPERTIES EXCLUDE_FROM_ALL TRUE)

# #353's control, under the SDK's -std=c++17 (the warnings are the same under C++20, 30-11-2026).
saturn_add_program(fix16_mat33_noreturn_control
	SOURCES control_noreturn.cxx
)
# -Wsystem-headers: __noreturn comes from picolibc's sys/cdefs.h, and GCC keeps the warnings on a system header's
# macro to itself even where the test's own code uses it (01-12-2026).
target_compile_options(fix16_mat33_noreturn_control PRIVATE -Wsystem-headers -Werror)
# The program and its binary, which saturn_add_program adds to the default build.
set_target_properties(fix16_mat33_noreturn_control fix16_mat33_noreturn_control_bin PROPERTIES EXCLUDE_FROM_ALL TRUE)

# #354's control: it compiles, and its link stops. A disc, not a bare program: saturn_add_disc gives the link the
# stacks' symbols, which janus.x's stack ASSERT reads since #502, and without them ld stopped on that expression
# before it named the missing constructor (07-12-2026).
saturn_add_disc(fix16_mat33_rows_control
	SOURCES control_rows.cxx
)
# The program and its disc, which saturn_add_disc adds to the default build.
set_target_properties(fix16_mat33_rows_control fix16_mat33_rows_control_disc PROPERTIES EXCLUDE_FROM_ALL TRUE)
