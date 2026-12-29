# Name:         CMakeLists.txt (sdk/tests/asserts)
# Description:  The same program with the libraries' asserts in the three ways of saturn_add_disc's ASSERTS (#1149),
#               and the QUIET one again with a shape that a draw_list assert stops. asserts.py checks them.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

set(_font "${CMAKE_CURRENT_SOURCE_DIR}/../font_file")

foreach(_disc IN ITEMS words quiet none stop)
	if(_disc STREQUAL "stop")
		set(_way QUIET)
	else()
		string(TOUPPER "${_disc}" _way)
	endif()
	saturn_add_disc(asserts_${_disc}
		SOURCES main.c
		LIBRARIES layer2d
		ASSERTS ${_way}
		IP_TITLE "SATURN-FULLSET ASSERTS"
	)
	saturn_add_asset(asserts_${_disc} "${_font}/fonts/PixelOperator-24.bdf" FORMAT font
		CHARS "${_font}/bitmap/chars.txt" NAME font)
endforeach()
target_compile_definitions(asserts_stop PRIVATE ASSERTS_STOP)
