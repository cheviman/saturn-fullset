# Name:         CMakeLists.txt
# Description:  The VDP1 together disc (#1147): frames synced in Janus's variable mode with their VDP2 commit, with
#               lists shorter and longer than a field, and the V blank each commit is applied in against the one that
#               changes the frame buffers, with VDP1_SYNC_CHANGE_TOGETHER. The control disc runs the same frames with
#               VDP1_SYNC_CHANGE_COMMIT, whose commit goes before the longer lists. Shown on the screen for a console
#               and left in VDP2 VRAM for sdk/tests/vdp1_together.py.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_together
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 TOGETHER"
)
target_compile_definitions(vdp1_together PRIVATE "TG_CHANGE=VDP1_SYNC_CHANGE_TOGETHER")

saturn_add_disc(vdp1_together_commit
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 TOGETHER COMMIT"
)
target_compile_definitions(vdp1_together_commit PRIVATE "TG_CHANGE=VDP1_SYNC_CHANGE_COMMIT")
