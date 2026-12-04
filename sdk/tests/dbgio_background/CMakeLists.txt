# Name:         CMakeLists.txt
# Description:  The test of dbgio's opaque background (#445): dbgio's text over a light picture with the background
#               on, off, set and cleared, and on in colour RAM mode 2. dbgio_background.py checks every dot of the
#               frame; its control judges the disc with the background off as the one with it on, and must fail.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

# A disc a line: its name, then main.c's DBGIO_BACKGROUND_CASE.
foreach(_disc IN ITEMS "on 0" "off 1" "cleared 2" "mode2 3")
	separate_arguments(_fields UNIX_COMMAND "${_disc}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _case)
	saturn_add_disc(dbgio_background_${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET DBGIO BACKGROUND"
	)
	target_compile_definitions(dbgio_background_${_name} PRIVATE DBGIO_BACKGROUND_CASE=${_case})
endforeach()
