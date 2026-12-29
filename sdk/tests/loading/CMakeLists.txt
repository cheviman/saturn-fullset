# Name:         CMakeLists.txt
# Description:  The loading screen's discs (#914): liblayer2d's loading.h moving a picture through blocking fs_load()s
#               (loading), the control where it isn't started (loading_still), the console's with rates a person can
#               judge (loading_console), and libgame2d's calls over it in both syncs with their control
#               (loading_game2d, _field, _still). And the fade's (#1187): loading_fade and its control,
#               loading_fade_still. sdk/tests/loading.py reads them.
# Version:      0.2.0
# Created:      24-12-2026
# Modified:     29-12-2026 (0.2.0: loading_fade and loading_fade_still, #1187)
# Author:       Sebastian Toyos

# The file the passes load: 614,400 letters at random (LT_FILE_BYTES), which the packer can't make much smaller, so
# the read is seconds long. The same at every configure.
set(_file "${CMAKE_CURRENT_BINARY_DIR}/LOAD.BIN")
file(STRINGS loading_test.h _bytes REGEX "define LT_FILE_BYTES")
string(REGEX MATCH "[0-9]+" _bytes "${_bytes}")
if(NOT EXISTS "${_file}")
	string(RANDOM LENGTH ${_bytes} RANDOM_SEED 914 _text)
	file(WRITE "${_file}" "${_text}")
endif()

foreach(_control IN ITEMS "loading|LOADING_STILL=0" "loading_still|LOADING_STILL=1" "loading_console|LOADING_CONSOLE=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES layer2d
		COMPRESSED "${_file}"
		IP_TITLE "SATURN-FULLSET LOADING"
	)
	target_compile_definitions(${_disc} PRIVATE ${_definition})
endforeach()

foreach(_control IN ITEMS "loading_fade|LOADING_STILL=0" "loading_fade_still|LOADING_STILL=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc}
		SOURCES fade.c
		LIBRARIES layer2d
		COMPRESSED "${_file}"
		IP_TITLE "SATURN-FULLSET LOADING"
	)
	target_compile_definitions(${_disc} PRIVATE ${_definition})
endforeach()

# libgame2d's need the 68k toolchain, as tests/game2d.
saturn_m68k_found(_m68k)
if(_m68k)
	foreach(_control IN ITEMS "loading_game2d|FIELD=0" "loading_game2d_field|FIELD=1" "loading_game2d_still|STILL=1")
		string(REPLACE "|" ";" _pair "${_control}")
		list(GET _pair 0 _disc)
		list(GET _pair 1 _definition)
		saturn_add_disc(${_disc}
			SOURCES game2d.c
			LIBRARIES game2d
			COMPRESSED "${_file}"
			IP_TITLE "SATURN-FULLSET LOADING"
		)
		target_compile_definitions(${_disc} PRIVATE ${_definition})
		saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/../game2d/mosaic_map.png" FORMAT tile8)
	endforeach()
endif()
