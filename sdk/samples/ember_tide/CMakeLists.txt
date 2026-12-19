# Name:         CMakeLists.txt
# Description:  EMBER TIDE (#664), the SDK 0.1's 2D game, written with libgame2d alone: its disc, and the control
#               disc whose frames each wait a field more (EMBER_CONTROL), for sdk/tests/game2d/ember_tide.py's
#               measure of the frame rate. The pictures are make_art.py's, the sounds and songs make_audio.py's,
#               all CC0 and committed. sdk/CMakeLists.txt adds this folder only when the 68k toolchain is there
#               (saturn_m68k_found), as the sound driver needs it. Its check/ folder is janus check's (#658):
#               janus check sdk/samples/ember_tide --disc <build>/samples/ember_tide/ember_tide.cue
#               It also builds on its own against an installed Janus, as a project janus new makes (demo3d's way):
#               copy this folder, give it the template's presets, and cmake --preset saturn; the package's check
#               (tools/package/clean_check.py) builds it that way and compares its A.BIN with the tree's.
# Version:      0.1.1
# Created:      17-12-2026
# Modified:     19-12-2026 (0.1.1: on its own against an installed Janus, #664), 17-12-2026
# Author:       Sebastian Toyos

# On its own, the project and the installed Janus; in the SDK's tree, sdk/CMakeLists.txt has done both. The sound
# driver's 68000 program is built with the m68k-elf toolchain the package ships beside it.
if(NOT COMMAND saturn_add_disc)
	cmake_minimum_required(VERSION 3.21)
	project(ember_tide LANGUAGES C CXX ASM)
	find_package(Janus 0.1 REQUIRED)
endif()

foreach(_disc IN ITEMS ember_tide ember_tide_control)
	saturn_add_disc(${_disc}
		SOURCES main.c play.c
		LIBRARIES game2d
		IP_TITLE "EMBER TIDE"
	)
	saturn_add_sound_driver(${_disc})

	# The sprites: 16 colours each (sprite4), but the explosion's 256 (sprite8), the only sheet drawSpriteBlend
	# takes.
	saturn_add_asset(${_disc} player.png FORMAT sprite4 FRAME 32x24)
	saturn_add_asset(${_disc} shot.png FORMAT sprite4 FRAME 16x8)
	saturn_add_asset(${_disc} charge.png FORMAT sprite4 FRAME 32x32)
	saturn_add_asset(${_disc} bullet.png FORMAT sprite4 FRAME 8x8)
	saturn_add_asset(${_disc} gull.png FORMAT sprite4 FRAME 32x16)
	saturn_add_asset(${_disc} mine.png FORMAT sprite4 FRAME 24x24)
	saturn_add_asset(${_disc} ray.png FORMAT sprite4 FRAME 32x24)
	saturn_add_asset(${_disc} explosion.png FORMAT sprite8 FRAME 32x32)
	saturn_add_asset(${_disc} item.png FORMAT sprite4 FRAME 16x16)
	saturn_add_asset(${_disc} boss.png FORMAT sprite4 FRAME 96x96)
	saturn_add_asset(${_disc} boss_arm.png FORMAT sprite4)
	saturn_add_asset(${_disc} logo.png FORMAT sprite4)

	# The stage's tile maps, and the rotation screen's two: the title's emblem (60 colours, tile8) and the water,
	# water.png and not floor.png: satasset names the symbol after the file, and floor is the C library's.
	#? satasset takes a C library name without a word (s11-ember's proposal 2).
	saturn_add_asset(${_disc} sky_far.png FORMAT tile4)
	saturn_add_asset(${_disc} sea.png FORMAT tile4)
	saturn_add_asset(${_disc} cliffs.png FORMAT tile4)
	saturn_add_asset(${_disc} fog.png FORMAT tile4)
	saturn_add_asset(${_disc} title.png FORMAT tile8)
	saturn_add_asset(${_disc} water.png FORMAT tile4)

	# The sounds, and the songs on one SoundFont; their names apart from the sprites' of the same file names.
	saturn_add_asset(${_disc} shot.wav FORMAT pcm NAME shot_snd)
	saturn_add_asset(${_disc} charge.wav FORMAT pcm NAME charge_snd)
	saturn_add_asset(${_disc} boom.wav FORMAT pcm NAME boom)
	saturn_add_asset(${_disc} hit.wav FORMAT pcm NAME hit)
	saturn_add_asset(${_disc} item.wav FORMAT pcm NAME item_snd)
	saturn_add_asset(${_disc} title.mid FORMAT song NAME title_song SOUNDFONT ember.sf2)
	saturn_add_asset(${_disc} tide.mid FORMAT song NAME tide SOUNDFONT ember.sf2)
	saturn_add_asset(${_disc} over.mid FORMAT song NAME over SOUNDFONT ember.sf2)
endforeach()
target_compile_definitions(ember_tide_control PRIVATE EMBER_CONTROL=1)
