# Name:         CMakeLists.txt
# Description:  The font file test (#695): fonts from font files, not sheets. font_file_bdf draws bitmap/en.po's
#               strings in fonts/PixelOperator-24.bdf as satasset reads it, font_file_sheet in sheet.png, the sheet
#               make_sheet.py made from the same BDF (16x25 glyphs); font_file.py finds both frames equal to the
#               BDF's bitmaps. font_file_sheet_moved is the control, sheet_moved.png (one dot of the first glyph
#               moved). font_file_outline draws outline/en.po's string in fonts/PixelOperator.ttf at 16 and 24 dots to
#               the em with each glyph's advance; font_file_outline_control moves the pen one more dot a glyph, and
#               font_file.py must see its advances fail.
# Version:      0.1.1
# Created:      12-12-2026
# Modified:     14-12-2026 (0.1.1: CC0 fonts, Pixel Operator and the BDF made from it, #751), 12-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS bdf sheet sheet_moved)
	saturn_add_disc(font_file_${_disc}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET FONT FILE"
	)
	if(_disc STREQUAL "bdf")
		saturn_add_asset(font_file_${_disc} fonts/PixelOperator-24.bdf FORMAT font CHARS bitmap/chars.txt NAME font)
	else()
		saturn_add_asset(font_file_${_disc} ${_disc}.png FORMAT font CHARS bitmap/chars.txt GLYPH 16x25 NAME font)
	endif()
	saturn_add_asset(font_file_${_disc} bitmap/en.po FORMAT strings CHARS bitmap/chars.txt NAME game_text)
endforeach()

foreach(_disc IN ITEMS outline outline_control)
	saturn_add_disc(font_file_${_disc}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET FONT FILE"
	)
	target_compile_definitions(font_file_${_disc} PRIVATE FONT_FILE_OUTLINE)
	foreach(_size IN ITEMS 16 24)
		saturn_add_asset(font_file_${_disc} fonts/PixelOperator.ttf FORMAT font CHARS outline/chars.txt SIZE ${_size}
			WIDTHS NAME outline${_size})
	endforeach()
	saturn_add_asset(font_file_${_disc} outline/en.po FORMAT strings CHARS outline/chars.txt NAME game_text)
endforeach()
target_compile_definitions(font_file_outline_control PRIVATE SCENE_OUTLINE_SPACING=1)
