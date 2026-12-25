# Name:         CMakeLists.txt
# Description:  The test of dbgio on the VDP2 beside a program's own planes (#345): main.c draws scene.h's three
#               planes and prints dbgio's text, and dbgio_planes.py checks the cycle patterns and the frame. A
#               disc's name says which of the two starts first and the TV mode. Each control
#               (dbgio_planes_control_<name>) must stop on the assert that says what can't be done;
#               dbgio_planes.py has the text.
# Version:      0.2.0
# Created:      30-11-2026
# Modified:     25-12-2026 (0.2.0: VRAM-B0 the CPU's, #1039), 30-11-2026
# Author:       Sebastian Toyos

# A disc a line: its name, then main.c's DBGIO_PLANES_ORDER, _MODE, _BANKS and _CONTROL.
foreach(_disc IN ITEMS
		"first_normal 0 0 0 0"
		"first_hires 0 1 0 0"
		"first_exclusive 0 2 0 0"
		"first_keep_a0 0 0 1 0"
		"first_in_b1 0 0 2 0"
		"first_cpu_b0 0 0 3 0"
		"after_normal 1 0 0 0"
		"after_in_b1 1 0 2 0"
		"after_hires 1 1 0 0"
		"after_exclusive 1 2 0 0"
		"again_normal 2 0 0 0"
		"closed_normal 4 0 0 0"
		"alone_hires 3 1 0 0"
		"alone_exclusive 3 2 0 0"
		"control_first_a1 0 0 0 1"
		"control_after_a1 1 0 0 1"
		"control_after_keep_a0 1 0 1 0"
		"control_first_nbg3 0 0 0 2"
		"control_after_nbg3 1 0 0 2"
		"control_first_full 0 1 0 3"
		"control_after_full 1 1 0 3"
		"control_after_cpu_b0 1 0 3 0"
		"control_after_2048 1 0 0 4"
		"control_first_rotation 0 0 0 5"
		"control_after_rotation 1 0 0 5"
		"control_first_rbg1 0 0 0 6"
		"control_after_rbg1 1 0 0 6"
		"control_removed 0 0 0 7"
		"control_set 0 0 0 8"
		"control_set_not_started 1 0 0 9")
	separate_arguments(_fields UNIX_COMMAND "${_disc}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _order)
	list(GET _fields 2 _mode)
	list(GET _fields 3 _banks)
	list(GET _fields 4 _control)
	saturn_add_disc(dbgio_planes_${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET DBGIO PLANES"
	)
	target_compile_definitions(dbgio_planes_${_name} PRIVATE
		DBGIO_PLANES_ORDER=${_order}
		DBGIO_PLANES_MODE=${_mode}
		DBGIO_PLANES_BANKS=${_banks}
		DBGIO_PLANES_CONTROL=${_control}
	)
endforeach()
