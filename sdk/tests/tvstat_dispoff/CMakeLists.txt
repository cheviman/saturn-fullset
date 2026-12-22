# Name:         CMakeLists.txt
# Description:  The TVSTAT and INTBACK probe with the display off (#416, #566): main.c counts TVSTAT's VBLANK
#               edges and times vdp2_tvmd_vblank_in_next_wait() with TVMD's DISP at 1 and at 0, times a status-only
#               INTBACK with the display on and off, and holds the RTC against the FRT, for a photo of the console.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(tvstat_dispoff
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET TVSTAT DISP OFF"
)
target_compile_options(tvstat_dispoff PRIVATE -Werror)
