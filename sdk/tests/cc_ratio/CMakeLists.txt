# Name:         CMakeLists.txt
# Description:  The colour calculation ratio sweep (#169): a layer sweep and a sprite sweep of ratios 0, 1, 15,
#               16, 30 and 31 over the back screen, each patch between a strip of what the manual's table
#               predicts and one of what the native emulator does, for a photo or a capture of the console.
#               cc_ratio.py runs both discs on an emulator and lists its values per patch. cc_ratio_control
#               leaves every colour calculation off: its patches must come out as the top image. cc_ratio_swapped
#               breaks the pattern name bank rule (ST-058-R2 p. 33) on purpose, to see what the console does
#               with it; it is not a measurement of the ratio.
# Version:      0.2.0
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(cc_ratio
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET CC RATIO"
)

saturn_add_disc(cc_ratio_control
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET CC RATIO CONTROL"
)
target_compile_definitions(cc_ratio_control PRIVATE CC_RATIO_CONTROL=1)

# Pattern names in four banks, which p. 33 forbids, with VRAM-A and VRAM-B swapped against 0.1.x (photos
# 29-11-2026: NBG0 and NBG1, in A0 and A1, lost theirs). NBG2 and NBG3 are in A0 and A1 here: NBG2's patches and
# every strip gone on the console means B0 and B1 win; NBG0's and NBG1's patches gone, that NBG2 and NBG3 do.
saturn_add_disc(cc_ratio_swapped
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET CC RATIO SWAPPED"
)
target_compile_definitions(cc_ratio_swapped PRIVATE CC_RATIO_SWAPPED=1)
