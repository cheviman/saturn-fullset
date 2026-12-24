# Name:         CMakeLists.txt
# Description:  The benchmark's disc (#698): five fixed scenes, their time a frame on each SH-2 and the VDP1, the table on
#               the screen for a console and in VDP2 VRAM for sdk/tests/bench.py, which runs it and compares two builds.
#               It is part of the SDK's tree, as it draws samples/demo3d's scene with its own code and models.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

set(_sdk "${CMAKE_CURRENT_SOURCE_DIR}/../..")

# The load scene's files, in load.c's order: #34's sources (compress.py's CORPUS), and three of a game's size.
set(_sources
	"SPR4|samples/tiles/sheet.png|FORMAT sprite4 FRAME 12x10"
	"SPR8|samples/palette/cells256.png|FORMAT sprite8"
	"SPR16|samples/asset/picture.png|FORMAT sprite16"
	"TIL4|samples/tiles/plane.png|FORMAT tile4"
	"TIL8|samples/tiles/big.png|FORMAT tile8 CELL 16"
	"PCM8|samples/stream/long8.wav|FORMAT pcm"
	"PCM16|samples/pcm/tone16.wav|FORMAT pcm"
	"MESH|samples/viewer/model.obj|FORMAT mesh"
	"TITLE|samples/ember_tide/title.png|FORMAT tile8"
	"WATER|samples/ember_tide/water.png|FORMAT tile8"
	"VOICE|samples/music/voice.wav|FORMAT pcm"
)
set(_files "")
foreach(_source IN LISTS _sources)
	string(REPLACE "|" ";" _source "${_source}")
	list(GET _source 0 _name)
	list(GET _source 1 _path)
	list(GET _source 2 _words)
	separate_arguments(_words UNIX_COMMAND "${_words}")
	string(TOLOWER "bench_${_name}" _symbol)
	saturn_asset_file(_file "${_sdk}/${_path}" ${_words} NAME ${_name}.BIN SYMBOL ${_symbol})
	list(APPEND _files "${_file}")
endforeach()

# bench_still shows a frame of each scene and no times, for janus check (check/<scene>, README.md).
set(_discs bench bench_still)
foreach(_disc IN LISTS _discs)
	saturn_add_disc(${_disc}
		SOURCES main.c scenes.c load.c
		COMPRESSED ${_files}
		DISC_ORDER ${_files}
		LIBRARIES mic3d meter layer2d
		IP_TITLE "JANUS BENCHMARK"
	)
endforeach()
target_compile_definitions(bench_still PRIVATE BENCH_STILL=1)

# The demo's models, converted as its CMakeLists.txt does.
set(_models obelisk pyramid ring crystal)
foreach(_x 0 1 2 3)
	foreach(_z 0 1 2 3)
		list(APPEND _models ground${_x}${_z})
	endforeach()
endforeach()
foreach(_model IN LISTS _models)
	set(_sort "")
	if(_model MATCHES "^(obelisk|ring)$")
		set(_sort SORT SORT_TYPE_MIN)
	endif()
	foreach(_disc IN LISTS _discs)
		saturn_add_asset(${_disc} "${_sdk}/samples/demo3d/models/${_model}.obj" FORMAT mesh ${_sort})
	endforeach()
endforeach()
