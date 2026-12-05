# Name:         CMakeLists.txt
# Description:  The interrupt hold test disc (#413): main.c runs cases.sx's cases, each an interrupt request on the
#               boundary after one instruction, and prints where the CPU took it, for a photo of the console's
#               screen to be read against the native emulator's frame. The control builds the same disc expecting
#               row 01's NOP to hold the break: its screen must come out red, and framecheck.py must fail it.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

foreach(_control IN ITEMS 0 1)
	if(_control)
		set(_disc sh2_irq_hold_control)
	else()
		set(_disc sh2_irq_hold)
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c cases.sx
		IP_TITLE "SATURN-FULLSET SH2 IRQ HOLD"
	)
	target_compile_definitions(${_disc} PRIVATE SH2_IRQ_CONTROL=${_control})
endforeach()
