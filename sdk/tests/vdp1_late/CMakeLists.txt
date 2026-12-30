# Name:         CMakeLists.txt
# Description:  The VDP1 late disc (#1211): lists that end around the V-blank-in in Janus's variable mode, with
#               vdp1_sync_late_set() off and on, and runs of heavy lists. vdp1_late_bare is the control of the pictures'
#               check: its lists don't cover themselves though the option is told they do. vdp1_late_off never sets the
#               option: the pictures' reference and the control of the fields. vdp1_late_240 runs at 240 lines.
#               Shown on the screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_late.py.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_late
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 LATE"
)

saturn_add_disc(vdp1_late_bare
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 LATE BARE"
)
target_compile_definitions(vdp1_late_bare PRIVATE "LT_COVER=LT_COVER_NONE")

saturn_add_disc(vdp1_late_off
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 LATE OFF"
)
target_compile_definitions(vdp1_late_off PRIVATE "LT_OPTION=0")

saturn_add_disc(vdp1_late_240
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 LATE 240"
)
target_compile_definitions(vdp1_late_240 PRIVATE "LT_LINES=240")
