# Name:         CMakeLists.txt
# Description:  libsgl's base state test (#18, #255): one disc for each mode spec/sgl/system.md measured whole
#               (TV_320x224, 320x240, 320x256 and 704x480, slInitSystem's first argument by system.md's bits),
#               two that stop before it, for what the BIOS left, and one that reads the start's registers (#269);
#               sgl_system.py builds this project, dumps each disc at frame 1200 and compares it with system.md
#               and with the two. fill fills VDP1's command tables with a mark first (#319).
# Version:      0.3.0
# Created:      28-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_system LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# pre: the same program stopped at main, before slInitSystem (SGL_SYSTEM_PRE), system.md's run pre224: what the
# BIOS and the start left. The modes keep it everywhere slInitSystem doesn't write (#269).
# start: SR, GBR and a thread-local variable as main sees them (SGL_SYSTEM_START, main.c), against system.md's
# "What SGL's start does before main" (#260).
# fill: TV_320x224 with VDP1's four command tables filled with a mark before slInitSystem (SGL_SYSTEM_FILL): the
# words it doesn't write keep the mark (#319).
foreach(_mode IN ITEMS "224:0x0000" "240:0x0001" "256:0x0002" "704:0x001D" "pre:0x0000" "start:0x0000" "fill:0x0000")
	string(REPLACE ":" ";" _pair "${_mode}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _tv)
	saturn_add_disc(sgl_system_${_name}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL SYSTEM"
	)
	target_compile_definitions(sgl_system_${_name} PRIVATE SGL_SYSTEM_TV=${_tv})
	if(_name STREQUAL "pre")
		target_compile_definitions(sgl_system_${_name} PRIVATE SGL_SYSTEM_PRE)
	elseif(_name STREQUAL "start")
		target_compile_definitions(sgl_system_${_name} PRIVATE SGL_SYSTEM_START)
	elseif(_name STREQUAL "fill")
		target_compile_definitions(sgl_system_${_name} PRIVATE SGL_SYSTEM_FILL)
	endif()
endforeach()

# bios: no start file, no Janus, no libsgl (pre.sx), only janus.specs' compile and janus.x, whose start files and
# libraries are empty. Its dump is what the BIOS left at the program's first instruction, so pre's equals it
# where the start clears nothing; on the same IP as the others, since the BIOS's leftovers follow it (#260).
saturn_add_disc(sgl_system_bios
	SOURCES pre.sx
	SPECS janus.specs
	IP_TITLE "SATURN-FULLSET SGL SYSTEM"
)
