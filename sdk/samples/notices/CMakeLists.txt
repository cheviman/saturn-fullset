# Name:         CMakeLists.txt
# Description:  The screens every game needs (#1095), on a game small enough to read whole: notices has Janus's own
#               letters and background, and notices_styled a game's, with its texts in Spanish. make_art.py writes the art and
#               the level. sdk/tests/notices.py makes each thing go wrong for real and compares the screens.
# Version:      0.1.0
# Created:      27-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS notices notices_styled)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES layer2d
		FILES LEVEL.BIN
		IP_TITLE "SATURN-FULLSET NOTICES"
	)
endforeach()

target_compile_definitions(notices_styled PRIVATE NOTICES_STYLED)
saturn_add_asset(notices_styled font.png FORMAT font CHARS font.txt GLYPH 8x16)
saturn_add_asset(notices_styled sky.png FORMAT tile4)
