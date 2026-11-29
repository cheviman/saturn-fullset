# Name:         CMakeLists.txt
# Description:  The colour calculation ratio sweep (#169): a layer sweep and a sprite sweep of ratios 0, 1, 15,
#               16, 30 and 31 over the back screen, each patch between a strip of what the manual's table
#               predicts and one of what the native emulator does, for a photo or a capture of the console.
#               cc_ratio.py runs both discs on an emulator and lists its values per patch. cc_ratio_control
#               leaves every colour calculation off: its patches must come out as the top image. cc_ratio_mode1
#               is a bisection build in colour RAM mode 1, not a measurement.
# Version:      0.1.1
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

# The bisection build (29-11-2026): the same scene in colour RAM mode 1, to tell mode 2 from the rest of the
# scene on the console. Not a measurement: its greys are cut to 5 bits.
saturn_add_disc(cc_ratio_mode1
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET CC RATIO MODE 1"
)
target_compile_definitions(cc_ratio_mode1 PRIVATE CC_RATIO_CRAM_MODE=1)
