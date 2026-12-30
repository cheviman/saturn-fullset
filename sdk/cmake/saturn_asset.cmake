# Name:         saturn_asset.cmake
# Description:  saturn_add_asset(): a source asset the build converts into the program with satasset, for a Saturn
#               program (saturn.cmake, whose header says its options) and for one of the PC (saturn_host.cmake, #27);
#               saturn_asset_file(): the same conversion as a file for a Saturn program's disc (#913);
#               saturn_add_model_cost(): a disc that measures a model (#1048);
#               saturn_add_button_art(): the Saturn's buttons as pictures (#1191)
# Version:      0.20.0
# Created:      21-12-2026 (from saturn.cmake 0.21.0)
# Modified:     30-12-2026 (0.20.0: a mesh's ambient light darkened where the model stands round a corner, OCCLUSION, #1247, and multiplied into
#               its lookup tables, LIGHT_TABLES, #1245);
#               30-12-2026 (0.19.0: a mesh's textured faces with a character drawn for each, BAKE, BAKE_BEND and BAKE_DENSITY, #699);
#               30-12-2026 (0.18.1: the buttons' and the model cost's folders in a project that adds the SDK as a
#               subdirectory, #1191);
#               29-12-2026 (0.18.0: each call that makes a header notes it on the program, for its overlays, #1217);
#               29-12-2026 (0.17.0: the options of FORMAT bones, its depfile, and the words of other formats
#               refused by name, #1196);
#               29-12-2026 (0.16.0: the Saturn's buttons, saturn_add_button_art, #1191);
#               27-12-2026 (0.15.0: several pictures into one tile set, MAPS, #1077);
#               27-12-2026 (0.14.0: RELOAD, and what janus reload reads of each asset, #28);
#               27-12-2026 (0.13.0: a mesh converted again when its decisions appear, #1049);
#               27-12-2026 (0.12.0: a mesh's costs in <symbol>.costs.json and its budget, MAX_FACES and MAX_MS, #1050);
#               26-12-2026 (0.11.0: a mesh seen from a fixed side, VIEW and FIXED, and saturn_add_model_cost, #1048);
#               26-12-2026 (0.10.0: a mesh animated by its points, FRAMES, ANIMATION, ANIMATION_FRAMES, FRAME_BITS and FRAME_NORMALS, #1047);
#               24-12-2026 (0.9.0: a mesh's levels of detail, LEVEL_FACES and LEVEL_ERROR, #1015);
#               24-12-2026 (0.8.0: a mesh lit by a list of lamps, LAMPS, #957; in fewer commands, OPTIMIZE, OPTIMIZE_MATERIAL and WARP, #699; its colour modes, COLORS and COLORS_MATERIAL, #704);
#               24-12-2026 (0.7.0: Tiled's, LDtk's and Aseprite's files, LAYER, LEVEL, HZ and PLANE, #691; ONLY, CACHE and ENCODING, #696);
#               24-12-2026 (0.6.0: a tracker's module as a song, VOICES, #707); 24-12-2026 (0.5.0: each asset in the list of the program's size, #692); 24-12-2026 (0.4.0: saturn_asset_file, a converted asset as a file for the disc, #913);
#               22-12-2026 (0.3.0: a sound's use, USE, #50); 22-12-2026 (0.2.1: paths keep a Windows short name, #20;
#               0.2.0: LOSS, SILENCE and LOOP, #974)
# Author:       Sebastian Toyos

# What a sound is for, USE (#50): the format, the most its rate and its channels may be, from the table of
# docs/decisions.md ("A setting for each use"). menu: a menu has both SH-2s and the drive to itself; game: 256 kbps,
# beside the game; voice: 32 kHz mono, which speech measured better at than 22.05; effect: PCM in sound RAM, at the
# source's own rate (what band an effect needs is its own, and RATE auto picks a rate from it). Sets <prefix>_format,
# _rate and _channels in the caller; _rate is empty for effect. who names the caller in the error.
function(_saturn_audio_use who use prefix)
	if(use STREQUAL "menu")
		set(_setting qoa 44100 2)
	elseif(use STREQUAL "game")
		set(_setting qoa 39600 2)
	elseif(use STREQUAL "voice")
		set(_setting qoa 32000 1)
	elseif(use STREQUAL "effect")
		set(_setting pcm "" 1)
	else()
		message(FATAL_ERROR "${who}: USE '${use}' isn't one of menu, game, voice and effect")
	endif()
	list(GET _setting 0 _format)
	list(GET _setting 1 _rate)
	list(GET _setting 2 _channels)
	set(${prefix}_format ${_format} PARENT_SCOPE)
	set(${prefix}_rate "${_rate}" PARENT_SCOPE)
	set(${prefix}_channels ${_channels} PARENT_SCOPE)
endfunction()

# What both functions below do with the words the conversion takes: macros, which read the caller's arg_ variables and
# set its own. who names the caller in an error.
macro(_saturn_asset_use who)
	# USE gives FORMAT, RATE and CHANNELS; RATE and CHANNELS given win.
	if(DEFINED arg_USE)
		_saturn_audio_use("${who}" "${arg_USE}" _use)
		if(arg_FORMAT AND NOT arg_FORMAT STREQUAL _use_format)
			message(FATAL_ERROR "${who}: USE ${arg_USE} is FORMAT ${_use_format}, not ${arg_FORMAT}")
		endif()
		set(arg_FORMAT ${_use_format})
		if(NOT DEFINED arg_RATE AND _use_rate)
			set(arg_RATE ${_use_rate})
		endif()
		if(NOT DEFINED arg_CHANNELS)
			set(arg_CHANNELS ${_use_channels})
		endif()
	endif()
endmacro()

# Refuses, by the name the caller wrote, a word that isn't the format's (#1196): satasset would name its own flag, and the
# files FRAMES or VIEW name would be dependencies of a conversion that never takes them.
function(_saturn_asset_words who)
	# Here and not at the file's top: a caller in another folder sees the functions, not the file's variables (#99)
	# The words that only FORMAT bones takes (#1196), and those of the other formats, which it refuses
	set(_SATURN_BONES_WORDS SCALE STEP DARKEST LOST SHAPE_MATERIAL)
	set(_SATURN_NOT_BONES_WORDS NO_FLIP WIDTHS FIXED BAKE CELL FRAME CHARS ONLY CACHE PLANE LAYER LEVEL HZ ENCODING GLYPH SIZE
		LEVELS THRESHOLD SOUNDFONT VOICES USE LOSS SILENCE LOOP CHANNELS SORT COLORS OPTIMIZE BAKE_BEND BAKE_DENSITY LAMPS OCCLUSION LIGHT_TABLES LEVEL_ERROR ANIMATION_FRAMES
		FRAME_BITS FRAME_NORMALS VIEW MAX_FACES MAX_MS LANGUAGES MAPS MAP_LAYERS MAP_LEVELS SORT_MATERIAL COLORS_MATERIAL
		OPTIMIZE_MATERIAL LEVEL_FACES FRAMES)
	if(arg_FORMAT STREQUAL "bones")
		foreach(_word IN LISTS _SATURN_NOT_BONES_WORDS)
			# NO_FLIP, WIDTHS, FIXED and BAKE are always defined, FALSE when not given
			if(_word MATCHES "^(NO_FLIP|WIDTHS|FIXED|BAKE)$")
				if(NOT arg_${_word})
					continue()
				endif()
			elseif(NOT DEFINED arg_${_word})
				continue()
			endif()
			message(FATAL_ERROR "${who}: ${_word} is not for FORMAT bones")
		endforeach()
		# saturn_add_asset lets a word with no value pass, which would leave the model at the default without a word
		foreach(_word IN ITEMS ${_SATURN_BONES_WORDS} ANIMATION RATE WARP)
			if(_word IN_LIST arg_KEYWORDS_MISSING_VALUES)
				message(FATAL_ERROR "${who}: ${_word} takes a value")
			endif()
		endforeach()
	else()
		foreach(_word IN LISTS _SATURN_BONES_WORDS)
			if(DEFINED arg_${_word} OR _word IN_LIST arg_KEYWORDS_MISSING_VALUES)
				message(FATAL_ERROR "${who}: ${_word} is for FORMAT bones")
			endif()
		endforeach()
		list(LENGTH arg_ANIMATION _count)
		if(_count GREATER 1)
			message(FATAL_ERROR "${who}: ANIMATION goes once but for FORMAT bones")
		endif()
	endif()
endfunction()

# _options, satasset's, and _maps, the pictures MAPS names
macro(_saturn_asset_options who)
	_saturn_asset_words("${who}")
	# satasset's options; it refuses one its format doesn't take, so a wrong pairing fails the build.
	set(_options "")
	if(arg_CELL)
		list(APPEND _options --cell ${arg_CELL})
	endif()
	if(arg_NO_FLIP)
		list(APPEND _options --no-flip)
	endif()
	if(arg_FRAME)
		list(APPEND _options --frame ${arg_FRAME})
	endif()
	# A map's, and an editor's file's (#691). DEFINED: a layer can be called "0" or "off".
	if(arg_PLANE)
		list(APPEND _options --plane ${arg_PLANE})
	endif()
	if(DEFINED arg_LAYER)
		list(APPEND _options --layer "${arg_LAYER}")
	endif()
	if(DEFINED arg_LEVEL)
		list(APPEND _options --level "${arg_LEVEL}")
	endif()
	if(arg_HZ)
		list(APPEND _options --hz ${arg_HZ})
	endif()
	# The other pictures of a tile set (#1077), each with its own layer and level after it.
	set(_maps "")
	set(_map_names "")
	foreach(_pairs IN ITEMS MAPS MAP_LAYERS MAP_LEVELS)
		set(_left "${arg_${_pairs}}")
		while(NOT _left STREQUAL "")
			list(LENGTH _left _count)
			if(_count LESS 2)
				message(FATAL_ERROR "${who}: ${_pairs} takes pairs, a map's name and its picture, layer or level")
			endif()
			list(POP_FRONT _left _map _value)
			if(_pairs STREQUAL "MAPS")
				list(APPEND _map_names "${_map}")
			elseif(NOT _map IN_LIST _map_names)
				message(FATAL_ERROR "${who}: ${_pairs} names ${_map}, which isn't a map of MAPS")
			endif()
			set(_${_pairs}_${_map} "${_value}")
		endwhile()
	endforeach()
	foreach(_map IN LISTS _map_names)
		cmake_path(ABSOLUTE_PATH _MAPS_${_map} BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _picture)
		list(APPEND _maps "${_picture}")
		list(APPEND _options --map "${_map}" "${_picture}")
		if(DEFINED _MAP_LAYERS_${_map})
			list(APPEND _options --layer "${_MAP_LAYERS_${_map}}")
		endif()
		if(DEFINED _MAP_LEVELS_${_map})
			list(APPEND _options --level "${_MAP_LEVELS_${_map}}")
		endif()
	endforeach()
	if(arg_GLYPH)
		list(APPEND _options --glyph ${arg_GLYPH})
	endif()
	if(arg_WIDTHS)
		list(APPEND _options --widths)
	endif()
	if(arg_SIZE)
		list(APPEND _options --size ${arg_SIZE})
	endif()
	# A font's and the strings' (#696, saturn_text.cmake).
	set(_only "")
	if(arg_ONLY)
		cmake_path(ABSOLUTE_PATH arg_ONLY BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _only)
		list(APPEND _options --only "${_only}")
	endif()
	if(DEFINED arg_CACHE)
		list(APPEND _options --cache ${arg_CACHE})
	endif()
	if(arg_ENCODING)
		list(APPEND _options --encoding ${arg_ENCODING})
	endif()
	if(arg_LEVELS)
		list(APPEND _options --levels ${arg_LEVELS})
	endif()
	if(arg_THRESHOLD)
		list(APPEND _options --threshold ${arg_THRESHOLD})
	endif()
	if(arg_RATE OR (arg_FORMAT STREQUAL "bones" AND DEFINED arg_RATE))
		list(APPEND _options --rate ${arg_RATE})
	endif()
	# DEFINED: a loop from sample 0 is LOOP 0, false to if(). A level of 0 goes too, for satasset to refuse.
	foreach(_option IN ITEMS LOSS SILENCE LOOP)
		if(DEFINED arg_${_option})
			string(TOLOWER ${_option} _flag)
			list(APPEND _options --${_flag} ${arg_${_option}})
		endif()
	endforeach()
	if(arg_CHANNELS)
		list(APPEND _options --channels ${arg_CHANNELS})
	endif()
	if(arg_SORT)
		list(APPEND _options --sort ${arg_SORT})
	endif()
	if(arg_COLORS)
		list(APPEND _options --colors ${arg_COLORS})
	endif()
	if(arg_OPTIMIZE)
		list(APPEND _options --optimize ${arg_OPTIMIZE})
	endif()
	if(DEFINED arg_WARP)
		list(APPEND _options --warp ${arg_WARP})
	endif()
	if(arg_BAKE)
		list(APPEND _options --bake)
	endif()
	if(DEFINED arg_BAKE_BEND)
		list(APPEND _options --bake-bend ${arg_BAKE_BEND})
	endif()
	if(DEFINED arg_BAKE_DENSITY)
		list(APPEND _options --bake-density ${arg_BAKE_DENSITY})
	endif()
	if(arg_LAMPS)
		cmake_path(ABSOLUTE_PATH arg_LAMPS BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
		list(APPEND _options --lamps "${arg_LAMPS}")
	endif()
	if(DEFINED arg_OCCLUSION)
		list(APPEND _options --occlusion ${arg_OCCLUSION})
	endif()
	if(DEFINED arg_LIGHT_TABLES)
		list(APPEND _options --light-tables ${arg_LIGHT_TABLES})
	endif()
	if(DEFINED arg_LEVEL_FACES)
		list(JOIN arg_LEVEL_FACES "," _faces)
		list(APPEND _options --level-faces ${_faces})
	endif()
	if(DEFINED arg_LEVEL_ERROR)
		list(APPEND _options --level-error ${arg_LEVEL_ERROR})
	endif()
	# The files a mesh takes beside its source: its frames after the first (#1047) and its view (#1048).
	set(_mesh_files "")
	foreach(_file IN LISTS arg_FRAMES)
		cmake_path(ABSOLUTE_PATH _file BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
		list(APPEND _mesh_files "${_file}")
		list(APPEND _options --frame "${_file}")
	endforeach()
	if(arg_VIEW)
		cmake_path(ABSOLUTE_PATH arg_VIEW BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
		list(APPEND _mesh_files "${arg_VIEW}")
		list(APPEND _options --view "${arg_VIEW}")
	endif()
	if(arg_FIXED)
		list(APPEND _options --fixed)
	endif()
	# The model's decisions (#1049), which satasset finds by itself: here for the build to convert again when they first
	# appear, or go. The name's own brackets aren't a pattern.
	if(arg_FORMAT STREQUAL "mesh")
		string(REGEX REPLACE "([][*?])" "[\\1]" _decisions "${_src}.decisions")
		file(GLOB _decisions CONFIGURE_DEPENDS "${_decisions}")
		list(APPEND _mesh_files ${_decisions})
	endif()
	# A model of bones' own (#1196). DEFINED: 0 is a value, for satasset to take or refuse.
	foreach(_option IN ITEMS SCALE STEP DARKEST LOST)
		if(DEFINED arg_${_option})
			string(TOLOWER ${_option} _flag)
			list(APPEND _options --${_flag} ${arg_${_option}})
		endif()
	endforeach()
	# A list: a model of bones keeps each animation named
	foreach(_animation IN LISTS arg_ANIMATION)
		list(APPEND _options --animation "${_animation}")
	endforeach()
	# DEFINED: a value can be "0" or "off".
	foreach(_option IN ITEMS ANIMATION_FRAMES FRAME_BITS FRAME_NORMALS MAX_FACES MAX_MS)
		if(DEFINED arg_${_option})
			string(TOLOWER ${_option} _flag)
			string(REPLACE "_" "-" _flag ${_flag})
			list(APPEND _options --${_flag} "${arg_${_option}}")
		endif()
	endforeach()
	# The pairs of SORT_MATERIAL, COLORS_MATERIAL, OPTIMIZE_MATERIAL and SHAPE_MATERIAL, each a material and what it takes:
	# satasset checks the names, the pairs are counted here.
	foreach(_pairs IN ITEMS SORT_MATERIAL COLORS_MATERIAL OPTIMIZE_MATERIAL SHAPE_MATERIAL)
		list(LENGTH arg_${_pairs} _count)
		math(EXPR _odd "${_count} % 2")
		if(_odd)
			message(FATAL_ERROR "${who}: ${_pairs} takes pairs, a material and its sort type, colour mode, level or shape")
		endif()
		string(TOLOWER ${_pairs} _flag)
		string(REPLACE "_" "-" _flag ${_flag})
		# satasset's is --shape
		string(REPLACE "shape-material" "shape" _flag ${_flag})
		# By index, not while(list): a material named OFF or 0 would end a while.
		if(_count GREATER 0)
			math(EXPR _last "${_count} - 2")
			foreach(_i RANGE 0 ${_last} 2)
				math(EXPR _j "${_i} + 1")
				list(GET arg_${_pairs} ${_i} _material)
				list(GET arg_${_pairs} ${_j} _value)
				list(APPEND _options --${_flag} ${_material} ${_value})
			endforeach()
		endif()
	endforeach()
endmacro()

# What janus reload (tools/janus/reload.c, #28) reads to convert an asset again: a JSON file in the build's janus_reload
# folder, with its name, satasset's command line, the files it reads and the file with the converted bytes. @OUT@ stands
# for where the build writes, before the extension, which janus reload replaces with a folder of its own: the build's
# files stay the build's. The folder is made again at each configure, so an asset that is gone leaves nothing.
function(_saturn_reload_file owner symbol out data)
	cmake_parse_arguments(PARSE_ARGV 4 arg "" "" "COMMAND;INPUTS")
	set(_folder "${CMAKE_BINARY_DIR}/janus_reload")
	get_property(_begun GLOBAL PROPERTY SATURN_RELOAD_BEGUN)
	if(NOT _begun)
		file(REMOVE_RECURSE "${_folder}")
		set_property(GLOBAL PROPERTY SATURN_RELOAD_BEGUN ON)
	endif()
	set(_json "{}")
	string(JSON _json SET "${_json}" name "\"${symbol}\"")
	string(JSON _json SET "${_json}" program "\"${owner}\"")
	string(JSON _json SET "${_json}" data "\"@OUT@${data}\"")
	foreach(_list IN ITEMS COMMAND INPUTS)
		string(TOLOWER ${_list} _key)
		string(JSON _json SET "${_json}" ${_key} "[]")
		set(_i 0)
		foreach(_word IN LISTS arg_${_list})
			string(REPLACE "${out}" "@OUT@" _word "${_word}")
			string(REPLACE "\\" "\\\\" _word "${_word}")
			string(REPLACE "\"" "\\\"" _word "${_word}")
			string(JSON _json SET "${_json}" ${_key} ${_i} "\"${_word}\"")
			math(EXPR _i "${_i} + 1")
		endforeach()
	endforeach()
	file(WRITE "${_folder}/${owner}.${symbol}.json" "${_json}\n")
endfunction()

function(saturn_add_asset name source)
	cmake_parse_arguments(PARSE_ARGV 2 arg "NO_FLIP;WIDTHS;FIXED;BAKE;RELOAD"
		"FORMAT;NAME;CELL;FRAME;CHARS;ONLY;CACHE;PLANE;LAYER;LEVEL;HZ;ENCODING;GLYPH;SIZE;LEVELS;THRESHOLD;SOUNDFONT;VOICES;USE;RATE;LOSS;SILENCE;LOOP;CHANNELS;SORT;COLORS;OPTIMIZE;WARP;BAKE_BEND;BAKE_DENSITY;LAMPS;OCCLUSION;LIGHT_TABLES;LEVEL_ERROR;ANIMATION_FRAMES;FRAME_BITS;FRAME_NORMALS;VIEW;MAX_FACES;MAX_MS;SCALE;STEP;DARKEST;LOST"
		"LANGUAGES;MAPS;MAP_LAYERS;MAP_LEVELS;SORT_MATERIAL;COLORS_MATERIAL;OPTIMIZE_MATERIAL;LEVEL_FACES;FRAMES;ANIMATION;SHAPE_MATERIAL")
	if(NOT TARGET ${name})
		message(FATAL_ERROR "saturn_add_asset(${name}): no program '${name}'; call saturn_add_disc or saturn_add_program first")
	endif()
	_saturn_asset_use("saturn_add_asset(${name})")
	if(NOT arg_FORMAT)
		message(FATAL_ERROR "saturn_add_asset(${name}): FORMAT is required")
	endif()
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_asset(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
	if(NOT arg_NAME)
		get_filename_component(arg_NAME "${_src}" NAME_WE)
	endif()
	if(NOT arg_NAME MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
		message(FATAL_ERROR "saturn_add_asset(${name}): '${arg_NAME}' is not a C identifier; pass NAME")
	endif()

	# A program of the PC (saturn_host.cmake): the same C arrays, compiled by the PC's compiler.
	get_target_property(_host ${name} SATURN_HOST_PROGRAM)
	if(arg_RELOAD AND _host)
		message(FATAL_ERROR "saturn_add_asset(${name}): RELOAD is for a Saturn's program: one of the PC has no pc_link.h")
	endif()
	if(arg_RELOAD AND NOT arg_FORMAT MATCHES "^(rgb555|pal4|pal8|tile4|tile8|sprite4|sprite8|sprite16|font)$")
		message(FATAL_ERROR "saturn_add_asset(${name}): RELOAD is for pictures and fonts, not ${arg_FORMAT}; "
			"saturn_asset_file's files are taken again without it, when the program registers them (docs/pc-link.md)")
	endif()

	find_program(SATURN_SATASSET satasset HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATASSET)
		message(FATAL_ERROR "satasset not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()

	_saturn_asset_options("saturn_add_asset(${name})")
	# A font and strings read the font's characters too; strings, every language's PO file. satasset refuses an
	# option its format doesn't take, but not a file, so these are checked here.
	set(_chars "")
	if(arg_FORMAT STREQUAL "font" OR arg_FORMAT STREQUAL "strings")
		if(NOT arg_CHARS)
			message(FATAL_ERROR "saturn_add_asset(${name}): FORMAT ${arg_FORMAT} needs CHARS <characters file>")
		endif()
		cmake_path(ABSOLUTE_PATH arg_CHARS BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _chars)
	elseif(arg_CHARS)
		message(FATAL_ERROR "saturn_add_asset(${name}): CHARS is for FORMAT font and strings")
	endif()
	set(_languages "")
	foreach(_po IN LISTS arg_LANGUAGES)
		cmake_path(ABSOLUTE_PATH _po BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _po)
		list(APPEND _languages "${_po}")
	endforeach()
	if(_languages AND NOT arg_FORMAT STREQUAL "strings")
		message(FATAL_ERROR "saturn_add_asset(${name}): LANGUAGES is for FORMAT strings")
	endif()
	# A song reads its instruments from a SoundFont, or has its own when it is a tracker's module (#707), and the program's
	# sound driver's image: the tool warns when the song doesn't fit in the sound RAM the driver leaves (#107), so the
	# driver is made first.
	set(_soundfont "")
	set(_driver_bin "")
	set(_driver_target "")
	if(arg_FORMAT STREQUAL "song")
		# satasset tells a module by what is in the file; here only what a .mid needs is known.
		if(NOT arg_SOUNDFONT AND _src MATCHES "\\.([Mm][Ii][Dd][Ii]?|[Ss][Mm][Ff])$")
			message(FATAL_ERROR "saturn_add_asset(${name}): FORMAT song needs SOUNDFONT <file.sf2> for a .mid")
		endif()
		if(NOT _host AND NOT TARGET ${name}_sound_driver)
			message(FATAL_ERROR "saturn_add_asset(${name}): FORMAT song needs the program's sound driver: call "
				"saturn_add_sound_driver(${name}) first")
		endif()
		if(arg_SOUNDFONT)
			cmake_path(ABSOLUTE_PATH arg_SOUNDFONT BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE
				OUTPUT_VARIABLE _soundfont)
			list(APPEND _options --soundfont "${_soundfont}")
		endif()
		if(DEFINED arg_VOICES)
			list(APPEND _options --voices ${arg_VOICES})
		endif()
		# A program of the PC has no sound driver, and no sound RAM to measure the song against.
		if(NOT _host)
			set(_driver_target ${name}_sound_driver)
			get_target_property(_driver_bin ${_driver_target} SATURN_M68K_BINARY)
			list(APPEND _options --driver "${_driver_bin}")
		endif()
	elseif(arg_SOUNDFONT OR DEFINED arg_VOICES)
		message(FATAL_ERROR "saturn_add_asset(${name}): SOUNDFONT and VOICES are for FORMAT song")
	endif()

	# The generated files live in the program's own folder of the build, never beside the source.
	set(_dir "${CMAKE_CURRENT_BINARY_DIR}/${name}.assets")

	# A sound is a file of its own, linked as it is: no C source.
	if(arg_FORMAT STREQUAL "qoa")
		if(_host)
			message(FATAL_ERROR "saturn_add_asset(${name}): FORMAT qoa is linked by the Saturn's tools; "
				"a program of the PC (saturn_add_host) doesn't take it")
		endif()
		add_custom_command(OUTPUT "${_dir}/${arg_NAME}.qoa" "${_dir}/${arg_NAME}.h"
			COMMAND "${CMAKE_COMMAND}" -E make_directory "${_dir}"
			COMMAND "${SATURN_SATASSET}" qoa "${_src}" "${_dir}/${arg_NAME}.qoa" "${_dir}/${arg_NAME}.h" ${arg_NAME}
				${_options}
			DEPENDS "${_src}" "${SATURN_SATASSET}"
			COMMENT "Asset ${arg_NAME} (qoa) of ${name}"
			VERBATIM)
		# The header is a source, so it is there before the program's own files are compiled.
		target_sources(${name} PRIVATE "${_dir}/${arg_NAME}.h")
		set_property(TARGET ${name} APPEND PROPERTY SATURN_PROGRAM_HEADERS "${_dir}/${arg_NAME}.h")
		target_include_directories(${name} PRIVATE "${_dir}")
		_saturn_builtin_asset("saturn_add_asset" ${name} "${_dir}/${arg_NAME}.qoa" ${arg_NAME})
		_saturn_size_line(${name} asset qoa ${arg_NAME})
		return()
	endif()

	# A model reads files its OBJ names (mtllib): satasset lists them in a depfile, so changing a material
	# converts the model again, as changing the OBJ does. A map's tile sets and their pictures, and an LDtk project's
	# levels, are the same (#691).
	set(_depfile "")
	string(TOLOWER "${_src};${_maps}" _lower)
	if(arg_FORMAT MATCHES "^(mesh|bones)$" OR (_lower MATCHES "\\.(tmj|tmx|ldtk|ase|aseprite)(;|$)"
			AND NOT arg_FORMAT MATCHES "^(font|strings|pcm|qoa|song)$"))
		list(APPEND _options --depfile "${_dir}/${arg_NAME}.d")
		set(_depfile DEPFILE "${_dir}/${arg_NAME}.d")
	endif()
	# What the model costs (#1050), written before a budget stops the build.
	if(arg_FORMAT STREQUAL "mesh")
		list(APPEND _options --costs "${_dir}/${arg_NAME}.costs.json")
	endif()
	# satasset's command: font has the characters file after the sheet; strings has it first and the PO files
	# after the symbol, the source among them first.
	if(arg_FORMAT STREQUAL "font")
		set(_command "${SATURN_SATASSET}" font "${_src}" "${_chars}" "${_dir}/${arg_NAME}.c" "${_dir}/${arg_NAME}.h"
			${arg_NAME} ${_options})
	elseif(arg_FORMAT STREQUAL "strings")
		set(_command "${SATURN_SATASSET}" strings "${_chars}" "${_dir}/${arg_NAME}.c" "${_dir}/${arg_NAME}.h"
			${arg_NAME} "${_src}" ${_languages} ${_options})
	else()
		set(_command "${SATURN_SATASSET}" ${arg_FORMAT} "${_src}" "${_dir}/${arg_NAME}.c" "${_dir}/${arg_NAME}.h"
			${arg_NAME} ${_options})
	endif()
	set(_bin "")
	if(arg_RELOAD)
		list(INSERT _command 1 --reload)
		set(_bin "${_dir}/${arg_NAME}.bin")
		_saturn_reload_file(${name} ${arg_NAME} "${_dir}/${arg_NAME}" .bin COMMAND ${_command} INPUTS "${_src}" ${_maps} ${_chars} ${_only})
	endif()
	add_custom_command(OUTPUT "${_dir}/${arg_NAME}.c" "${_dir}/${arg_NAME}.h" ${_bin}
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_dir}"
		COMMAND ${_command}
		DEPENDS "${_src}" ${_maps} ${_mesh_files} ${_chars} ${_only} ${_languages} ${_soundfont} ${_driver_bin} ${_driver_target} "${SATURN_SATASSET}"
		${_depfile}
		COMMENT "Asset ${arg_NAME} (${arg_FORMAT}) of ${name}"
		VERBATIM)
	target_sources(${name} PRIVATE "${_dir}/${arg_NAME}.c")
	# The header the command makes beside the .c: the program's overlays compile after it (saturn.cmake, #1217).
	set_property(TARGET ${name} APPEND PROPERTY SATURN_PROGRAM_HEADERS "${_dir}/${arg_NAME}.h")
	target_include_directories(${name} PRIVATE "${_dir}")
	if(NOT _host)
		_saturn_size_line(${name} asset ${arg_FORMAT} ${arg_NAME})
	endif()
endfunction()

# A converted asset as a file for the disc (#913), with satasset --disc; saturn.cmake's header says how it is used.
function(saturn_asset_file variable source)
	set(_who "saturn_asset_file(${source})")
	cmake_parse_arguments(PARSE_ARGV 2 arg "NO_FLIP;WIDTHS;FIXED;BAKE"
		"FORMAT;NAME;CELL;FRAME;CHARS;ONLY;PLANE;LAYER;LEVEL;ENCODING;GLYPH;SIZE;LEVELS;THRESHOLD;SOUNDFONT;VOICES;USE;RATE;LOSS;SILENCE;LOOP;CHANNELS;SORT;COLORS;OPTIMIZE;WARP;BAKE_BEND;BAKE_DENSITY;LAMPS;OCCLUSION;LIGHT_TABLES;LEVEL_ERROR;ANIMATION_FRAMES;FRAME_BITS;FRAME_NORMALS;VIEW;MAX_FACES;MAX_MS;SCALE;STEP;DARKEST;LOST;SYMBOL"
		"MAPS;MAP_LAYERS;MAP_LEVELS;SORT_MATERIAL;COLORS_MATERIAL;OPTIMIZE_MATERIAL;LEVEL_FACES;FRAMES;ANIMATION;SHAPE_MATERIAL")
	_saturn_asset_use("${_who}")
	if(NOT arg_NAME OR NOT arg_FORMAT OR arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
		message(FATAL_ERROR "${_who}: it takes NAME <file>, FORMAT <format> (or USE) and saturn_add_asset's words for it, "
			"and SYMBOL <symbol> if wanted")
	endif()
	if(arg_FORMAT STREQUAL "qoa")
		message(FATAL_ERROR "${_who}: a QOA is a file as it is: saturn_qoa_file")
	elseif(arg_FORMAT STREQUAL "strings")
		message(FATAL_ERROR "${_who}: FORMAT strings is linked into the program: saturn_add_asset")
	elseif(arg_FORMAT MATCHES "^(objects|grid|animation)$")
		message(FATAL_ERROR "${_who}: FORMAT ${arg_FORMAT} is a table linked into the program: saturn_add_asset")
	endif()
	cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
	if(NOT arg_SYMBOL)
		get_filename_component(arg_SYMBOL "${_src}" NAME_WE)
	endif()
	if(NOT arg_SYMBOL MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
		message(FATAL_ERROR "${_who}: '${arg_SYMBOL}' is not a C identifier; pass SYMBOL")
	endif()

	find_program(SATURN_SATASSET satasset HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATASSET)
		message(FATAL_ERROR "satasset not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()

	_saturn_asset_options("${_who}")
	set(_inputs "${_src}" ${_maps} ${_mesh_files} ${_only})
	foreach(_file IN ITEMS CHARS SOUNDFONT)
		if(arg_${_file})
			cmake_path(ABSOLUTE_PATH arg_${_file} BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
			list(APPEND _inputs "${arg_${_file}}")
		endif()
	endforeach()
	set(_chars "")
	if(arg_FORMAT STREQUAL "font")
		if(NOT arg_CHARS)
			message(FATAL_ERROR "${_who}: FORMAT font needs CHARS <characters file>")
		endif()
		set(_chars "${arg_CHARS}")
	elseif(arg_CHARS)
		message(FATAL_ERROR "${_who}: CHARS is for FORMAT font")
	endif()
	# No --driver: the file belongs to no program yet, so there is no sound driver to measure the song against.
	if(arg_FORMAT STREQUAL "song")
		if(NOT arg_SOUNDFONT AND _src MATCHES "\\.([Mm][Ii][Dd][Ii]?|[Ss][Mm][Ff])$")
			message(FATAL_ERROR "${_who}: FORMAT song needs SOUNDFONT <file.sf2> for a .mid")
		endif()
		if(arg_SOUNDFONT)
			list(APPEND _options --soundfont "${arg_SOUNDFONT}")
		endif()
		if(DEFINED arg_VOICES)
			list(APPEND _options --voices ${arg_VOICES})
		endif()
	elseif(arg_SOUNDFONT OR DEFINED arg_VOICES)
		message(FATAL_ERROR "${_who}: SOUNDFONT and VOICES are for FORMAT song")
	endif()

	set(_dir "${CMAKE_CURRENT_BINARY_DIR}/asset_files")
	set(_out "${_dir}/${arg_NAME}")
	set(_header "${_dir}/${arg_SYMBOL}.h")
	set(_depfile "")
	# As saturn_add_asset's: the files a model, a map or a project names.
	string(TOLOWER "${_src};${_maps}" _lower)
	if(arg_FORMAT MATCHES "^(mesh|bones)$" OR (_lower MATCHES "\\.(tmj|tmx|ldtk|ase|aseprite)(;|$)" AND NOT arg_FORMAT MATCHES "^(font|pcm|song)$"))
		list(APPEND _options --depfile "${_out}.d")
		set(_depfile DEPFILE "${_out}.d")
	endif()
	# Its two outputs have other names than the "@OUT@ and an extension" of _saturn_reload_file, and the header's name is
	# not in the bytes: the command is written with them.
	set(_again ${_options})
	if(_depfile)
		list(TRANSFORM _again REPLACE "^.*\\.d$" "@OUT@.d" AT -1)
	endif()
	_saturn_reload_file(files ${arg_SYMBOL} "@OUT@" .bin COMMAND "${SATURN_SATASSET}" --disc ${arg_FORMAT} "${_src}" ${_chars}
		"@OUT@.bin" "@OUT@.h" ${arg_SYMBOL} ${_again} INPUTS ${_inputs})
	# After it: janus reload's conversion leaves the build's costs as they are.
	if(arg_FORMAT STREQUAL "mesh")
		list(APPEND _options --costs "${_dir}/${arg_SYMBOL}.costs.json")
	endif()
	add_custom_command(OUTPUT "${_out}" "${_header}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_dir}"
		COMMAND "${SATURN_SATASSET}" --disc ${arg_FORMAT} "${_src}" ${_chars} "${_out}" "${_header}" ${arg_SYMBOL}
			${_options}
		DEPENDS ${_inputs} "${SATURN_SATASSET}"
		${_depfile}
		COMMENT "Asset file ${arg_NAME} (${arg_FORMAT})"
		VERBATIM)
	# By the file's path: saturn_add_disc gives the header to the program (_saturn_asset_headers).
	set_property(GLOBAL PROPERTY "SATURN_ASSET_HEADER:${_out}" "${_header}")
	set_property(GLOBAL PROPERTY "SATURN_ASSET_KIND:${_out}" ${arg_FORMAT} ${arg_SYMBOL})
	set(${variable} "${_out}" PARENT_SCOPE)
endfunction()

# saturn_add_disc's: the header of each of its files that saturn_asset_file made, for the program to include, and what
# satsym size is told of it (#692).
function(_saturn_asset_headers name)
	foreach(_file IN LISTS ARGN)
		cmake_path(ABSOLUTE_PATH _file BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
		get_property(_header GLOBAL PROPERTY "SATURN_ASSET_HEADER:${_file}")
		if(_header)
			cmake_path(GET _header PARENT_PATH _dir)
			target_sources(${name} PRIVATE "${_header}")
			set_property(TARGET ${name} APPEND PROPERTY SATURN_PROGRAM_HEADERS "${_header}")
			target_include_directories(${name} PRIVATE "${_dir}")
			get_property(_kind GLOBAL PROPERTY "SATURN_ASSET_KIND:${_file}")
			_saturn_size_line(${name} file ${_kind} "${_header}")
		endif()
	endforeach()
endfunction()

# A disc that measures a model (#1048, #1050); saturn.cmake's header says how it is used. Its program is beside cmake/ in the
# repository and in an installed Janus.
function(saturn_add_model_cost name source)
	set(SATURN_COST_DIR "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../cost")
	if(NOT "VIEW" IN_LIST ARGN OR "NAME" IN_LIST ARGN OR "FORMAT" IN_LIST ARGN)
		message(FATAL_ERROR "saturn_add_model_cost(${name}): it takes VIEW <file> and saturn_add_asset's words for a mesh, "
			"but NAME and FORMAT")
	endif()
	saturn_add_disc(${name}
		SOURCES "${SATURN_COST_DIR}/model_cost.c"
		LIBRARIES mic3d meter
	)
	saturn_add_asset(${name} "${source}" FORMAT mesh NAME model ${ARGN})
endfunction()

# The Saturn's buttons as art (#1191); saturn.cmake's header says how it is used. The sheets and button_art.h are beside
# cmake/ in the repository and in an installed Janus.
# The function takes the folder by itself too: a project that brings the SDK in with add_subdirectory() doesn't see this
# file's variable.
set(SATURN_BUTTON_ART_DIR "${CMAKE_CURRENT_LIST_DIR}/../art/buttons")
function(saturn_add_button_art name)
	set(SATURN_BUTTON_ART_DIR "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../art/buttons")
	cmake_parse_arguments(PARSE_ARGV 1 arg "PAD" "SIZE" "STYLES")
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_button_art(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	if(NOT arg_STYLES AND NOT arg_PAD)
		message(FATAL_ERROR "saturn_add_button_art(${name}): STYLES fill, outline or both, PAD, or the two")
	endif()
	if(NOT DEFINED arg_SIZE)
		set(arg_SIZE 16)
	endif()
	if(NOT arg_SIZE MATCHES "^(16|24|32)$")
		message(FATAL_ERROR "saturn_add_button_art(${name}): SIZE is 16, 24 or 32, not ${arg_SIZE}; "
			"art/buttons/make_buttons.py --size draws the sheets at another one, for saturn_add_asset")
	endif()
	math(EXPR _wide "2 * ${arg_SIZE}")
	foreach(_style IN LISTS arg_STYLES)
		if(NOT _style MATCHES "^(fill|outline)$")
			message(FATAL_ERROR "saturn_add_button_art(${name}): STYLES '${_style}' isn't fill or outline")
		endif()
		saturn_add_asset(${name} "${SATURN_BUTTON_ART_DIR}/${_style}_${arg_SIZE}.png" FORMAT sprite4
			FRAME ${arg_SIZE}x${arg_SIZE} NAME button_art_${_style})
		saturn_add_asset(${name} "${SATURN_BUTTON_ART_DIR}/${_style}_start_${arg_SIZE}.png" FORMAT sprite4
			FRAME ${_wide}x${arg_SIZE} NAME button_art_${_style}_start)
	endforeach()
	# The frames' sizes are make_buttons.py's PAD and PIECES.
	if(arg_PAD)
		saturn_add_asset(${name} "${SATURN_BUTTON_ART_DIR}/pad.png" FORMAT sprite4 FRAME 280x184 NAME button_art_pad)
		saturn_add_asset(${name} "${SATURN_BUTTON_ART_DIR}/pad_keys.png" FORMAT sprite4 FRAME 32x24
			NAME button_art_pad_keys)
		saturn_add_asset(${name} "${SATURN_BUTTON_ART_DIR}/pad_shoulders.png" FORMAT sprite4 FRAME 80x40
			NAME button_art_pad_shoulders)
	endif()
	target_include_directories(${name} PRIVATE "${SATURN_BUTTON_ART_DIR}")
endfunction()
