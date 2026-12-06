# Name:         CMakeLists.txt
# Description:  The SH-2 write error probe disc (#364): main.c runs cases.sx's longword writes that take an address
#               error, in high work RAM and in sound RAM, alone, in a delay slot and followed by a second write, and
#               shows where each landed and how many instructions ran after it, for a photo of the console's screen
#               to be read against the native emulator's frame. The control builds the same disc expecting TRAPA's
#               vector one off: its screen must come out red, and framecheck.py must fail it.
# Version:      0.1.0
# Created:      05-12-2026
# Modified:     05-12-2026
# Author:       Sebastian Toyos

foreach(_control IN ITEMS 0 1)
	if(_control)
		set(_disc sh2_write_error_control)
	else()
		set(_disc sh2_write_error)
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c cases.sx
		IP_TITLE "SATURN-FULLSET SH2 WRITE ERROR"
	)
	target_compile_definitions(${_disc} PRIVATE SH2_WR_CONTROL=${_control})
endforeach()
