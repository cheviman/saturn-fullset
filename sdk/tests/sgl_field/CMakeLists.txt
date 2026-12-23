# Name:         CMakeLists.txt
# Description:  A field's length by the sound's clock in the mode slInitSystem leaves (#269): sgl_field_224 and
#               sgl_field_704, for a console's screen, and sgl_field_control, 352 dots on the 320 family's clock.
#               sdk/tests/sgl_field.py builds and runs them.
# Version:      0.1.0
# Created:      23-12-2026
# Modified:     23-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_field LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS "224|TV_320x224" "704|TV_704x480" "control|TV_320x224")
	string(REPLACE "|" ";" _pair "${_disc}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _tv)
	saturn_add_disc(sgl_field_${_name}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL FIELD"
	)
	target_compile_options(sgl_field_${_name} PRIVATE -Werror)
	target_compile_definitions(sgl_field_${_name} PRIVATE SGL_FIELD_TV=${_tv} SGL_FIELD_NAME="${_name}")
endforeach()
target_compile_definitions(sgl_field_control PRIVATE SGL_FIELD_CONTROL)
