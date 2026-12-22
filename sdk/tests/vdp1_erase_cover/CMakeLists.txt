# Name:         CMakeLists.txt
# Description:  The erase cover discs (#924): a list synced with vdp1_sync alone in Janus's variable mode, a square
#               moving along a band of the screen's top rows and another along its bottom rows, under the rows the
#               V blank's erase reaches; what the frame buffer drawn holds in each band, counted for each frame. Three
#               discs, each its EC_COVER (vdp1_erase_cover_test.h): the covering polygon of vdp1_sync_erase_cover_set(),
#               none (the OutRunners port's list before #924), and none with the erase area cut to the erase's rows,
#               the check's control. Shown on the screen for a console and left in VDP2 VRAM for
#               sdk/tests/vdp1_erase_cover.py.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_erase_cover
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 ERASE COVER"
)
target_compile_definitions(vdp1_erase_cover PRIVATE "EC_COVER=EC_COVER_POLYGON")

saturn_add_disc(vdp1_erase_cover_none
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 ERASE COVER NONE"
)
target_compile_definitions(vdp1_erase_cover_none PRIVATE "EC_COVER=EC_COVER_NONE")

saturn_add_disc(vdp1_erase_cover_area
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 ERASE COVER AREA"
)
target_compile_definitions(vdp1_erase_cover_area PRIVATE "EC_COVER=EC_COVER_AREA")
