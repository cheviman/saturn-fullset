# Name:         CMakeLists.txt
# Description:  The SH-2 exceptions test disc (#161): main.c runs cases.sx's cases with their own handlers and prints
#               what the CPU stacked, for a photo of the console's screen to be read against the native emulator's
#               frame. The control builds the same disc expecting TRAPA's vector one off: its screen must come out
#               red, and framecheck.py must fail it. The step disc holds each row's marker on the screen before running
#               it, from row 39 on, so a video shows the row that kills a console (main.c, 0.6.1).
# Version:      0.2.0
# Created:      22-11-2026
# Modified:     21-12-2026 (0.2.0: sh2_exceptions_step, chevoz#43), 22-11-2026
# Author:       Sebastian Toyos

foreach(_variant IN ITEMS plain control step)
	set(_control 0)
	set(_step 0)
	if(_variant STREQUAL "control")
		set(_disc sh2_exceptions_control)
		set(_control 1)
	elseif(_variant STREQUAL "step")
		set(_disc sh2_exceptions_step)
		set(_step 1)
	else()
		set(_disc sh2_exceptions)
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c cases.sx
		IP_TITLE "SATURN-FULLSET SH2 EXCEPTIONS"
	)
	target_compile_definitions(${_disc} PRIVATE SH2_EXC_CONTROL=${_control} SH2_EXC_STEP=${_step})
endforeach()
