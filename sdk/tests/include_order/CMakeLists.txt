# Name:         CMakeLists.txt
# Description:  A program's own headers come before those of the libraries it links (#669): include_order.py builds
#               these programs. `own` links mic3d, layer2d and sgl and adds a folder with its own types.h, config.h
#               and text.h, names libmic3d and liblayer2d also have; `sgl_own`, on libsgl alone, does the same;
#               `library` adds no folder, and its <text.h> is liblayer2d's, as text.h's own example includes it.
#               INCLUDE_ORDER_CONTROL ON puts the libraries' folders first on own's path, as saturn.cmake did
#               before #669: own must then fail to compile.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(include_order LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
option(INCLUDE_ORDER_CONTROL "The libraries' folders first, as before #669" OFF)

add_subdirectory("${SATURN_SDK}" sdk)

# A program has no IP.BIN to name the stacks' symbols, so it gives them (saturn.cmake, saturn_add_program):
# saturn_add_disc's defaults.
set(_stacks
	-Wl,--defsym=___master_stack=0x06004000
	-Wl,--defsym=___slave_stack=0x06001E00
	-Wl,--defsym=___master_stack_end=0x06001E00
	-Wl,--defsym=___slave_stack_end=0x06000E00)

saturn_add_program(own SOURCES main.c LIBRARIES mic3d layer2d sgl)
target_include_directories(own PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/own")
target_link_options(own PRIVATE ${_stacks})

saturn_add_program(sgl_own SOURCES main.c LIBRARIES sgl)
target_include_directories(sgl_own PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/own")
target_link_options(sgl_own PRIVATE ${_stacks})

saturn_add_program(library SOURCES library.c LIBRARIES layer2d)
target_link_options(library PRIVATE ${_stacks})

if(INCLUDE_ORDER_CONTROL)
	# The -idirafter folders as -I before the program's own. Adding the -I alone changes nothing: GCC drops an -I
	# that is also a system folder, and -idirafter's are.
	get_target_property(_options own COMPILE_OPTIONS)
	set(_first ${_options})
	list(FILTER _first INCLUDE REGEX "^-idirafter")
	list(TRANSFORM _first REPLACE "^-idirafter" "")
	list(FILTER _options EXCLUDE REGEX "^-idirafter")
	set_target_properties(own PROPERTIES COMPILE_OPTIONS "${_options}")
	target_include_directories(own BEFORE PRIVATE ${_first})
endif()
