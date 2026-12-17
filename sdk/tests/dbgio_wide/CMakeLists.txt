# Name:         CMakeLists.txt
# Description:  The test of dbgio on a wide screen (#444): dbgio's text at 352, 640 and 704 dots, and on a screen
#               that goes from 320 to 640, or from 352 to 704, with dbgio started. dbgio_wide.py checks every dot of
#               the frame, NBG3's planes and the 2000H bytes under dbgio's. The control puts the planes back on the
#               text's page and must fail.
# Version:      0.1.1
# Created:      03-12-2026
# Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               03-12-2026
# Author:       Sebastian Toyos

# A disc a line: its name, then main.c's DBGIO_WIDE_MODE and DBGIO_WIDE_CASE.
foreach(_disc IN ITEMS
		"352 0 0"
		"640 1 0"
		"704 2 0"
		"switch_640 1 1"
		"switch_704 2 1"
		"control 2 2")
	separate_arguments(_fields UNIX_COMMAND "${_disc}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _mode)
	list(GET _fields 2 _case)
	saturn_add_disc(dbgio_wide_${_name}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET DBGIO WIDE"
	)
	target_compile_definitions(dbgio_wide_${_name} PRIVATE
		DBGIO_WIDE_MODE=${_mode}
		DBGIO_WIDE_CASE=${_case}
	)
endforeach()
