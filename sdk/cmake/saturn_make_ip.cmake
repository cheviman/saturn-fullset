# Name:         saturn_make_ip.cmake
# Description:  Fills in Janus's ip.sx as libyaul's make-ip does (its awk script), with no shell.
#               Run by saturn_add_disc with cmake -P.
# Version:      0.4.0
# Created:      17-11-2026
# Modified:     29-12-2026 (0.4.0: IP_CODE OWN, an IP.BIN with none of libyaul's pieces, cheviman/saturn-bios#3)
# Author:       Sebastian Toyos

# In:  IP_SX_IN, IP_SX_OUT, FIRST_READ_BINARY, IP_PRODUCT_ID, IP_VERSION, IP_RELEASE_DATE, IP_AREAS,
#      IP_PERIPHERALS, IP_TITLE, IP_MASTER_STACK_ADDR, IP_SLAVE_STACK_ADDR, IP_1ST_READ_ADDR,
#      IP_1ST_READ_SIZE, and IP_CODE (SEGA when not given).
# The values go into the text the same as make-ip puts them: the version, the date and the addresses
# verbatim, the areas and the peripherals padded or cut to their field. The goal is the same IP.BIN
# as libyaul's, byte for byte, given libyaul's product ID (T-99901G, fixed in its ip.sx).
# The product ID (#167) is checked instead of cut: a cut ID would name another product in silence.

foreach(_var IN ITEMS IP_SX_IN IP_SX_OUT FIRST_READ_BINARY IP_PRODUCT_ID IP_VERSION IP_RELEASE_DATE IP_AREAS
		IP_PERIPHERALS IP_MASTER_STACK_ADDR IP_SLAVE_STACK_ADDR IP_1ST_READ_ADDR IP_1ST_READ_SIZE)
	if(NOT DEFINED ${_var})
		message(FATAL_ERROR "saturn_make_ip.cmake: ${_var} is not set")
	endif()
endforeach()

# Whose code the IP.BIN carries: SEGA, libyaul's blobs, which a console's BIOS asks for; or OWN, ours in their place,
# for a BIOS that doesn't (saturn-bios). OWN names no file of blobs/, so the assembler needs no -I to it.
if(NOT DEFINED IP_CODE)
	set(IP_CODE SEGA)
endif()
if(NOT IP_CODE MATCHES "^(SEGA|OWN)$")
	message(FATAL_ERROR "saturn_make_ip.cmake: IP_CODE takes SEGA or OWN: ${IP_CODE}")
endif()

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
foreach(_var IN ITEMS IP_PRODUCT_ID IP_VERSION IP_RELEASE_DATE IP_AREAS IP_PERIPHERALS IP_TITLE)
	if("${${_var}}" MATCHES "[\"\\\\]")
		message(FATAL_ERROR "saturn_make_ip.cmake: ${_var} can't hold a quote or a backslash: ${${_var}}")
	endif()
endforeach()

# The product ID's field: 10 bytes at 0x20, between the manufacturer ID (16 bytes at 0x10) and the
# version (0x2A), as ip.sx lays the header out; the native reads it there (cart.cpp's typeForSerial,
# its offset 0x20). Text of 1 to 10 printable ASCII characters (0x20-0x7E), padded with spaces.
#? What the console does with the field, and which characters it takes, is in no manual Sebas allows:
#? printable ASCII is what the field can hold as .ascii text, and what every retail ID uses.
set(_IP_PRODUCT_ID_WIDTH 10)
# ASCII first, so the length counted next is in characters (CMake counts bytes).
if(NOT "${IP_PRODUCT_ID}" MATCHES "^[ -~]*$")
	message(FATAL_ERROR "saturn_make_ip.cmake: IP_PRODUCT_ID can only hold printable ASCII (0x20-0x7E): ${IP_PRODUCT_ID}")
endif()
string(LENGTH "${IP_PRODUCT_ID}" _len)
if(_len GREATER _IP_PRODUCT_ID_WIDTH)
	message(FATAL_ERROR "saturn_make_ip.cmake: IP_PRODUCT_ID is ${_len} characters, the field holds ${_IP_PRODUCT_ID_WIDTH}: ${IP_PRODUCT_ID}")
endif()
if(NOT "${IP_PRODUCT_ID}" MATCHES "[^ ]")
	message(FATAL_ERROR "saturn_make_ip.cmake: IP_PRODUCT_ID is empty")
endif()

# The region (#39): IP_AREAS is the areas field, the area symbols of the consoles the disc is for, each once.
# Measured on the native emulator running the JP 1.00 and 1.01, US 1.01a and EUR BIOSes (docs/decisions.md):
# a console boots the disc when the field holds its symbol and its area code is among the IP.BIN's first N area
# codes, N the field's symbols, in any order. ip.sx's four lines carry libyaul's codes for J, T, U and E in that
# order, which serves JTUBKAEL; for any other field they are replaced by one code per symbol, in the field's
# order. With the four always there, as make-ip left them, IP_AREAS U booted nowhere (u is the third code).
#? The symbols are libyaul's default field's. J, U and E are measured; T, B, K, A and L are not (the emulator
#? takes the area from the BIOS: J, North America, Europe PAL), nor is the console itself (#1-#3). libyaul has a
#? code for T and none for B, K, A or L, so those four get none, as they had none before.
set(_IP_AREA_SYMBOLS "JTUBKAEL")
# Each symbol's area code, a file in libyaul's blobs/ that only reaches the assembler (the clean room: never opened).
set(_IP_AREA_CODE_J "sys_arej.bin")
set(_IP_AREA_CODE_T "sys_aret.bin")
set(_IP_AREA_CODE_U "sys_areu.bin")
set(_IP_AREA_CODE_E "sys_aree.bin")
# OWN's pieces, each the size of the one it replaces, so the header (its IP size too) and every address are the same:
# - the security code's place, D00H bytes from 100H on, empty: the program is entered behind it, at 06002E00H.
# - an area code's, 20H bytes: a branch over itself, to the next one or to the start-up code.
# - the start-up code's, 80H bytes: a branch over itself, to ip.sx's own jump to the 1st read address. Nothing takes its
#   place: a disc that writes down every register and chip found the same 517 values with libyaul's and without it,
#   but for R0-R7 and SR's T bit, which a program doesn't ask for (libjanus's crt0 loads SR and R15 itself).
# The sizes are the files' (never opened), and the places are where saturn-bios enters a disc (its src/boot.c).
#? The header's hardware identifier stays the console's, which saturn-bios looks for too.
set(_ip_own_security ".fill 0xD00, 1, 0")
set(_ip_own_area "bra . + 0x20\nnop\n.fill 0x1C, 1, 0")
set(_ip_own_init "bra . + 0x80\nnop\n.fill 0x7C, 1, 0")
if(NOT "${IP_AREAS}" MATCHES "^[${_IP_AREA_SYMBOLS}]+$")
	message(FATAL_ERROR "saturn_make_ip.cmake: IP_AREAS takes the area symbols ${_IP_AREA_SYMBOLS}, upper case, no spaces: ${IP_AREAS}")
endif()
string(LENGTH "${IP_AREAS}" _len)
math(EXPR _last "${_len} - 1")
set(_area_codes "")
foreach(_i RANGE 0 ${_last})
	string(SUBSTRING "${IP_AREAS}" ${_i} 1 _symbol)
	string(SUBSTRING "${IP_AREAS}" 0 ${_i} _before)
	string(FIND "${_before}" "${_symbol}" _seen)
	if(NOT _seen EQUAL -1)
		message(FATAL_ERROR "saturn_make_ip.cmake: IP_AREAS names ${_symbol} twice: ${IP_AREAS}")
	endif()
	if(DEFINED _IP_AREA_CODE_${_symbol})
		if(IP_CODE STREQUAL "OWN")
			list(APPEND _area_codes "${_ip_own_area}")
		else()
			list(APPEND _area_codes ".incbin \"blobs/${_IP_AREA_CODE_${_symbol}}\"")
		endif()
	endif()
endforeach()
if(NOT _area_codes)
	message(FATAL_ERROR "saturn_make_ip.cmake: IP_AREAS ${IP_AREAS} has no symbol with an area code (J, T, U or E): "
		"with none the disc booted on none of the consoles measured")
endif()
list(JOIN _area_codes "\n" _area_codes)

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

_saturn_field("${IP_PRODUCT_ID}" ${_IP_PRODUCT_ID_WIDTH} _product_id)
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
		"\"$PRODUCT_ID\"|\"${_product_id}\""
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
		message(FATAL_ERROR "saturn_make_ip.cmake: ${_token} is not in ${IP_SX_IN}: libjanus's ip.sx changed")
	endif()
	string(REPLACE "${_token}" "${_value}" _sx "${_sx}")
endforeach()

# The area codes: ip.sx's four lines, which must be there as libyaul wrote them, give way to the field's.
set(_ip_area_lines ".incbin \"blobs/sys_arej.bin\"\n.incbin \"blobs/sys_aret.bin\"\n.incbin \"blobs/sys_areu.bin\"\n.incbin \"blobs/sys_aree.bin\"")
string(FIND "${_sx}" "${_ip_area_lines}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "saturn_make_ip.cmake: the four area code lines are not in ${IP_SX_IN}: libjanus's ip.sx changed")
endif()
string(REPLACE "${_ip_area_lines}" "${_area_codes}" _sx "${_sx}")

if(IP_CODE STREQUAL "OWN")
	foreach(_piece IN ITEMS security init)
		set(_file "sys_${_piece}.bin")
		if(_piece STREQUAL "security")
			set(_file "sys_sec.bin")
		endif()
		string(FIND "${_sx}" ".incbin \"blobs/${_file}\"" _at)
		if(_at EQUAL -1)
			message(FATAL_ERROR "saturn_make_ip.cmake: ${_file}'s line is not in ${IP_SX_IN}: libjanus's ip.sx changed")
		endif()
		string(REPLACE ".incbin \"blobs/${_file}\"" "${_ip_own_${_piece}}" _sx "${_sx}")
	endforeach()
	# Nothing of libyaul's is left, whatever ip.sx gains later.
	if(_sx MATCHES "\\.incbin|blobs/")
		message(FATAL_ERROR "saturn_make_ip.cmake: IP_CODE OWN still takes a file: libjanus's ip.sx changed")
	endif()
endif()

# The title line is replaced whole, as make-ip's awk does (it prints seven lines and skips the original).
string(FIND "${_sx}" ".ascii \"$TITLE\"" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "saturn_make_ip.cmake: the $TITLE line is not in ${IP_SX_IN}: libjanus's ip.sx changed")
endif()
string(REGEX REPLACE "\\.ascii \"\\$TITLE\"[^\n]*" "${_title_lines}" _sx "${_sx}")

file(WRITE "${IP_SX_OUT}" "${_sx}")
