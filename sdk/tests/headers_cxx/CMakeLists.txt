# Name:         CMakeLists.txt
# Description:  Janus's headers compiled as C++ by the SDK's own build: janus.h and gamemath.h (#1065), then every
#               public header alone in C++14 and C++17 (#1151), and angle.h's constants in C (#1159); <math.h> in either
#               order, in C and C++, with no warning and M_PI and the others as double (#1171). Nothing is linked
#               or run: compiling is the check
# Version:      0.5.0
# Created:      26-12-2026
# Modified:     29-12-2026 (0.2.0: each public header alone, and the float.h and <math.h> orders, #1151;
#               -std after saturn_target_compile's -std=c++17, which was winning over CXX_STANDARD 20, #1151;
#               0.3.0: angle.c, #1159; 0.4.0: M_PI, #1171; 0.5.0: button_art.h, #1191)
# Author:       Sebastian Toyos

# -std goes after saturn_target_compile: it adds its own -std=c++17, and the last one is the one in effect.
function(_headers_cxx_library target standard)
	add_library(${target} OBJECT ${ARGN})
	saturn_target_compile(${target})
	target_compile_options(${target} PRIVATE -std=c++${standard})
	# The optional libraries' folders, as a program that names them gets them (saturn.cmake).
	foreach(_lib IN LISTS _libraries)
		target_compile_options(${target} PRIVATE "-idirafter${SATURN_JANUS_STAGE}/include/${_lib}")
	endforeach()
endfunction()

# What a program includes is what Janus stages in include/ (INSTALL_HEADER_FILES), by the path it includes it with:
# include/janus/ is on its -I, so <cpu/dmac.h> is janus/cpu/dmac.h.
get_property(_headers GLOBAL PROPERTY LIBJANUS_STAGED_HEADERS)
set(_libraries "")
set(_sources "")
set(_net_sources "")
foreach(_header IN LISTS _headers)
	file(RELATIVE_PATH _relative "${SATURN_JANUS_STAGE}/include" "${_header}")
	# The editor's two, which no program compiles.
	if(_relative STREQUAL "intellisense.h" OR _relative STREQUAL "janus-clangd.h")
		continue()
	endif()
	if(_relative MATCHES "^([^/]+)/" AND NOT CMAKE_MATCH_1 STREQUAL "janus" AND NOT CMAKE_MATCH_1 STREQUAL "sys")
		list(APPEND _libraries ${CMAKE_MATCH_1})
	endif()
	string(REGEX REPLACE "^janus/" "" _relative "${_relative}")
	string(MAKE_C_IDENTIFIER "${_relative}" _name)
	set(_source "${CMAKE_CURRENT_BINARY_DIR}/${_name}.cpp")
	file(CONFIGURE OUTPUT "${_source}" CONTENT "#include <${_relative}>\n" NEWLINE_STYLE UNIX)
	if(_relative MATCHES "^net/")
		list(APPEND _net_sources "${_source}")
	else()
		list(APPEND _sources "${_source}")
	endif()
endforeach()
# libnet's <arpa/inet.h> is picolibc's name too: its folder is -I for its own headers alone (#47).
list(REMOVE_DUPLICATES _libraries)
list(REMOVE_ITEM _libraries net)

# float.h declares fmod and fmodf, <math.h>'s names: with and without <math.h> or <cmath>, in either order (#1151).
# <math.h> defines M_PI and seven more, which gamemath/defs.h does too: no warning, and double in either order (#1171).
set(_math_constants M_PI M_PI_2 M_PI_4 M_1_PI M_2_PI M_2_SQRTPI M_SQRT2 M_SQRT1_2)
set(_c_sources "")
foreach(_header IN ITEMS gamemath mic3d)
	foreach(_math IN ITEMS math.h cmath)
		string(MAKE_C_IDENTIFIER "${_header}_${_math}" _name)
		foreach(_order IN ITEMS before after)
			if(_order STREQUAL "before")
				set(_content "#include <${_math}>\n#include <${_header}.h>\n")
			else()
				set(_content "#include <${_header}.h>\n#include <${_math}>\n")
			endif()
			# The one that calls them, so a redeclaration that shows only on use shows too.
			string(APPEND _content "\nfloat\n${_name}_${_order}(float x)\n{\n\treturn fmodf(x, 3.0f) + (float)fmod((double)x, 5.0);\n}\n")
			set(_source "${CMAKE_CURRENT_BINARY_DIR}/${_name}_${_order}.cpp")
			foreach(_constant IN LISTS _math_constants)
				string(APPEND _content "static_assert(sizeof(${_constant}) == sizeof(double), \"${_constant}\");\n")
			endforeach()
			file(CONFIGURE OUTPUT "${_source}" CONTENT "${_content}" NEWLINE_STYLE UNIX)
			set_source_files_properties("${_source}" PROPERTIES COMPILE_OPTIONS -Werror)
			list(APPEND _sources "${_source}")
			if(_math STREQUAL "math.h" AND _header STREQUAL "gamemath")
				# The same in C, whose static assertion is _Static_assert.
				string(REPLACE "static_assert(" "_Static_assert(" _content "${_content}")
				set(_source "${CMAKE_CURRENT_BINARY_DIR}/${_name}_${_order}.c")
				file(CONFIGURE OUTPUT "${_source}" CONTENT "${_content}" NEWLINE_STYLE UNIX)
				set_source_files_properties("${_source}" PROPERTIES COMPILE_OPTIONS -Werror)
				list(APPEND _c_sources "${_source}")
			endif()
		endforeach()
	endforeach()
endforeach()

# The art's header, which isn't staged: saturn_add_button_art adds its folder to the program's (#1191).
set(_source "${CMAKE_CURRENT_BINARY_DIR}/button_art.cpp")
file(CONFIGURE OUTPUT "${_source}" CONTENT "#include <button_art.h>\n" NEWLINE_STYLE UNIX)
list(APPEND _sources "${_source}")

foreach(_standard IN ITEMS 14 17)
	_headers_cxx_library(headers_cxx${_standard}_each ${_standard} ${_sources})
	target_include_directories(headers_cxx${_standard}_each PRIVATE "${SATURN_BUTTON_ART_DIR}")
	_headers_cxx_library(headers_cxx${_standard}_net ${_standard} ${_net_sources})
	target_include_directories(headers_cxx${_standard}_net BEFORE PRIVATE "${SATURN_JANUS_STAGE}/include/net")
	# The macros, which show a fault only where they are written (#1151).
	_headers_cxx_library(headers_cxx${_standard}_use ${_standard} use.cpp)
endforeach()

foreach(_standard IN ITEMS 17 20)
	_headers_cxx_library(headers_cxx${_standard} ${_standard} headers.cpp)
endforeach()

# angle.h's constants as a C program writes them, in static initializers (#1159). An overflow there is a warning alone.
add_library(headers_c_angle OBJECT angle.c)
saturn_target_compile(headers_c_angle)
target_compile_options(headers_c_angle PRIVATE -Werror=overflow)
add_library(headers_c_math OBJECT ${_c_sources})
saturn_target_compile(headers_c_math)
