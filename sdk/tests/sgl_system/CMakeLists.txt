# Name:         CMakeLists.txt
# Description:  libsgl's base state test (#18, #255): one disc for each mode spec/sgl/system.md measured whole
#               (TV_320x224, 320x240, 320x256 and 704x480, slInitSystem's first argument by system.md's bits);
#               sgl_system.py builds this project, dumps each disc at frame 1200 and compares it with system.md.
# Version:      0.1.0
# Created:      28-11-2026
# Modified:     28-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_system LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_mode IN ITEMS "224:0x0000" "240:0x0001" "256:0x0002" "704:0x001D")
	string(REPLACE ":" ";" _pair "${_mode}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _tv)
	saturn_add_disc(sgl_system_${_name}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL SYSTEM"
	)
	target_compile_definitions(sgl_system_${_name} PRIVATE SGL_SYSTEM_TV=${_tv})
endforeach()
