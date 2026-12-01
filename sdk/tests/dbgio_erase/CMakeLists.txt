# Name:         CMakeLists.txt
# Description:  dbgio's erase in line test (#383): main.c writes a line on each of cases.h's rows, erases part of it
#               with ESC [ Ps K from column 0 and from others, and dbgio_erase.py reads the cells back from VDP2 VRAM
#               and checks them against ECMA-48's EL. The control disc writes a character into one erased cell, and
#               dbgio_erase.py must fail on that cell only.
# Version:      0.1.0
# Created:      01-12-2026
# Modified:     01-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(dbgio_erase
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DBGIO ERASE"
)

saturn_add_disc(dbgio_erase_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DBGIO ERASE CONTROL"
)
target_compile_definitions(dbgio_erase_control PRIVATE DBGIO_ERASE_CONTROL=1)
