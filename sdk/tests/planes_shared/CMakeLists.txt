# Name:         CMakeLists.txt
# Description:  The test of two screens that read the same characters (#1057): main.c shows NBG0 and NBG1 over one set
#               of 256 KB of tiles, planned by liblayer2d's plane_banks_set, and planes_shared.py checks the cycle
#               patterns and the frame. planes_shared_control_apart shares nothing and must stop on the assert;
#               planes_shared_control_unread leaves NBG1's character reads out, and its frame must fail.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS "planes_shared=0" "planes_shared_control_apart=1" "planes_shared_control_unread=2")
	string(REPLACE "=" ";" _pair "${_disc}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _control)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET PLANES SHARED"
	)
	target_compile_definitions(${_name} PRIVATE PLANES_SHARED_CONTROL=${_control})
endforeach()
