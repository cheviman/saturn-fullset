# Name:         CMakeLists.txt
# Description:  libsgl's base state test (#18, #255): one disc for each mode spec/sgl/system.md measured whole
#               (TV_320x224, 320x240, 320x256 and 704x480, slInitSystem's first argument by system.md's bits),
#               and two that stop before it, for what the BIOS left (#269); sgl_system.py builds this project,
#               dumps each disc at frame 1200 and compares it with system.md and with the two.
# Version:      0.2.0
# Created:      28-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos
#
# SGL_SYSTEM_IP_BIN: the IP.BIN the reference's discs boot with (SaturnRingLib's, #260), a file outside the
# repository. The BIOS's boot follows the IP (system.md, "SaturnRingLib's IP.BIN and Janus's IP": the start
# frame and what it leaves in VDP1 VRAM, color RAM and sound RAM), so a disc meant to give the reference's frames
# boots with it (#269). Empty: Janus's IP, as every disc.

cmake_minimum_required(VERSION 3.21)
project(sgl_system LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(SGL_SYSTEM_IP_BIN "" CACHE FILEPATH "the reference's IP.BIN (outside the repository): the discs boot with it (#269)")
set(_ip "")
if(SGL_SYSTEM_IP_BIN)
	set(_ip IP_BIN "${SGL_SYSTEM_IP_BIN}")
endif()

# pre: the same program stopped at main, before slInitSystem (SGL_SYSTEM_PRE), system.md's run pre224: what the
# BIOS and the start left. The modes keep it everywhere slInitSystem doesn't write (#269).
foreach(_mode IN ITEMS "224:0x0000" "240:0x0001" "256:0x0002" "704:0x001D" "pre:0x0000")
	string(REPLACE ":" ";" _pair "${_mode}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _tv)
	saturn_add_disc(sgl_system_${_name}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL SYSTEM"
		${_ip}
	)
	target_compile_definitions(sgl_system_${_name} PRIVATE SGL_SYSTEM_TV=${_tv})
	if(_name STREQUAL "pre")
		target_compile_definitions(sgl_system_${_name} PRIVATE SGL_SYSTEM_PRE)
	endif()
endforeach()

# bios: no start file, no Janus, no libsgl (pre.sx), only janus.specs' compile and janus.x, whose start files and
# libraries are empty. Its dump is what the BIOS left at the program's first instruction, so pre's equals it
# where the start clears nothing; on the same IP as the others, since the BIOS's leftovers follow it (#260).
saturn_add_disc(sgl_system_bios
	SOURCES pre.sx
	SPECS janus.specs
	IP_TITLE "SATURN-FULLSET SGL SYSTEM"
	${_ip}
)
