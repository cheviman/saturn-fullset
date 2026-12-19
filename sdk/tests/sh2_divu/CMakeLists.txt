# Name:         CMakeLists.txt
# Description:  The SH-2 division unit's overflow probe disc (#519): main.c runs fifteen divisions, the quotients
#               from -2^31-1 down to -2^32 among them, and shows OVF, DVDNTH, DVDNTL and DVDNT after each, judged
#               against the console's run of 08-12-2026. The control builds the same disc expecting what the native
#               gave before it (0b95bcd4's divider): its screen must come out red, and framecheck.py must fail it.
#               sh2_divu_edges and its control are the next console disc, from the same main.c.
# Version:      0.2.0
# Created:      07-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

# sh2_divu_edges is the next console disc: the same harness with the cases the first run didn't have, judged
# against the native's rule (a prediction), and its control expecting a quotient-range test.
foreach(_edges IN ITEMS 0 1)
	if(_edges)
		set(_name sh2_divu_edges)
	else()
		set(_name sh2_divu)
	endif()
	foreach(_control IN ITEMS 0 1)
		if(_control)
			set(_disc ${_name}_control)
		else()
			set(_disc ${_name})
		endif()
		saturn_add_disc(${_disc}
			SOURCES main.c
			IP_TITLE "SATURN-FULLSET SH2 DIVU"
		)
		target_compile_definitions(${_disc} PRIVATE SH2_DIVU_CONTROL=${_control} SH2_DIVU_EDGES=${_edges})
	endforeach()
endforeach()
