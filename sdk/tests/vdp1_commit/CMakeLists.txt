# Name:         CMakeLists.txt
# Description:  The VDP1 commit disc (#906): lists synced in Janus's variable mode with the frame buffer change held
#               for the VDP2 commit (vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)), and the V blank each change comes
#               in, seen by a mark in the frame buffer being drawn, against its commit's. The control disc runs the
#               same passes in Janus's default (VDP1_SYNC_CHANGE_DRAWN). Shown on the screen for a console and left in
#               VDP2 VRAM for sdk/tests/vdp1_commit.py.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_commit
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 COMMIT"
)
target_compile_definitions(vdp1_commit PRIVATE "CM_CHANGE=VDP1_SYNC_CHANGE_COMMIT")

saturn_add_disc(vdp1_commit_drawn
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 COMMIT DRAWN"
)
target_compile_definitions(vdp1_commit_drawn PRIVATE "CM_CHANGE=VDP1_SYNC_CHANGE_DRAWN")
