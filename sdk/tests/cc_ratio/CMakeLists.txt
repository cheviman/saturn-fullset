# Name:         CMakeLists.txt
# Description:  The colour calculation ratio sweep (#169): a layer sweep and a sprite sweep of ratios 0, 1, 15,
#               16, 30 and 31 over the back screen, each patch between a strip of what the manual's table
#               predicts and one of what the native emulator does, for a photo or a capture of the console.
#               cc_ratio.py runs both discs on an emulator and lists its values per patch. cc_ratio_control
#               leaves every colour calculation off: its patches must come out as the top image.
# Version:      0.1.0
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
