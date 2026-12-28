# Name:         CMakeLists.txt
# Description:  The unread put discs (#1106): lists written to VRAM while the one before is drawn
#               (vdp1_sync_cmdt_unread_put()), each picture read back from its frame buffer and the put timed. One disc,
#               and two controls: the put of before, which waits, and an unread put over the list being drawn. Shown on
#               the screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_unread_put.py.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_unread_put
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 UNREAD PUT"
)
target_compile_definitions(vdp1_unread_put PRIVATE "VU_DISC=VU_DISC_UNREAD")

saturn_add_disc(vdp1_unread_put_before
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 UNREAD BEFORE"
)
target_compile_definitions(vdp1_unread_put_before PRIVATE "VU_DISC=VU_DISC_BEFORE")

saturn_add_disc(vdp1_unread_put_over
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 UNREAD OVER"
)
target_compile_definitions(vdp1_unread_put_over PRIVATE "VU_DISC=VU_DISC_OVER")
