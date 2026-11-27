# Name:         CMakeLists.txt
# Description:  The fade sample (#69): eight VDP1 quads blended with an NBG by the VDP2's colour calculation, one
#               ratio a quad; its frame is checked against expected.json, which make_expected.py writes from
#               fade.h and the manual's rule. fade_control leaves the sprite's colour calculation off, and its
#               frame must fail the same check.
# Version:      0.1.0
# Created:      27-11-2026
# Modified:     27-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(fade
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET FADE"
)

saturn_add_disc(fade_control
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET FADE CONTROL"
)
target_compile_definitions(fade_control PRIVATE FADE_CONTROL=1)
