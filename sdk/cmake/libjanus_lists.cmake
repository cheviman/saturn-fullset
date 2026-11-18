# Name:         libjanus_lists.cmake
# Description:  Reads libjanus's build-files.mk as GNU make reads it: the lists the SDK's CMake build compiles and installs.
# Version:      0.1.0
# Created:      17-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

function(libjanus_read_lists file malloc_impl)
	if(NOT EXISTS "${file}")
		message(FATAL_ERROR "libjanus_read_lists: file not found: ${file}")
	endif()

	file(READ "${file}" _text)

	if(_text MATCHES ";")
		message(FATAL_ERROR "libjanus_read_lists: semicolon found in ${file}; entries must not contain ';'")
	endif()

	string(REPLACE "\r" "" _text "${_text}")
	string(REPLACE "\\" "@BS@" _text "${_text}")
	string(REPLACE "\n" ";" _lines "${_text}")

	set(_names "")
	set(_in_assignment FALSE)
	set(_current_name "")
	set(_in_conditional FALSE)

	foreach(_line IN LISTS _lines)
		string(STRIP "${_line}" _stripped)

		if(_stripped STREQUAL "")
			if(_in_assignment)
				set(_in_assignment FALSE)
			endif()
			continue()
		endif()

		if(_stripped MATCHES "^#")
			continue()
		endif()

		if(_stripped STREQUAL "endif")
			set(_in_conditional FALSE)
			continue()
		endif()

		if(_stripped MATCHES "^ifeq" OR _stripped MATCHES "^ifneq" OR _stripped MATCHES "^ifdef" OR _stripped MATCHES "^ifndef" OR _stripped MATCHES "^else")
			if(_stripped MATCHES "^ifeq" AND _stripped MATCHES "JANUS_OPTION_MALLOC_IMPL" AND _stripped MATCHES "tlsf")
				set(_in_conditional TRUE)
			else()
				message(FATAL_ERROR "libjanus_read_lists: unexpected conditional: ${_stripped}")
			endif()
			continue()
		endif()

		if(_in_conditional AND NOT malloc_impl STREQUAL "tlsf")
			continue()
		endif()

		if(_stripped MATCHES "@BS@$")
			set(_is_cont TRUE)
			string(REGEX REPLACE "@BS@$" "" _content "${_stripped}")
			string(STRIP "${_content}" _content)
		else()
			set(_is_cont FALSE)
			set(_content "${_stripped}")
		endif()

		# An assignment starts a list (:=) or adds to it (+=), and its value may begin on the same line,
		# or be the whole of it: libjanus writes `LIB_SRCS:= \` with the words below, the optional
		# libraries also `LIB_SRCS:= tga.c` and `LIB_SRCS:= huffman.c \` (#71). Make reads all three.
		if(NOT _in_assignment AND _content MATCHES "^([A-Za-z_][A-Za-z0-9_]*)[ \t]*(:=|\\+=)(.*)$")
			set(_current_name "${CMAKE_MATCH_1}")
			set(_operator "${CMAKE_MATCH_2}")
			set(_content "${CMAKE_MATCH_3}")
			if(_operator STREQUAL ":=")
				set(${_current_name} "")
			endif()
			if(NOT ";${_names};" MATCHES ";${_current_name};")
				list(APPEND _names "${_current_name}")
			endif()
			set(_in_assignment TRUE)
		endif()

		if(_in_assignment)
			# The value is words separated by blanks, as make splits it.
			string(REGEX MATCHALL "[^ \t]+" _words "${_content}")
			list(APPEND ${_current_name} ${_words})
			if(NOT _is_cont)
				set(_in_assignment FALSE)
			endif()
		endif()
	endforeach()

	set(LIBJANUS_LIB_SRCS "" PARENT_SCOPE)
	set(LIBJANUS_SUPPORT_SRCS "" PARENT_SCOPE)
	set(LIBJANUS_LDSCRIPTS "" PARENT_SCOPE)
	set(LIBJANUS_SPECS "" PARENT_SCOPE)
	set(LIBJANUS_INSTALL_HEADER_FILES "" PARENT_SCOPE)
	set(LIBJANUS_IP_FILES "" PARENT_SCOPE)

	if("LIB_SRCS" IN_LIST _names)
		set(LIBJANUS_LIB_SRCS "${LIB_SRCS}" PARENT_SCOPE)
	endif()
	if("SUPPORT_SRCS" IN_LIST _names)
		set(LIBJANUS_SUPPORT_SRCS "${SUPPORT_SRCS}" PARENT_SCOPE)
	endif()
	if("LDSCRIPTS" IN_LIST _names)
		set(LIBJANUS_LDSCRIPTS "${LDSCRIPTS}" PARENT_SCOPE)
	endif()
	if("SPECS" IN_LIST _names)
		set(LIBJANUS_SPECS "${SPECS}" PARENT_SCOPE)
	endif()
	if("INSTALL_HEADER_FILES" IN_LIST _names)
		set(LIBJANUS_INSTALL_HEADER_FILES "${INSTALL_HEADER_FILES}" PARENT_SCOPE)
	endif()
	# ip.sx and the blobs it pulls in, which libjanus's install puts in share/janus/ip (make-ip reads them there).
	if("IP_FILES" IN_LIST _names)
		set(LIBJANUS_IP_FILES "${IP_FILES}" PARENT_SCOPE)
	endif()
endfunction()
