# Name:         CMakeLists.txt
# Description:  The primitives sample (#46): everything libgame2d, the high-level layer, draws on one screen, with the
#               tiles sample's sprite sheet in the three sprite formats, the text test's font, a button and the pcm
#               sample's sound. Its checks and their control discs are in sdk/tests/game2d. sdk/CMakeLists.txt adds
#               this folder only when the 68k toolchain is there (saturn_m68k_found), as the sound driver needs it.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(primitives
	SOURCES main.c
	LIBRARIES game2d
	IP_TITLE "SATURN-FULLSET PRIMITIVES"
)
saturn_add_asset(primitives ../tiles/sheet.png FORMAT sprite4 FRAME 12x10 NAME sheet4)
saturn_add_asset(primitives ../tiles/sheet.png FORMAT sprite8 FRAME 12x10 NAME sheet8)
saturn_add_asset(primitives ../tiles/sheet.png FORMAT sprite16 FRAME 12x10 NAME sheet16)
saturn_add_asset(primitives ../../tests/text/font.png FORMAT font CHARS ../../tests/text/font.txt
	GLYPH 8x16 WIDTHS NAME letters)
saturn_add_asset(primitives ../pcm/tone8.wav FORMAT pcm NAME beep)
saturn_add_sound_driver(primitives)
