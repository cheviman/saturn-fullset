# Name:         CMakeLists.txt
# Description:  The SH-2 division unit's overflow probe disc (#519): main.c runs fifteen divisions, the quotients
#               from -2^31-1 down to -2^32 among them, and shows OVF, DVDNTH, DVDNTL and DVDNT after each, for a photo
#               of the console's screen to be read against the native emulator's frame. The control builds the same
#               disc expecting the native's rule before #519: its screen must come out red, and framecheck.py must
#               fail it.
# Version:      0.1.0
# Created:      07-12-2026
# Modified:     07-12-2026
# Author:       Sebastian Toyos

foreach(_control IN ITEMS 0 1)
	if(_control)
		set(_disc sh2_divu_control)
	else()
		set(_disc sh2_divu)
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SH2 DIVU"
	)
	target_compile_definitions(${_disc} PRIVATE SH2_DIVU_CONTROL=${_control})
endforeach()
