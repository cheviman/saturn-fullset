# Name:         CMakeLists.txt
# Description:  libsgl's events and work memory test (#16): one disc for each scenario of spec/sgl/event.md's records
#               (s0, s0_nofill and s1 to s17); sgl_events.py builds this project, runs each disc with --sci-out and
#               --dump, makes the control from the s2 disc, and compares the lines with event.md. The open disc
#               (#402) makes each part of spec/sgl/records/event_open.txt again with libsgl, and its control links
#               a copy of event.c that gives an event back with the old count rule, which must fail.
# Version:      0.5.0
# Created:      29-11-2026
# Modified:     05-12-2026 (0.3.0: s9's two controls, plain link stores and the crash screen asked for, #364)
#               07-12-2026 (0.4.0: sgl_events_s2_services, the on-chip vectors' control, #504)
#               08-12-2026 (0.5.0: sgl_events_s9_sound and its control in place of sgl_events_s9_plain, #364)
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_events LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# s0_nofill: s0 without the A5 pattern (event.md, "What slInitSystem and the frames leave in the lists").
set(_scenarios "s0_nofill:0:0")
foreach(_n RANGE 0 17)
	list(APPEND _scenarios "s${_n}:${_n}:1")
endforeach()

foreach(_scenario IN LISTS _scenarios)
	string(REPLACE ":" ";" _fields "${_scenario}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _number)
	list(GET _fields 2 _fill)
	saturn_add_disc(sgl_events_${_name}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL EVENTS"
	)
	target_compile_definitions(sgl_events_${_name} PRIVATE TEST_SCENARIO=${_number} TEST_SCENARIO_FILL=${_fill})
endforeach()

# The open disc (#402): open.c makes each part of records/event_open.txt again and prints what the record's probe
# printed. It places libsgl's four event arrays itself, laid out as the record's probe had them, so it builds
# workarea.c in from libsgl's sources (SGL_WORK_EVENT_LISTS_OWN), and it names the arrays from assembly, so it is
# built without LTO, where the assembler sees its block by its name.
set(_libsgl "${SATURN_SDK}/janus/libsgl")
set_source_files_properties(open.c PROPERTIES COMPILE_OPTIONS "-fno-lto")

saturn_add_disc(sgl_events_open
	SOURCES open.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL EVENTS"
)
target_include_directories(sgl_events_open PRIVATE "${_libsgl}")

# The open disc's control (#402): event.c with an event given back at RemainEvent[EventCount], the whole count,
# as it was before #331's answers, in place of its low byte's place. The copy is made from event.c at configure
# time, linked in place of the library's, and an event.c without that line stops the configure: the control
# follows the real code, as mic3d_dual_stale's does.
set(_event_source "${_libsgl}/event.c")
set(_event_give "RemainEvent[EventCount & SGL_EVENT_GIVE_MASK] = event;")
file(READ "${_event_source}" _event)
string(FIND "${_event}" "${_event_give}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "sgl_events_open_control: ${_event_source} has no '${_event_give}' to change")
endif()
string(REPLACE "${_event_give}" "RemainEvent[EventCount] = event; /* sgl_events_open_control: the old rule */"
	_event "${_event}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_event_source}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/event_old_count.c" CONTENT "${_event}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(sgl_events_open_control
	SOURCES open.c "${CMAKE_CURRENT_BINARY_DIR}/event_old_count.c"
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL EVENTS"
)
target_include_directories(sgl_events_open_control PRIVATE "${_libsgl}")

# slCloseEvent's guard (#364, main.c 0.5.0). sgl_events_s9_sound: s9 with the entry's links one byte past two
# longwords of sound RAM, where the console showed a second write going out; the second link write must not.
# sgl_events_s9_sound_plain: the same with event.c's two link writes as plain C stores, as before #364, which the
# compiler is free to put in a delay slot: the second one must go out and fail the check. The copy is made the same
# way as the open disc's control's. (Until the native followed the console's 101 partition, s9's own run was the
# check and sgl_events_s9_plain its control: s9's writes now reach no memory, so it can't tell.)
saturn_add_disc(sgl_events_s9_sound
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL EVENTS"
)
target_compile_definitions(sgl_events_s9_sound PRIVATE TEST_SCENARIO=9 TEST_SCENARIO_FILL=1 TEST_S9_SOUND=1)

file(READ "${_event_source}" _event_plain)
foreach(_link "before->next = next" "next->before = before")
	string(REPLACE " = " ";" _sides "${_link}")
	list(GET _sides 0 _field)
	list(GET _sides 1 _value)
	set(_call "_sgl_link_write(&${_field}, ${_value});")
	string(FIND "${_event_plain}" "${_call}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "sgl_events_s9_sound_plain: ${_event_source} has no '${_call}' to change")
	endif()
	string(REPLACE "${_call}" "${_link}; /* sgl_events_s9_sound_plain: a plain store */" _event_plain
		"${_event_plain}")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/event_plain_links.c" CONTENT "${_event_plain}" @ONLY
	NEWLINE_STYLE UNIX)
saturn_add_disc(sgl_events_s9_sound_plain
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/event_plain_links.c"
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL EVENTS"
)
target_include_directories(sgl_events_s9_sound_plain PRIVATE "${_libsgl}")
target_compile_definitions(sgl_events_s9_sound_plain PRIVATE TEST_SCENARIO=9 TEST_SCENARIO_FILL=1 TEST_S9_SOUND=1)

# sgl_events_s9_crash: s9 with Janus's crash screen asked for before slInitSystem (libsgl.h): the vector table
# changes, which system.md says SGL doesn't do, and its line must fail.
saturn_add_disc(sgl_events_s9_crash
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL EVENTS"
)
target_compile_definitions(sgl_events_s9_crash PRIVATE TEST_SCENARIO=9 TEST_SCENARIO_FILL=1 TEST_CRASH_SCREEN=1)

# sgl_events_s2_services (#504): s2 with each of Janus's services that runs on an on-chip interrupt of the master asked
# for right after slInitSystem (main.c 0.4.0): the 11 vectors Janus's start wrote itself before #504, which system.md
# says SGL doesn't change, so its vectors line must list them and fail the "none" the scenarios give.
saturn_add_disc(sgl_events_s2_services
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL EVENTS"
)
target_compile_definitions(sgl_events_s2_services PRIVATE TEST_SCENARIO=2 TEST_SCENARIO_FILL=1 TEST_JANUS_SERVICES=1)
