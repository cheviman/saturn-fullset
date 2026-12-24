# Name:         CMakeLists.txt
# Description:  libsgl's options in a model for the judge (#508, #259): one disc per option (light, depth, texture, and
#               mixed, other options together in each face) and each one's control, the same disc without them (main.c). The spec side builds main.c with
#               SGL and compares each disc with its own (spec/README.md, "Asking for a verdict").
# Version:      0.2.0
# Created:      07-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_cubes LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_option IN ITEMS "light:SGL_CUBES_LIGHT" "depth:SGL_CUBES_DEPTH" "texture:SGL_CUBES_TEXTURE"
		"mixed:SGL_CUBES_MIXED")
	string(REPLACE ":" ";" _pair "${_option}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _define)
	foreach(_kind IN ITEMS "" "_control")
		saturn_add_disc(sgl_cubes_${_name}${_kind}
			SOURCES main.c
			LIBRARIES sgl
			IP_TITLE "SATURN-FULLSET SGL CUBES"
		)
		target_compile_definitions(sgl_cubes_${_name}${_kind} PRIVATE SGL_CUBES_OPTION=${_define})
		if(_kind STREQUAL "_control")
			target_compile_definitions(sgl_cubes_${_name}${_kind} PRIVATE SGL_CUBES_CONTROL)
		endif()
	endforeach()
endforeach()
