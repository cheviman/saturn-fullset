# Name:         saturn_make_ip.cmake
# Description:  Fills in libyaul's ip.sx as libyaul's make-ip does (its awk script), with no shell.
#               Run by saturn_add_disc with cmake -P.
# Version:      0.1.0
# Created:      17-11-2026
# Modified:     17-11-2026
# Author:       Sebastian Toyos

# In:  IP_SX_IN, IP_SX_OUT, FIRST_READ_BINARY, IP_VERSION, IP_RELEASE_DATE, IP_AREAS, IP_PERIPHERALS,
#      IP_TITLE, IP_MASTER_STACK_ADDR, IP_SLAVE_STACK_ADDR, IP_1ST_READ_ADDR, IP_1ST_READ_SIZE.
# The values go into the text the same as make-ip puts them: the version, the date and the addresses
# verbatim, the areas and the peripherals padded or cut to their field. The goal is the same IP.BIN
# as libyaul's, byte for byte.

foreach(_var IN ITEMS IP_SX_IN IP_SX_OUT FIRST_READ_BINARY IP_VERSION IP_RELEASE_DATE IP_AREAS
		IP_PERIPHERALS IP_MASTER_STACK_ADDR IP_SLAVE_STACK_ADDR IP_1ST_READ_ADDR IP_1ST_READ_SIZE)
	if(NOT DEFINED ${_var})
		message(FATAL_ERROR "saturn_make_ip.cmake: ${_var} is not set")
	endif()
endforeach()

# printf "%-N.Ns": cut to N, then pad with spaces to N.
function(_saturn_field text width out)
	string(SUBSTRING "${text}" 0 ${width} text)
	string(LENGTH "${text}" len)
	while(len LESS width)
		string(APPEND text " ")
		math(EXPR len "${len} + 1")
	endwhile()
	set(${out} "${text}" PARENT_SCOPE)
endfunction()

# A quote or a backslash would end the .ascii string early or escape a character: make-ip lets them
# through and the assembler fails or the field shifts; here they are refused.
foreach(_var IN ITEMS IP_VERSION IP_RELEASE_DATE IP_AREAS IP_PERIPHERALS IP_TITLE)
	if("${${_var}}" MATCHES "[\"\\\\]")
		message(FATAL_ERROR "saturn_make_ip.cmake: ${_var} can't hold a quote or a backslash: ${${_var}}")
	endif()
endforeach()

# make-ip: only a negative size is replaced, by the binary's size, never under 0x00020000 ("As
# reported by hitomi2500, there is a minimum size required when 1st read size is specified").
set(_size "${IP_1ST_READ_SIZE}")
math(EXPR _size_value "${IP_1ST_READ_SIZE}")
if(_size_value LESS 0)
	file(SIZE "${FIRST_READ_BINARY}" _size)
	if(_size LESS 131072)
		set(_size 131072)
	endif()
endif()

_saturn_field("${IP_AREAS}" 10 _areas)
_saturn_field("${IP_PERIPHERALS}" 16 _peripherals)

# The title: control characters (tab, CR, VT, LF, FF) removed, cut to 112 characters (the field,
# ip.sx: "must be padded to 112 bytes"), then seven lines of 16. make-ip cuts it with awk's
# substr(s, 0, 112), which gawk runs as 112 characters (measured 17-11-2026 by sdk/tests/make_ip.py
# against libyaul's own awk program).
# CMake strings have no \v or \f escape: the class is built from the codes (9 tab, 13 CR, 11 VT,
# 10 LF, 12 FF), the same set as make-ip's gsub(/[\t\r\v\n\f]/, "", s).
string(ASCII 9 13 11 10 12 _control)
string(REGEX REPLACE "[${_control}]" "" _title "${IP_TITLE}")
string(SUBSTRING "${_title}" 0 112 _title)
set(_title_lines "")
foreach(_line RANGE 0 6)
	math(EXPR _start "${_line} * 16")
	string(LENGTH "${_title}" _len)
	if(_start LESS _len)
		string(SUBSTRING "${_title}" ${_start} 16 _chunk)
	else()
		set(_chunk "")
	endif()
	_saturn_field("${_chunk}" 16 _chunk)
	if(_line GREATER 0)
		string(APPEND _title_lines "\n")
	endif()
	string(APPEND _title_lines ".ascii \"${_chunk}\"")
endforeach()

file(READ "${IP_SX_IN}" _sx)
foreach(_pair IN ITEMS
		"\"$VERSION\"|\"${IP_VERSION}\""
		"\"$RELEASE_DATE\"|\"${IP_RELEASE_DATE}\""
		"\"$AREAS\"|\"${_areas}\""
		"\"$PERIPHERALS\"|\"${_peripherals}\""
		"$MASTER_STACK_ADDR|${IP_MASTER_STACK_ADDR}"
		"$SLAVE_STACK_ADDR|${IP_SLAVE_STACK_ADDR}"
		"$1ST_READ_ADDR|${IP_1ST_READ_ADDR}"
		"$1ST_READ_SIZE|${_size}")
	string(FIND "${_pair}" "|" _bar)
	string(SUBSTRING "${_pair}" 0 ${_bar} _token)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_pair}" ${_bar} -1 _value)
	string(FIND "${_sx}" "${_token}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "saturn_make_ip.cmake: ${_token} is not in ${IP_SX_IN}: libyaul's ip.sx changed")
	endif()
	string(REPLACE "${_token}" "${_value}" _sx "${_sx}")
endforeach()

# The title line is replaced whole, as make-ip's awk does (it prints seven lines and skips the original).
string(FIND "${_sx}" ".ascii \"$TITLE\"" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "saturn_make_ip.cmake: the $TITLE line is not in ${IP_SX_IN}: libyaul's ip.sx changed")
endif()
string(REGEX REPLACE "\\.ascii \"\\$TITLE\"[^\n]*" "${_title_lines}" _sx "${_sx}")

file(WRITE "${IP_SX_OUT}" "${_sx}")
