# Name:         CMakeLists.txt
# Description:  The SH-2 exceptions test disc (#161): main.c runs cases.sx's cases with their own handlers and prints
#               what the CPU stacked, for a photo of the console's screen to be read against the native emulator's
#               frame. The control builds the same disc expecting TRAPA's vector one off: its screen must come out
#               red, and framecheck.py must fail it.
# Version:      0.1.0
# Created:      22-11-2026
# Modified:     22-11-2026
# Author:       Sebastian Toyos

foreach(_control IN ITEMS 0 1)
	if(_control)
		set(_disc sh2_exceptions_control)
	else()
		set(_disc sh2_exceptions)
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c cases.sx
		IP_TITLE "SATURN-FULLSET SH2 EXCEPTIONS"
	)
	target_compile_definitions(${_disc} PRIVATE SH2_EXC_CONTROL=${_control})
endforeach()
