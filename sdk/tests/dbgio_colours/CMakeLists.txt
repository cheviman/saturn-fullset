# Name:         CMakeLists.txt
# Description:  The dbgio colours test (#355). dbgio_colours_mode0 to _mode2 set colour RAM mode 0, 1 or 2, leave
#               NBG3's colour RAM address offset where a plane had it, and print dbgio's text: dbgio_colours.py
#               checks the offset, the colour each text dot reads by the VDP2's rules against the font's, and
#               that the three frames are the same. The control puts the offset back after dbgio started and
#               must fail. The two assert discs put a plane's palette over dbgio's colours, after dbgio and
#               before it, and must stop on the assert that says why.
# Version:      0.1.0
# Created:      01-12-2026
# Modified:     01-12-2026
# Author:       Sebastian Toyos

foreach(_mode 0 1 2)
	saturn_add_disc(dbgio_colours_mode${_mode}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET DBGIO COLOURS MODE ${_mode}"
	)
	target_compile_definitions(dbgio_colours_mode${_mode} PRIVATE DBGIO_COLOURS_MODE=${_mode})
endforeach()

saturn_add_disc(dbgio_colours_control
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DBGIO COLOURS CONTROL"
)
target_compile_definitions(dbgio_colours_control PRIVATE DBGIO_COLOURS_MODE=1 DBGIO_COLOURS_CASE=1)

saturn_add_disc(dbgio_colours_planes_after
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DBGIO COLOURS PLANES AFTER"
)
target_compile_definitions(dbgio_colours_planes_after PRIVATE DBGIO_COLOURS_MODE=1 DBGIO_COLOURS_CASE=2)

saturn_add_disc(dbgio_colours_dbgio_after
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DBGIO COLOURS DBGIO AFTER"
)
target_compile_definitions(dbgio_colours_dbgio_after PRIVATE DBGIO_COLOURS_MODE=1 DBGIO_COLOURS_CASE=3)
