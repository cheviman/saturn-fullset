# Name:         CMakeLists.txt
# Description:  The disc maker of its own test (#1099): the program, and one that draws its window's states to pictures.
#               tools/tests/disc_maker_test.py writes inputs.h into MAKER_TEST_DATA and builds it.
# Version:      0.1.0
# Created:      27-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(disc_maker_test LANGUAGES C)

set(MAKER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../maker" CACHE PATH "The disc maker's sources")
include("${MAKER_DIR}/disc_maker.cmake")

# What is ours compiles with no warning; SDL is built apart, with its own.
if(MSVC)
	set(WARNINGS /W4 /WX)
else()
	set(WARNINGS -Wall -Wextra -Werror)
endif()

disc_maker_add(maker NAME "Test Saturn" LIST player_files.txt SOURCES maker.c)
target_include_directories(maker PRIVATE "${MAKER_TEST_DATA}")
target_compile_options(maker PRIVATE ${WARNINGS})

if(TARGET SDL3::SDL3-static)
	disc_maker_add(states LIST player_files.txt SOURCES maker.c)
	target_include_directories(states PRIVATE "${MAKER_TEST_DATA}")
	target_compile_options(states PRIVATE ${WARNINGS})
	# (states.c has window.c inside, and a main of its own)
	get_target_property(sources states SOURCES)
	list(FILTER sources EXCLUDE REGEX "maker/(window|main)\\.c$")
	set_target_properties(states PROPERTIES SOURCES "${sources};${CMAKE_CURRENT_SOURCE_DIR}/states.c")
endif()
