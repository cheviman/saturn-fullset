# Name:         CMakeLists.txt
# Description:  The discs of dbgio started with nothing printed (#1110, dbgio_blank.py), on each VDP2 device, and their
#               controls, which print a word.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

# A disc a line: its name, then main.c's DBGIO_BLANK_ASYNC, DBGIO_BLANK_TEXT and
# DBGIO_BLANK_TALL.
foreach(_disc IN ITEMS "dbgio_blank 0 0 0" "dbgio_blank_async 1 0 0" "dbgio_blank_text 0 1 0" "dbgio_blank_async_text 1 1 0"
		"dbgio_blank_tall 0 0 1" "dbgio_blank_async_tall 1 0 1")
	separate_arguments(_fields UNIX_COMMAND "${_disc}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _async)
	list(GET _fields 2 _text)
	list(GET _fields 3 _tall)
	saturn_add_disc(${_name}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET DBGIO BLANK"
	)
	target_compile_definitions(${_name} PRIVATE DBGIO_BLANK_ASYNC=${_async} DBGIO_BLANK_TEXT=${_text}
		DBGIO_BLANK_TALL=${_tall})
endforeach()
