# Name:         CMakeLists.txt
# Description:  libsgl's base state test (#18, #255): one disc for each mode spec/sgl/system.md measured whole
#               (TV_320x224, 320x240, 320x256 and 704x480, slInitSystem's first argument by system.md's bits),
#               two that stop before it, for what the BIOS left, and one that reads the start's registers (#269);
#               sgl_system.py builds this project, dumps each disc at frame 1380 and compares it with system.md
#               and with the two. fill fills VDP1's command tables with a mark first (#319). SGL_SYSTEM_CONTROL
#               builds them as one of the controls: of libsgl's cells (#362), of the command tables (#319) or of
#               the clock change's order (#514).
# Version:      0.11.1
# Created:      28-11-2026
# Modified:     29-12-2026 (0.11.1: libjanus/scu for the scu-internal.h of the system.c copied, #1154),
#               25-12-2026 (0.11.0: the intf_early and intf_pass controls, intf_ist gone, #1045),
#               24-12-2026 (0.10.0: the smpc control, #486),
#               16-12-2026 (0.9.1: frames counted from power on with the console drive's boot, #832),
#               07-12-2026 (0.7.0: the order control, #514)
#               08-12-2026 (0.8.0: slIntFunction's discs from records/intf.txt and their two controls, #547)
#               14-12-2026 (0.9.0: the tvmd control, #568; the intback control, #486, #561)
#               09-12-2026 (0.8.1: the intf controls over the frame's options and slIntFunction's adapter, #582)
#               09-12-2026 (0.8.2: the twice control's include is Janus's cell set, #584)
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
# The controls of libsgl's cells (#362), each of which sgl_system.py must fail: twice puts a second copy of the
# block in the program (SGL_SYSTEM_CONTROL_TWICE, main.c), empty clears the region at 0x25E60040 after slInitSystem
# (SGL_SYSTEM_CONTROL_EMPTY). The control of the command tables (#319): whole writes after slInitSystem every table
# word libsgl leaves (SGL_SYSTEM_CONTROL_WHOLE, main.c), word one word more than system.md's (SGL_SYSTEM_CONTROL_WORD,
# #350). Empty, the default, is the test itself.
set(SGL_SYSTEM_CONTROL "" CACHE STRING
	"a control: twice, empty (#362), whole, word (#319), order (#514), tvmd (#568), intback, smpc (#486), intf_once, intf_null (#547), intf_early, intf_pass (#1045), or nothing")
if(SGL_SYSTEM_CONTROL MATCHES "^intf_")
	# slIntFunction's controls change only the intf discs, below.
	set(_control "")
elseif(SGL_SYSTEM_CONTROL STREQUAL "twice")
	set(_control SGL_SYSTEM_CONTROL_TWICE)
elseif(SGL_SYSTEM_CONTROL STREQUAL "empty")
	set(_control SGL_SYSTEM_CONTROL_EMPTY)
elseif(SGL_SYSTEM_CONTROL STREQUAL "whole")
	set(_control SGL_SYSTEM_CONTROL_WHOLE)
elseif(SGL_SYSTEM_CONTROL STREQUAL "word")
	set(_control SGL_SYSTEM_CONTROL_WORD)
elseif(SGL_SYSTEM_CONTROL STREQUAL "order")
	set(_control SGL_SYSTEM_CONTROL_ORDER)
elseif(SGL_SYSTEM_CONTROL STREQUAL "tvmd")
	set(_control SGL_SYSTEM_CONTROL_TVMD)
elseif(SGL_SYSTEM_CONTROL STREQUAL "intback")
	set(_control SGL_SYSTEM_CONTROL_INTBACK)
elseif(SGL_SYSTEM_CONTROL STREQUAL "smpc")
	set(_control SGL_SYSTEM_CONTROL_SMPC)
elseif(SGL_SYSTEM_CONTROL STREQUAL "")
	set(_control "")
else()
	message(FATAL_ERROR "SGL_SYSTEM_CONTROL: twice, empty, whole, word, order, tvmd, intback, smpc, intf_once, intf_null, intf_early, intf_pass or nothing, not "
		"'${SGL_SYSTEM_CONTROL}'")
endif()

# slIntFunction (#547, intf.c): records/intf.txt's runs, a disc each (sgl_system_intf_0 and on), built when
# sgl_system.py gives the folder of the header it writes from the record (SGL_SYSTEM_INTF_DIR) and how many runs it
# has (SGL_SYSTEM_INTF_RUNS). Its controls link a copy of libsgl's system.c changed at configure time, as
# sgl_list_late's are (a system.c without the text stops the configure): intf_once calls the function once less (not
# the first time), intf_null still calls the last one after slIntFunction(NULL), intf_early doesn't clear the one given
# before slInitSystem, intf_pass doesn't let a V-blank-out that came during the function through at its end (#1045).
# All four must fail.
set(SGL_SYSTEM_INTF_DIR "" CACHE PATH "the folder of sgl_system.py's intf_runs.h, or nothing")
set(SGL_SYSTEM_INTF_RUNS "0" CACHE STRING "how many runs intf_runs.h has")
if(SGL_SYSTEM_INTF_DIR)
	set(_libsgl "${SATURN_SDK}/janus/libsgl")
	set(_intf_system "")
	if(SGL_SYSTEM_CONTROL MATCHES "^intf_")
		set(_intf_once_from "\t_sgl_int_function();\n")
		set(_intf_once_to
			"\tstatic uint32_t _sgl_intf_calls; /* intf_once */\n\n\tif (_sgl_intf_calls++ != 0) {\n\t\t_sgl_int_function();\n\t}\n")
		set(_intf_null_from
			"\t_sgl_int_function = function;\n\tvdp_frame_after_set(&_sgl_frame, (function != NULL) ? _sgl_int_function_call : NULL, NULL);\n")
		set(_intf_null_to
			"\tif (function != NULL) { /* intf_null */\n\t\t_sgl_int_function = function;\n\t\tvdp_frame_after_set(&_sgl_frame, _sgl_int_function_call, NULL);\n\t}\n")
		# The frame's options are set again by slInitSystem, so the function has to be given back after them.
		set(_intf_early_from "\tslIntFunction(NULL);\n\n")
		set(_intf_early_to "\tvoid (* const early)(void) = _sgl_int_function; /* intf_early */\n\n")
		set(_intf_early_then_from "\tsmpc_peripheral_intback_set(&_sgl_intback);\n")
		set(_intf_early_then_to "\tslIntFunction(early);\n")
		set(_intf_pass_from "\t_sgl_frame.after_pass = SGL_INTF_PASS;\n")
		set(_intf_pass_to "\t_sgl_frame.after_pass = SCU_IC_MASK_NONE; /* intf_pass */\n")
		file(READ "${_libsgl}/system.c" _changed)
		foreach(_part IN ITEMS "${SGL_SYSTEM_CONTROL}" "${SGL_SYSTEM_CONTROL}_then")
			if(NOT DEFINED _${_part}_from)
				continue()
			endif()
			string(FIND "${_changed}" "${_${_part}_from}" _at)
			if(_at EQUAL -1)
				message(FATAL_ERROR "${_part}: ${_libsgl}/system.c has no text to change")
			endif()
			string(REPLACE "${_${_part}_from}" "${_${_part}_to}" _changed "${_changed}")
		endforeach()
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_libsgl}/system.c")
		# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
		set(_intf_system "${CMAKE_CURRENT_BINARY_DIR}/system_${SGL_SYSTEM_CONTROL}.c")
		file(CONFIGURE OUTPUT "${_intf_system}" CONTENT "${_changed}" @ONLY NEWLINE_STYLE UNIX)
	endif()
	math(EXPR _intf_last "${SGL_SYSTEM_INTF_RUNS} - 1")
	foreach(_k RANGE ${_intf_last})
		saturn_add_disc(sgl_system_intf_${_k}
			SOURCES intf.c ${_intf_system}
			LIBRARIES sgl
			IP_TITLE "SATURN-FULLSET SGL SYSTEM"
		)
		target_compile_definitions(sgl_system_intf_${_k} PRIVATE INTF_RUN=${_k})
		target_include_directories(sgl_system_intf_${_k} PRIVATE "${SGL_SYSTEM_INTF_DIR}")
		if(_intf_system)
			target_include_directories(sgl_system_intf_${_k} PRIVATE "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
		endif()
	endforeach()
endif()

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
	if(_control)
		target_compile_definitions(sgl_system_${_name} PRIVATE ${_control})
		# The twice control includes Janus's first-state-cells.inc, the block's one copy in the program, a second
		# time (#584).
		target_include_directories(sgl_system_${_name} PRIVATE "${SATURN_SDK}/janus/libjanus/kernel/sys")
	endif()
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
