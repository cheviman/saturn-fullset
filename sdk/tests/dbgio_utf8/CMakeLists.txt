# Name:         CMakeLists.txt
# Description:  The dbgio UTF-8 test (#38): main.c prints cases.h's cases, one a console row, and dbgio_utf8.py
#               reads the cells back from VDP2 VRAM and checks each against the glyph it works out from
#               cases.h by Unicode's UTF-8 and code page 437 tables. The control disc prints one case's text
#               changed (cases.h's CASE_CONTROL_TEXT), and dbgio_utf8.py must fail on that case only.
# Version:      0.1.0
# Created:      24-11-2026
# Modified:     24-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(dbgio_utf8
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DBGIO UTF-8"
)

saturn_add_disc(dbgio_utf8_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DBGIO UTF-8 CONTROL"
)
target_compile_definitions(dbgio_utf8_control PRIVATE DBGIO_UTF8_CONTROL=1)
