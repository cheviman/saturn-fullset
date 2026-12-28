# Name:         CMakeLists.txt
# Description:  The sync order disc (#1137): a list synced with no vdp1_sync_render(), rendered after its sync, and two
#               puts in or around the V blank where the synced list ended, in the automatic, fixed and variable
#               intervals. Shown on the screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_sync_order.py.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_sync_order
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 SYNC ORDER"
)
