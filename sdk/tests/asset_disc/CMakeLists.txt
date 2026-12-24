# Name:         CMakeLists.txt
# Description:  sdk/tests/asset_disc.py's project (#913): the same sources converted twice, linked into the program
#               (saturn_add_asset) and as files of its disc (saturn_asset_file), in every format a file can have, two of
#               them packed; and the control, the same program that damages what it reads.
# Version:      0.5.0
# Created:      24-12-2026
# Modified:     24-12-2026 (0.5.0: a mesh with levels of detail, #1015); 24-12-2026 (0.4.0: a mesh with groups of lamps, #1010); 24-12-2026 (0.3.0: a mesh that carries its light, #957); 24-12-2026 (0.2.0: a mesh with lookup tables and a colour bank, #704)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/overlay is the same): SATURN_SDK is the repository's sdk/ folder.
#   cmake -S sdk/tests/asset_disc -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(asset_disc LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# <symbol> <file on the disc> <source, from sdk/> <saturn_add_asset's words>: main.c's table has the same.
set(_assets
	"picture|PICTURE.RGB|samples/asset/picture.png|FORMAT rgb555"
	"cells4|CELLS4.PAL|samples/palette/cells16.png|FORMAT pal4"
	"cells8|CELLS8.PAL|samples/palette/cells256.png|FORMAT pal8"
	"plane|PLANE.TIL|samples/tiles/plane.png|FORMAT tile4"
	"big|BIG.TIL|samples/tiles/big.png|FORMAT tile8 CELL 16"
	"sheet|SHEET.SPR|samples/tiles/sheet.png|FORMAT sprite4 FRAME 12x10"
	"sprite8|SPRITE8.SPR|samples/palette/cells256.png|FORMAT sprite8"
	"sprite16|SPRITE16.SPR|samples/asset/picture.png|FORMAT sprite16"
	"glyphs|GLYPHS.FNT|tests/font_file/fonts/PixelOperator.ttf|FORMAT font CHARS ${SATURN_SDK}/tests/font_file/outline/chars.txt SIZE 16 WIDTHS"
	"house|HOUSE.MSH|tests/model/house.obj|FORMAT mesh SORT SORT_TYPE_MAX"
	"model|MODEL.MSH|samples/viewer/model.obj|FORMAT mesh"
	"colors|COLORS.MSH|tests/mic3d/texture_colors.obj|FORMAT mesh COLORS 16 COLORS_MATERIAL window 256"
	"lit|LIT.MSH|tests/mic3d/baked_vertex.gltf|FORMAT mesh"
	"lamps|LAMPS.MSH|tests/mic3d/lamps_room.obj|FORMAT mesh COLORS 16 LAMPS ${SATURN_SDK}/tests/mic3d/lamps_room.txt"
	"cask|CASK.MSH|tests/mic3d/reduce_cask.obj|FORMAT mesh LAMPS ${SATURN_SDK}/tests/mic3d/reduce_cask.txt LEVEL_FACES 100 66 28 LEVEL_ERROR 2"
	"tone16|TONE16.PCM|samples/pcm/tone16.wav|FORMAT pcm"
	"tone8|TONE8.PCM|samples/pcm/tone8.wav|USE effect"
	"tune|TUNE.SNG|tests/song/song.mid|FORMAT song SOUNDFONT ${SATURN_SDK}/tests/song/song.sf2"
)

set(_files "")
set(_packed "")
foreach(_asset IN LISTS _assets)
	string(REPLACE "|" ";" _asset "${_asset}")
	list(GET _asset 0 _symbol)
	list(GET _asset 1 _name)
	list(GET _asset 2 _source)
	list(GET _asset 3 _words)
	separate_arguments(_words UNIX_COMMAND "${_words}")
	saturn_asset_file(_file "${SATURN_SDK}/${_source}" ${_words} NAME ${_name} SYMBOL ${_symbol})
	# A picture and a model packed, read with fs_load().
	if(_symbol MATCHES "^(plane|model)$")
		list(APPEND _packed "${_file}")
	else()
		list(APPEND _files "${_file}")
	endif()
endforeach()

foreach(_disc IN ITEMS asset_disc asset_disc_control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		FILES ${_files}
		COMPRESSED ${_packed}
		LIBRARIES bcl mic3d
		IP_TITLE "SATURN-FULLSET ASSET DISC")
	saturn_add_sound_driver(${_disc})
	foreach(_asset IN LISTS _assets)
		string(REPLACE "|" ";" _asset "${_asset}")
		list(GET _asset 0 _symbol)
		list(GET _asset 2 _source)
		list(GET _asset 3 _words)
		separate_arguments(_words UNIX_COMMAND "${_words}")
		saturn_add_asset(${_disc} "${SATURN_SDK}/${_source}" ${_words} NAME linked_${_symbol})
	endforeach()
endforeach()
target_compile_definitions(asset_disc_control PRIVATE ASSET_DISC_CONTROL)
