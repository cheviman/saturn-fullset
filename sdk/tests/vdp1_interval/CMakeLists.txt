# Name:         CMakeLists.txt
# Description:  The interval discs (#1060, #1063, #1066): what the VDP1 is left doing by vdp1_sync_interval_set(), called from
#               each mode. Three discs, each its VI_DISC (vdp1_interval_test.h): long lists in double-density interlace,
#               what the first list's frame buffer holds, and a list still synced when the mode is set. Shown on the
#               screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_interval.py.
# Version:      0.2.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_interval_double
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 INTERVAL DOUBLE"
)
target_compile_definitions(vdp1_interval_double PRIVATE "VI_DISC=VI_DISC_DOUBLE")

saturn_add_disc(vdp1_interval_erase
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 INTERVAL ERASE"
)
target_compile_definitions(vdp1_interval_erase PRIVATE "VI_DISC=VI_DISC_ERASE")

saturn_add_disc(vdp1_interval_busy
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 INTERVAL BUSY"
)
target_compile_definitions(vdp1_interval_busy PRIVATE "VI_DISC=VI_DISC_BUSY")
