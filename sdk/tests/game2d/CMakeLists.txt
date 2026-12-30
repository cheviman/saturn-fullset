# Name:         CMakeLists.txt
# Description:  libgame2d's test discs (#46). primitives_<control> is the primitives sample with one value changed,
#               on which primitives.py must fail, and pong_control the Pong sample's, for pong.py. game2d_<limit> goes past one of the library's limits, and limits.py
#               looks for the assert that names it; game2d_<limit>_in stays at the limit, and must run.
#               game2d_text is the text at the screen's edges (#373), for features.py. game2d_meter_<case> is
#               libmeter beside the fourth palette and the fourth map, in both orders (#406), for meter.py.
#               game2d_fields is the fields probe for a console photo (#46, #554), and its control, for fields.py;
#               game2d_hold the hold probe (#46), its control and its erase disc, for console photos.
#               game2d_priority and its three are priority.c's (#1243), for priority.py.
#               sdk/CMakeLists.txt adds this folder only when the 68k toolchain is there, as the sounds need it.
# Version:      0.6.0
# Created:      30-11-2026
# Modified:     30-12-2026 (0.6.0: the game2d_priority discs, #1243); 22-12-2026 (0.5.0: the game2d_rotmap_out discs, #857); 21-12-2026 (0.4.0: game2d_polygon, #872; game2d_mosaic_first and _second, #859; game2d_rotmap_far, #862; game2d_save, #858); 12-12-2026 (#716 game2d_sync, #719 game2d_rotated, #717 game2d_lines, game2d_mosaic, #718 game2d_effects, #721 game2d_blend, #720 game2d_rotmap); 08-12-2026 (#46 game2d_fields, game2d_hold; 02-12: #352 sheet_align, #423 pong_control's frame at 60)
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
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/../text/font.png" FORMAT font
		CHARS "${CMAKE_CURRENT_SOURCE_DIR}/../text/font.txt" GLYPH 8x16 WIDTHS NAME letters)
	saturn_add_asset(${_disc} "${_samples}/pcm/tone8.wav" FORMAT pcm NAME beep)
	saturn_add_sound_driver(${_disc})
endforeach()

# pong_control is the Pong sample with one number of its rules changed, what a paddle does to the ball: pong.py must
# fail from the first ball a paddle returns that the number sends elsewhere. At 60 frames a second (#357, #423) the
# script's first return, frame 78's, divides to the same slope by 3 and by 4, so the check fails at frame 147, after
# the second return; the rules' model in pong.py gives that frame by itself.
saturn_add_disc(pong_control
	SOURCES "${_samples}/pong/main.c"
	LIBRARIES game2d
	IP_TITLE "SATURN-FULLSET PONG CONTROL"
)
target_compile_definitions(pong_control PRIVATE HIT_DIVISOR=3)
saturn_add_asset(pong_control "${_samples}/pcm/tone8.wav" FORMAT pcm NAME tick)
saturn_add_asset(pong_control "${_samples}/pcm/tone16.wav" FORMAT pcm NAME point)
saturn_add_sound_driver(pong_control)

# The limits of limits.c, each with its number there.
foreach(_limit IN ITEMS "commands=1" "text_colors=2" "sprite_palettes=3" "sprite_vram=4" "sound_ram=6"
		"radius=7" "line=8" "color=9" "camera_left_on=10" "frame=11" "maps=12" "front_maps=13" "map_twice=14"
		"action=15" "map_vram=16" "map_stale=17" "sheet_align=18" "font_cache=19")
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
		saturn_add_asset(${_disc} "${_samples}/tiles/plane.png" FORMAT tile4)
		saturn_add_asset(${_disc} "${_samples}/tiles/big.png" FORMAT tile8 CELL 16)
		saturn_add_asset(${_disc} "${_samples}/pcm/tone8.wav" FORMAT pcm NAME beep)
		saturn_add_sound_driver(${_disc})
		# A sheet of 80-byte frames, padded to 20H by satasset and to 8 bytes by the past disc (#352).
		if(_name STREQUAL "sheet_align")
			saturn_add_asset(${_disc} "${_samples}/tiles/sheet.png" FORMAT sprite4 FRAME 12x10 NAME sheet4)
		endif()
		if(_name STREQUAL "font_cache")
			saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/../text/font.png" FORMAT font
				CHARS "${CMAKE_CURRENT_SOURCE_DIR}/../text/font.txt" GLYPH 8x16 WIDTHS CACHE 4 NAME letters)
		endif()
	endforeach()
endforeach()

# What features.py checks: the maps, cameras and animations (world.c), the scenes, actions and collisions (logic.c),
# the layers under it beside it (mixed.c), each with a control disc that changes one value, and the music (music.c).
foreach(_control IN ITEMS "game2d_world|" "game2d_world_control|CAMERA_STEP_X=8")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES world.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D WORLD")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${_samples}/tiles/sheet.png" FORMAT sprite4 FRAME 12x10 NAME sheet4)
	saturn_add_asset(${_disc} "${_samples}/tiles/plane.png" FORMAT tile4)
	saturn_add_asset(${_disc} "${_samples}/tiles/big.png" FORMAT tile8 CELL 16)
endforeach()
foreach(_control IN ITEMS "game2d_logic|" "game2d_logic_control|ACTION_BUTTONS=BUTTON_A")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES logic.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D LOGIC")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${_samples}/tiles/plane.png" FORMAT tile4)
endforeach()
foreach(_control IN ITEMS "game2d_mixed|" "game2d_mixed_control|UNDER=OVER")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES mixed.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D MIXED")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
endforeach()
# The text at the edges (#373): text_edges.c, and its control a dot of camera off. game2d_text_cache draws the font with
# widths from a cache of the three characters it shows (#1009).
foreach(_control IN ITEMS "game2d_text|" "game2d_text_control|TOP_CAMERA_X=2147483546"
		"game2d_text_cache|FONT_CHARACTERS=3")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES text_edges.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D TEXT")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/../text/font.png" FORMAT font
		CHARS "${CMAKE_CURRENT_SOURCE_DIR}/../text/font.txt" GLYPH 8x16 WIDTHS NAME letters)
endforeach()
# A tile map loaded in the middle of the game (#374): map_load.c's three scenarios, and the control of the first, the
# far map a dot off.
foreach(_control IN ITEMS "game2d_load|SCENARIO=1" "game2d_load_control|FAR_X=4" "game2d_load_enter|SCENARIO=2"
		"game2d_load_unload|SCENARIO=3")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES map_load.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D LOAD")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${_samples}/tiles/plane.png" FORMAT tile4)
	saturn_add_asset(${_disc} "${_samples}/tiles/big.png" FORMAT tile8 CELL 16)
endforeach()
# The meter beside libgame2d (#406): meter.c's five cases, which meter.py reads. The first two stop on libgame2d's
# asserts (today's code runs them on, with the meter's colours in the fourth palette), the next two on dbgio's and
# liblayer2d's, and the last runs with the meter shown.
foreach(_case IN ITEMS "meter_sprites=1" "sprites_meter=2" "maps_meter=3" "meter_maps=4" "shown=5")
	string(REPLACE "=" ";" _pair "${_case}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _number)
	set(_disc game2d_meter_${_name})
	saturn_add_disc(${_disc} SOURCES meter.c LIBRARIES game2d meter IP_TITLE "SATURN-FULLSET GAME2D METER")
	target_compile_definitions(${_disc} PRIVATE SCENARIO=${_number})
	saturn_add_asset(${_disc} "${_samples}/tiles/plane.png" FORMAT tile4)
endforeach()
# What the calls cost, for game2d.h (cost.py).
saturn_add_disc(game2d_cost SOURCES cost.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D COST")
saturn_add_sound_driver(game2d_cost)
saturn_add_asset(game2d_cost "${_samples}/tiles/sheet.png" FORMAT sprite4 FRAME 12x10 NAME sheet4)
saturn_add_asset(game2d_cost "${_samples}/tiles/plane.png" FORMAT tile4)
saturn_add_asset(game2d_cost "${_samples}/pcm/tone8.wav" FORMAT pcm NAME beep)

# The fields probe (fields.c, #46, #554): how many fields a frame of the Pong's court takes, and why, for a console
# photo; its control waits a field more before each endFrame, which fields.py must see.
foreach(_control IN ITEMS "game2d_fields|EXTRA_FIELD=0" "game2d_fields_control|EXTRA_FIELD=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES fields.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D FIELDS")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
endforeach()
# The hold probe (hold.c, #46): whether the console erases the displayed frame buffer in a field no FBCR write asked
# for, for a console photo; its control never stops drawing, and game2d_hold_erase puts the erase area back over the
# screen with no VBE, to tell the two readings of the first photo apart (hold.c).
foreach(_control IN ITEMS "game2d_hold|HOLD_CONTROL=0" "game2d_hold_control|HOLD_CONTROL=1"
		"game2d_hold_erase|HOLD_ERASE_SCREEN=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES hold.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D HOLD")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
endforeach()

# libgame2d's sounds with every slot taken (priority.c, #1243), which priority.py reads.
foreach(_control IN ITEMS "game2d_priority|SCENARIO=1" "game2d_priority_turned|SCENARIO=1,TURNED=1"
		"game2d_priority_takes|SCENARIO=2" "game2d_priority_over|SCENARIO=3" "game2d_priority_fit|SCENARIO=4")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	string(REPLACE "," ";" _definition "${_definition}")
	saturn_add_disc(${_disc} SOURCES priority.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D PRIORITY")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_sound_driver(${_disc})
	foreach(_sound IN ITEMS priority_a priority_b priority_long)
		saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/${_sound}.wav" FORMAT pcm NAME ${_sound})
	endforeach()
endforeach()

saturn_add_disc(game2d_music SOURCES music.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D MUSIC")
saturn_add_sound_driver(game2d_music)
saturn_add_asset(game2d_music "${_samples}/pcm/tone8.wav" FORMAT pcm NAME beep)
saturn_add_asset(game2d_music "${CMAKE_CURRENT_SOURCE_DIR}/../song/song.mid" FORMAT song
	SOUNDFONT "${CMAKE_CURRENT_SOURCE_DIR}/../song/song.sf2")

# setFrameSync's one field a frame (sync.c, #716), which sync.py reads; its controls draw the rectangle a frame ahead
# of the map (AHEAD) and wait a field more before each endFrame (EXTRA_FIELD).
foreach(_control IN ITEMS "game2d_sync|AHEAD=0" "game2d_sync_ahead|AHEAD=1" "game2d_sync_slow|EXTRA_FIELD=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES sync.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D SYNC")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/sync_map.png" FORMAT tile4)
endforeach()

# drawSpriteRotated (rotated.c, #719) with the Cheviman Ports logo, which rotated.py reads; its control turns every
# case 1024 steps more.
foreach(_control IN ITEMS "game2d_rotated|ANGLE_SHIFT=0" "game2d_rotated_control|ANGLE_SHIFT=1024")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES rotated.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D ROTATED")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/logo.png" FORMAT sprite16 FRAME 144x96)
endforeach()

# setTileMapLineScroll (lines.c, #717) in both syncs, which lines.py reads; its control moves the lines a line further
# than its rectangle. setTileMapMosaic (mosaic.c), which mosaic.py reads; its control draws blocks of 3.
foreach(_control IN ITEMS "game2d_lines|FIELD=1" "game2d_lines_list|FIELD=0" "game2d_lines_control|PHASE=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES lines.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D LINES")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/lines_map.png" FORMAT tile4)
endforeach()
# game2d_mosaic_first and _second shrink one over two maps (#859).
foreach(_control IN ITEMS "game2d_mosaic|SIZE=4" "game2d_mosaic_control|SIZE=3" "game2d_mosaic_first|SHOWN=0"
		"game2d_mosaic_second|SHOWN=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES mosaic.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D MOSAIC")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/mosaic_map.png" FORMAT tile8)
endforeach()

# #718's calls in one scene (effects.c), which effects.py reads, in both syncs; each control changes one call: the fog's
# share, the rectangle, the beam's lines and the gradient.
foreach(_control IN ITEMS "game2d_effects|CONTROL=0" "game2d_effects_field|FIELD=1" "game2d_effects_blend|CONTROL=1"
		"game2d_effects_rect|CONTROL=2" "game2d_effects_lines|CONTROL=3" "game2d_effects_sky|CONTROL=4")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES effects.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D EFFECTS")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/fog.png" FORMAT tile4)
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/panel.png" FORMAT tile4)
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/beam.png" FORMAT tile4)
endforeach()

# drawSpriteBlend (blend.c, #721), which blend.py reads: in both syncs, with four maps behind (the blend's number over
# the sprites'), and its control, the first sprite blended 8 32nds more.
foreach(_control IN ITEMS "game2d_blend|CONTROL=0" "game2d_blend_field|FIELD=1" "game2d_blend_four|FOUR=1"
		"game2d_blend_control|CONTROL=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES blend.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D BLEND")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/glow.png" FORMAT sprite8 FRAME 32x32)
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/ground.png" FORMAT tile4)
endforeach()

# The rotation map (rotmap.c, #720), which rotmap.py reads: turned in both syncs, as a floor, and its controls, VRAM-B1
# marked RBG0's (for --vdp2-reads) and the map turned 2 degrees more (for the frame); and the map drawn only at first, in
# both syncs, whose frame must have no RBG0; and its point drifting past 8192 dots (#862). The
# definitions of a disc are separated by commas. The game2d_rotmap_out discs pass the map's sides (#857): transparent
# past them in both syncs, as a floor, on a 2048 x 2048 map and drifting far; its control, repeating; and one that is
# transparent and then repeats again.
foreach(_control IN ITEMS "game2d_rotmap|CONTROL=0" "game2d_rotmap_field|FIELD=1" "game2d_rotmap_floor|FLOOR=1"
		"game2d_rotmap_reads|CONTROL=1" "game2d_rotmap_turn|CONTROL=2" "game2d_rotmap_hide|HIDE=1"
		"game2d_rotmap_hide_field|FIELD=1,HIDE=1" "game2d_rotmap_far|FAR=1" "game2d_rotmap_far_floor|FAR=1,FLOOR=1"
		"game2d_rotmap_out|OUTSIDE=1" "game2d_rotmap_out_field|OUTSIDE=1,FIELD=1"
		"game2d_rotmap_out_floor|OUTSIDE=1,FLOOR=1" "game2d_rotmap_out_big|OUTSIDE=1,BIG=1"
		"game2d_rotmap_out_far|OUTSIDE=1,FAR=1" "game2d_rotmap_out_repeat|OUTSIDE=2" "game2d_rotmap_out_back|OUTSIDE=3")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	string(REPLACE "," ";" _definition "${_definition}")
	saturn_add_disc(${_disc} SOURCES rotmap.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D ROTMAP")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	if(_disc STREQUAL "game2d_rotmap_out_big")
		saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/checker_big.png" FORMAT tile4)
	else()
		saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/checker.png" FORMAT tile4)
	endif()
	saturn_add_asset(${_disc} "${CMAKE_CURRENT_SOURCE_DIR}/band.png" FORMAT tile4)
endforeach()

# drawTriangle and drawQuad (polygon.c, #872), which polygon.py reads; the same corners through liblayer2d, whose frame
# must be the same, and the control, a corner moved 4 dots.
foreach(_control IN ITEMS "game2d_polygon|CONTROL=0" "game2d_polygon_direct|DIRECT=1" "game2d_polygon_control|CONTROL=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES polygon.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D POLYGON")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
endforeach()

# A high score kept in backup memory as game2d.h says a game saves (save.c, #858), which save_game.py runs three times.
saturn_add_disc(game2d_save SOURCES save.c LIBRARIES game2d IP_TITLE "SATURN-FULLSET GAME2D SAVE")
