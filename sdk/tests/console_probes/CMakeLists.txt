# Name:         CMakeLists.txt
# Description:  The console probes: discs whose text screen answers what only a console can, for a photo. Each has its
#               _control disc, with its reading spoiled: console_probes.py runs both on the native emulator and the
#               control must not pass.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# console_probe(<name> SOURCES <file>... [LIBRARIES <library>...] [FILES <file>...] [PROFILE]): the disc and
# its control. FILES and PROFILE are saturn_add_disc's, PROFILE the profiling zones.
function(console_probe name)
	cmake_parse_arguments(PARSE_ARGV 1 _probe "PROFILE" "" "SOURCES;LIBRARIES;FILES")
	set(_profile)
	if(_probe_PROFILE)
		set(_profile PROFILE)
	endif()
	foreach(_disc IN ITEMS "${name}" "${name}_control")
		saturn_add_disc(${_disc}
			SOURCES ${_probe_SOURCES}
			LIBRARIES ${_probe_LIBRARIES}
			FILES ${_probe_FILES}
			${_profile}
			IP_TITLE "SATURN-FULLSET PROBE"
		)
		target_compile_options(${_disc} PRIVATE -Wall -Wextra -Werror)
	endforeach()
	target_compile_definitions(${name}_control PRIVATE CONTROL=1)
endfunction()

console_probe(dma_vdp2 SOURCES dma_vdp2.c)
console_probe(dma_vblank SOURCES dma_vblank.c)
console_probe(list_clear SOURCES list_clear.c)
console_probe(srca_align SOURCES srca_align.c)
console_probe(hires_clear SOURCES hires_clear.c)
console_probe(zone_cost PROFILE SOURCES zone_cost.c zone_cost_loops.sx ../frt_perf/loops.sx)

# blocking_read's file, 512 KB of letters. The same at every configure.
set(_read_file "${CMAKE_CURRENT_BINARY_DIR}/READ.BIN")
if(NOT EXISTS "${_read_file}")
	string(RANDOM LENGTH 524288 RANDOM_SEED 915 _text)
	file(WRITE "${_read_file}" "${_text}")
endif()
console_probe(blocking_read SOURCES blocking_read.c FILES "${_read_file}")

# boot_size's discs: <the program's KB>|<the data linked in, KB>|<its colour>|<the colour's name>. The biggest one has
# the control, the smallest program under its name.
foreach(_boot IN ITEMS "113|0|RGB1555(1,20,0,0)|red" "399|286|RGB1555(1,20,20,0)|yellow"
		"604|491|RGB1555(1,0,20,0)|green" "706|593|RGB1555(1,0,20,20)|cyan" "808|695|RGB1555(1,0,0,24)|blue"
		"911|798|RGB1555(1,20,0,20)|magenta" "911_control|798|RGB1555(1,20,0,20)|magenta")
	string(REPLACE "|" ";" _fields "${_boot}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _pad)
	list(GET _fields 2 _color)
	list(GET _fields 3 _color_name)
	string(REPLACE "_control" "" _kb "${_name}")
	saturn_add_disc(boot_size_${_name} SOURCES boot_size.c IP_TITLE "SATURN-FULLSET BOOT ${_kb} KB")
	target_compile_options(boot_size_${_name} PRIVATE -Wall -Wextra -Werror)
	target_compile_definitions(boot_size_${_name} PRIVATE BOOT_KB=${_kb} BOOT_PAD_KB=${_pad} "BOOT_COLOR=${_color}"
		"BOOT_COLOR_NAME=\"${_color_name}\"")
endforeach()
target_compile_definitions(boot_size_911_control PRIVATE CONTROL=1)

# blocking_read as it was before #963, for the console alone: a copy of cd-block_init.c that asks how many sectors are
# ready before each one. The native's drive is slower than the program and gives both the same time.
set(_cd_block_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus/scu/bus/a/cs2/cd-block")
set(_init_source "${_cd_block_dir}/cd-block_init.c")
file(READ "${_init_source}" _init)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_init_source}")
set(_known_line "(*ready)--;")
string(FIND "${_init}" "${_known_line}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "blocking_read_ask: ${_init_source} has no '${_known_line}' to change")
endif()
string(REPLACE "${_known_line}" "*ready = 0; /* blocking_read_ask: CMakeLists.txt */" _init "${_init}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cd_block_init_ask.c" CONTENT "${_init}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(blocking_read_ask
	SOURCES blocking_read.c "${CMAKE_CURRENT_BINARY_DIR}/cd_block_init_ask.c"
	FILES "${_read_file}"
	IP_TITLE "SATURN-FULLSET PROBE"
)
# The library's own headers, scu-internal.h among them
target_include_directories(blocking_read_ask PRIVATE "${_cd_block_dir}" "${_cd_block_dir}/../../../..")
target_compile_definitions(blocking_read_ask PRIVATE ASK_EACH=1)
