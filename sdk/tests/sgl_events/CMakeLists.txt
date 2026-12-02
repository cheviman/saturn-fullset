# Name:         CMakeLists.txt
# Description:  libsgl's events and work memory test (#16): one disc for each scenario of spec/sgl/event.md's records
#               (s0, s0_nofill and s1 to s17); sgl_events.py builds this project, runs each disc with --sci-out and
#               --dump, makes the control from the s2 disc, and compares the lines with event.md. The open disc
#               (#402) makes each part of spec/sgl/records/event_open.txt again with libsgl, and its control links
#               a copy of event.c that gives an event back with the old count rule, which must fail.
# Version:      0.2.0
# Created:      29-11-2026
# Modified:     02-12-2026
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
