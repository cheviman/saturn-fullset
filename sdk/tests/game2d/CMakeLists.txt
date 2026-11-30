# Name:         CMakeLists.txt
# Description:  libgame2d's test discs (#46). primitives_<control> is the primitives sample with one value changed,
#               on which primitives.py must fail. game2d_<limit> goes past one of the library's limits, and limits.py
#               looks for the assert that names it; game2d_<limit>_in stays at the limit, and must run.
#               sdk/CMakeLists.txt adds this folder only when the 68k toolchain is there, as the sounds need it.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

set(_samples "${CMAKE_CURRENT_SOURCE_DIR}/../../samples")

foreach(_control IN ITEMS
		"rectangle|RECTANGLE_X=9" "line|LINE_END_X=151" "circle|CIRCLE_RADIUS=17"
		"text|TEXT_COLOR=COLOR_WHITE" "sprite|SPRITE_FRAME=2" "camera|CAMERA_X=1001")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _definition)
	set(_disc primitives_${_name})
	saturn_add_disc(${_disc}
		SOURCES "${_samples}/primitives/main.c"
		LIBRARIES game2d
		IP_TITLE "SATURN-FULLSET PRIMITIVES CONTROL"
	)
	target_compile_definitions(${_disc} PRIVATE "${_definition}")
	saturn_add_asset(${_disc} "${_samples}/tiles/sheet.png" FORMAT sprite4 FRAME 12x10 NAME sheet4)
	saturn_add_asset(${_disc} "${_samples}/tiles/sheet.png" FORMAT sprite8 FRAME 12x10 NAME sheet8)
	saturn_add_asset(${_disc} "${_samples}/tiles/sheet.png" FORMAT sprite16 FRAME 12x10 NAME sheet16)
	saturn_add_asset(${_disc} "${_samples}/pcm/tone8.wav" FORMAT pcm NAME beep)
	saturn_add_sound_driver(${_disc})
endforeach()

# The limits of limits.c, each with its number there.
foreach(_limit IN ITEMS "commands=1" "text_colors=2" "sprite_palettes=3" "sprite_vram=4" "sounds=5" "sound_ram=6"
		"radius=7" "line=8" "color=9" "camera_left_on=10" "frame=11")
	string(REPLACE "=" ";" _pair "${_limit}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _number)
	foreach(_past IN ITEMS 1 0)
		set(_disc game2d_${_name})
		if(NOT _past)
			string(APPEND _disc "_in")
		endif()
		saturn_add_disc(${_disc}
			SOURCES limits.c
			LIBRARIES game2d
			IP_TITLE "SATURN-FULLSET GAME2D LIMITS"
		)
		target_compile_definitions(${_disc} PRIVATE LIMIT=${_number} LIMIT_PAST=${_past})
		saturn_add_asset(${_disc} "${_samples}/tiles/sheet.png" FORMAT sprite8 FRAME 12x10 NAME sheet8)
		saturn_add_asset(${_disc} "${_samples}/pcm/tone8.wav" FORMAT pcm NAME beep)
		saturn_add_sound_driver(${_disc})
	endforeach()
endforeach()
