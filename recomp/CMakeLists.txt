# Name:         CMakeLists.txt
# Description:  The recompiler: sh2c, the SH-2 to C++ translator (#56), and its test against emu/'s interpreter. Built on
#               emu/'s core, which is the translated code's runtime (#55).
# Version:      0.1.1
# Created:      26-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.20)
project(saturn_recomp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
	add_compile_options(/W4 /permissive- /utf-8)
else()
	add_compile_options(-Wall -Wextra)
endif()

# emu/'s core alone: its runner and its tests are emu/'s own build's.
set(SATURN_EMU_PROGRAMS OFF CACHE BOOL "" FORCE)
add_subdirectory(../emu emu)

# The translator. It decodes with emu/'s sh2-ops.def, the table the interpreter's handlers are declared from.
add_executable(sh2c sh2c/sh2c.cpp)
target_include_directories(sh2c PRIVATE ../emu/src)

enable_testing()

# The test's programs, written at build time from a fixed seed (every opcode by its top nibble, and the sequences),
# and their blocks, translated at build time: nothing generated is stored.
add_executable(gen_programs tests/gen_programs.cpp)
target_include_directories(gen_programs PRIVATE ../emu/src)

set(PROGRAMS_DIR ${CMAKE_CURRENT_BINARY_DIR}/programs)
set(BLOCKS_DIR ${CMAKE_CURRENT_BINARY_DIR}/blocks)
set(tables sequences)
foreach(x 0 1 2 3 4 5 6 7 8 9 a b c d e f)
	list(APPEND tables opcodes_${x})
endforeach()
set(program_files)
foreach(t ${tables})
	list(APPEND program_files ${PROGRAMS_DIR}/${t}.txt)
endforeach()
add_custom_command(OUTPUT ${program_files}
	COMMAND ${CMAKE_COMMAND} -E make_directory ${PROGRAMS_DIR}
	COMMAND gen_programs ${PROGRAMS_DIR}
	DEPENDS gen_programs
	COMMENT "The translator test's programs")
set(block_files)
foreach(t ${tables})
	add_custom_command(OUTPUT ${BLOCKS_DIR}/${t}.cpp
		COMMAND ${CMAKE_COMMAND} -E make_directory ${BLOCKS_DIR}
		COMMAND sh2c ${PROGRAMS_DIR}/${t}.txt ${BLOCKS_DIR}/${t}.cpp ${t}
		DEPENDS sh2c ${PROGRAMS_DIR}/${t}.txt
		COMMENT "sh2c ${t}")
	list(APPEND block_files ${BLOCKS_DIR}/${t}.cpp)
endforeach()

# The translated blocks against the interpreter: the oracle's cases through them, every opcode, and the sequences.
add_executable(test_sh2_translated tests/translated.cpp ${block_files})
target_link_libraries(test_sh2_translated PRIVATE saturn_core)
# A table of 4,096 blocks (opcodes_X.cpp) passes the 65,279 sections of MSVC's default object format: error C1128 on
# opcodes_1.cpp, 29-11-2026 (#226). /bigobj lifts the limit; GCC and Clang have none.
if(MSVC)
	target_compile_options(test_sh2_translated PRIVATE /bigobj)
endif()
add_test(NAME sh2_translated COMMAND test_sh2_translated ${CMAKE_CURRENT_SOURCE_DIR}/../emu/tests/sh2/oracle-cases.txt ${PROGRAMS_DIR}/sequences.txt)
