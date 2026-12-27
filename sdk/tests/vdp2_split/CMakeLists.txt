# Name:         CMakeLists.txt
# Description:  The split screens' corners (vdp2/split.h, #1097), for sdk/tests/vdp2_split.py: split_cases, on Janus alone
#               (several splits, how many registers fit in the blank, interrupts held over the line, double-density
#               interlace), and split_game2d and split_game2d_field, a split of a libgame2d frame in its two frame syncs.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(split_cases
	SOURCES cases.c
	IP_TITLE "SATURN-FULLSET SPLIT CASES"
)

foreach(_disc split_game2d split_game2d_field)
	saturn_add_disc(${_disc}
		SOURCES game.c
		LIBRARIES game2d
		IP_TITLE "SATURN-FULLSET SPLIT GAME2D"
	)
endforeach()
target_compile_definitions(split_game2d_field PRIVATE SPLIT_SYNC=FRAME_SYNC_FIELD)
