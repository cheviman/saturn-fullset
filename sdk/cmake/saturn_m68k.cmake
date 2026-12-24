# Name:         saturn_m68k.cmake
# Description:  saturn_add_m68k_program(): a program for the SCSP's 68EC000, built with m68k-elf-gcc into a
#               flat binary that starts at sound RAM 0, vectors first; saturn_embed_m68k_program(): that
#               binary inside an SH-2 program, which copies it into sound RAM; saturn_add_sound_driver():
#               Janus's 68000 sound driver (sdk/sound) inside an SH-2 program, for libjanus's scsp_sound_*
#               API (#106). No shell.
# Version:      0.6.2
# Created:      21-11-2026
# Modified:     24-12-2026 (0.6.2: the sound driver in the program's size, #692), 22-12-2026 (0.6.1: paths keep a Windows short name, #20), 12-12-2026 (0.6.0: the package's m68k-elf, #657), 02-12-2026
# Author:       Sebastian Toyos

#   saturn_add_m68k_program(<name>
#   	SOURCES <files>...                # required: .c, .s, .S and .sx
#   	[COMPILE_OPTIONS <options>...]    # after the default ones, so a program's own -O wins
#   	[INCLUDE_DIRECTORIES <dirs>...]   # the caller's source folder is always one
#   	[LINKER_SCRIPT <file>])           # default: m68k-sound-ram.ld beside this file
#
# Writes <name>.elf, <name>.map and <name>.bin in <current binary folder>/<name>.m68k, and makes a target
# <name> that builds them. The link script puts the .vectors section at address 0: a source defines it.
#
#   saturn_embed_m68k_program(<program> <name>)
#
# <program> is a target saturn_add_disc (or saturn_add_program) made, <name> one saturn_add_m68k_program made,
# and it is called from the folder that made <program>. The binary goes in the program's .rodata as a builtin
# asset, between the symbols <name>_m68k and <name>_m68k_end (extern const uint8_t[] in C), and the program
# copies it into sound RAM before SMPC's SNDON.
#
#   saturn_add_sound_driver(<program>
#   	[COMPILE_OPTIONS <options>...])   # a test's driver models only (sdk/tests/sound_replay, #403)
#
# Builds Janus's sound driver (sdk/sound, installed in share/janus/sound) for <program> and puts it in the
# program's .rodata between janus_sound_driver_m68k and janus_sound_driver_m68k_end, which scsp_sound_init()
# copies into sound RAM. Called from the folder that made <program>, as saturn_embed_m68k_program. A program's
# driver takes no COMPILE_OPTIONS: they are for a test that builds the driver with one of its test macros
# (driver.c's SOUND_DRIVER_MODEL_CA_STALE and SOUND_DRIVER_TEST_CA_UNWAITED), which change what it does.
#
#   saturn_m68k_found(<var>)
#
# Sets <var> to TRUE when the 68k toolchain is where saturn_add_m68k_program looks for it, FALSE otherwise, and
# never stops the configure: for a folder of the SDK's own build that has a 68k program only when the toolchain is
# there (the stream sample, #175), since a project with no 68k program doesn't need it.
#
# The 68k toolchain is looked for in SATURN_M68K_TOOLCHAIN (a CMake variable or an environment variable); in an
# installed Janus, then in its m68k-elf folder, where the SDK's package holds it (#657); and by default where
# janus-build-scripts' crosstool-ng configuration installs it (CT_PREFIX_DIR): ~/.local/x-tools/m68k-elf. A project
# with no 68k program doesn't need it: it is looked for only when saturn_add_m68k_program is called.

include_guard(GLOBAL)

# Installed, this file is <prefix>/share/janus/cmake/saturn_m68k.cmake, beside JanusConfig.cmake (as sh2eb-elf.cmake
# tells an install from the repository), and the package's 68k toolchain is <prefix>/m68k-elf: a global property, since
# the functions below run in the scope of the folder that calls them, not this file's.
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/JanusConfig.cmake")
	get_filename_component(_saturn_m68k_packaged "${CMAKE_CURRENT_LIST_DIR}/../../../m68k-elf" ABSOLUTE)
	set_property(GLOBAL PROPERTY SATURN_M68K_PACKAGED "${_saturn_m68k_packaged}")
endif()

function(_saturn_m68k_tools)
	# Set here and not at this file's top: a function sees the variables of the folder that calls it, not those
	# of the folder that included this file (#99), and a project that adds sdk/ calls these from its own.
	# The prefix GNU's config.sub accepts: m68keb-elf is "machine 'm68keb-unknown' not recognized" (binutils
	# 2.44's and GCC 14.3.0's config.sub, 21-11-2026); the m68k is big endian only, so it has no eb variant
	# (docs/decisions.md).
	set(SATURN_M68K_PREFIX "m68k-elf")

	# The program's compile: the 68000's instruction set (the SCSP's 68EC000 is a 68000 without the external
	# address lines' extras: same instructions), no libc and no start files, since there is none (the
	# toolchain's configuration has LIBC none); libgcc for what the 68000 has no instruction for (32-bit
	# multiply and divide), and each function in its own section so --gc-sections drops what isn't called:
	# sound RAM is 512 KB for the driver and its samples.
	set(SATURN_M68K_COMPILE_FLAGS -m68000 -ffreestanding -ffunction-sections -fdata-sections -O2 -g
		-W -Wall -Wextra)
	# Code and data share sound RAM, one memory the 68000 reads and writes, so the image is one segment that is
	# readable, writable and executable: binutils 2.44 warns about that ("LOAD segment with RWX permissions"),
	# and here it is the hardware, not a mistake.
	set(SATURN_M68K_LINK_FLAGS -m68000 -nostdlib -nostartfiles -Wl,--gc-sections -Wl,--no-warn-rwx-segments)
	_saturn_m68k_lookup()
	if(NOT EXISTS "${_prefix}gcc${_exe}")
		message(FATAL_ERROR "No ${SATURN_M68K_PREFIX}-gcc in ${SATURN_M68K_TOOLCHAIN}/bin. Build the toolchain "
			"(sdk/toolchain/README.md) or point SATURN_M68K_TOOLCHAIN at it.")
	endif()
	set(SATURN_M68K_COMPILE_FLAGS ${SATURN_M68K_COMPILE_FLAGS} PARENT_SCOPE)
	set(SATURN_M68K_LINK_FLAGS ${SATURN_M68K_LINK_FLAGS} PARENT_SCOPE)
	set(_saturn_m68k_gcc "${_prefix}gcc${_exe}" PARENT_SCOPE)
	set(_saturn_m68k_objcopy "${_prefix}objcopy${_exe}" PARENT_SCOPE)
endfunction()

# The toolchain's root in SATURN_M68K_TOOLCHAIN (cached), and in the caller's scope _prefix (its tools' path less
# the tool's name) and _exe: a macro, so _saturn_m68k_tools and saturn_m68k_found look in the same place.
macro(_saturn_m68k_lookup)
	if(CMAKE_HOST_WIN32)
		set(_exe ".exe")
	else()
		set(_exe "")
	endif()
	get_property(_saturn_m68k_packaged GLOBAL PROPERTY SATURN_M68K_PACKAGED)
	if(NOT SATURN_M68K_TOOLCHAIN)
		if(DEFINED ENV{SATURN_M68K_TOOLCHAIN})
			set(SATURN_M68K_TOOLCHAIN "$ENV{SATURN_M68K_TOOLCHAIN}")
		elseif(_saturn_m68k_packaged AND EXISTS "${_saturn_m68k_packaged}/bin/${SATURN_M68K_PREFIX}-gcc${_exe}")
			set(SATURN_M68K_TOOLCHAIN "${_saturn_m68k_packaged}")
		elseif(DEFINED ENV{HOME})
			set(SATURN_M68K_TOOLCHAIN "$ENV{HOME}/.local/x-tools/${SATURN_M68K_PREFIX}")
		else()
			set(SATURN_M68K_TOOLCHAIN "$ENV{USERPROFILE}/.local/x-tools/${SATURN_M68K_PREFIX}")
		endif()
	endif()
	file(TO_CMAKE_PATH "${SATURN_M68K_TOOLCHAIN}" SATURN_M68K_TOOLCHAIN)
	set(SATURN_M68K_TOOLCHAIN "${SATURN_M68K_TOOLCHAIN}" CACHE PATH
		"The m68k-elf toolchain's root: its bin/ holds m68k-elf-gcc")
	set(_prefix "${SATURN_M68K_TOOLCHAIN}/bin/${SATURN_M68K_PREFIX}-")
endmacro()

function(saturn_m68k_found var)
	# The prefix as _saturn_m68k_tools sets it (config.sub's name, docs/decisions.md).
	set(SATURN_M68K_PREFIX "m68k-elf")
	_saturn_m68k_lookup()
	if(EXISTS "${_prefix}gcc${_exe}")
		set(${var} TRUE PARENT_SCOPE)
	else()
		set(${var} FALSE PARENT_SCOPE)
	endif()
endfunction()

function(saturn_add_m68k_program name)
	cmake_parse_arguments(PARSE_ARGV 1 arg "" "LINKER_SCRIPT" "SOURCES;COMPILE_OPTIONS;INCLUDE_DIRECTORIES")
	if(NOT arg_SOURCES)
		message(FATAL_ERROR "saturn_add_m68k_program(${name}): SOURCES is required")
	endif()
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_m68k_program(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	if(NOT arg_LINKER_SCRIPT)
		set(arg_LINKER_SCRIPT "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/m68k-sound-ram.ld")
	endif()
	cmake_path(ABSOLUTE_PATH arg_LINKER_SCRIPT BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _ld)
	_saturn_m68k_tools()

	set(_out "${CMAKE_CURRENT_BINARY_DIR}/${name}.m68k")
	file(MAKE_DIRECTORY "${_out}")
	set(_includes "-I${CMAKE_CURRENT_SOURCE_DIR}")
	foreach(_dir IN LISTS arg_INCLUDE_DIRECTORIES)
		get_filename_component(_dir "${_dir}" ABSOLUTE)
		list(APPEND _includes "-I${_dir}")
	endforeach()

	# The program's compiler is the SH-2's (the project's C, CXX and ASM are sh2eb-elf), so the 68k's
	# compile is a custom command per source, as libjanus's make files would run M68K_CC. The depfile
	# makes a header the source includes a dependency of its object.
	set(_objects "")
	set(_index 0)
	foreach(_src IN LISTS arg_SOURCES)
		cmake_path(ABSOLUTE_PATH _src BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _src)
		get_filename_component(_src_name "${_src}" NAME)
		# The index keeps two sources of the same name in different folders apart.
		set(_obj "${_out}/${_index}-${_src_name}.o")
		math(EXPR _index "${_index} + 1")
		add_custom_command(OUTPUT "${_obj}"
			COMMAND "${_saturn_m68k_gcc}" ${SATURN_M68K_COMPILE_FLAGS} ${arg_COMPILE_OPTIONS} ${_includes}
				-MD -MF "${_obj}.d" -c "${_src}" -o "${_obj}"
			DEPENDS "${_src}"
			DEPFILE "${_obj}.d"
			COMMENT "Compiling ${_src_name} for the 68000"
			VERBATIM)
		list(APPEND _objects "${_obj}")
	endforeach()

	set(_elf "${_out}/${name}.elf")
	set(_map "${_out}/${name}.map")
	set(_bin "${_out}/${name}.bin")
	add_custom_command(OUTPUT "${_elf}" "${_map}"
		COMMAND "${_saturn_m68k_gcc}" ${SATURN_M68K_LINK_FLAGS} -T "${_ld}" "-Wl,-Map,${_map}"
			${_objects} -lgcc -o "${_elf}"
		DEPENDS ${_objects} "${_ld}"
		COMMENT "Linking the 68000 program ${name}"
		VERBATIM)
	# The flat binary: the sections the link script put in sound RAM, from address 0, as the SH-2 copies
	# them. .bss isn't in it (NOLOAD): a program that has one clears it itself.
	add_custom_command(OUTPUT "${_bin}"
		COMMAND "${_saturn_m68k_objcopy}" -O binary "${_elf}" "${_bin}"
		DEPENDS "${_elf}"
		COMMENT "Writing ${name}.bin, sound RAM from address 0"
		VERBATIM)
	add_custom_target(${name} ALL DEPENDS "${_bin}")
	set_target_properties(${name} PROPERTIES SATURN_M68K_BINARY "${_bin}")
endfunction()

function(saturn_embed_m68k_program program name)
	if(NOT TARGET ${program})
		message(FATAL_ERROR "saturn_embed_m68k_program: no program '${program}' (saturn_add_disc makes it)")
	endif()
	if(NOT TARGET ${name})
		message(FATAL_ERROR "saturn_embed_m68k_program: no 68k program '${name}' (saturn_add_m68k_program makes it)")
	endif()
	get_target_property(_bin ${name} SATURN_M68K_BINARY)
	if(NOT _bin)
		message(FATAL_ERROR "saturn_embed_m68k_program: '${name}' is not a 68k program")
	endif()

	# The binary goes in as a builtin asset (#89): bin2o's object, whose symbols are <symbol> and <symbol>_end
	# with the SH-2's leading underscore, 4-aligned in .rodata, so <name>_m68k and <name>_m68k_end are what
	# the C side declares. saturn_add_disc's BUILTIN_ASSETS can't take it, since the program exists before
	# this is called; _saturn_builtin_asset is the same steps for a program saturn_add_disc already made. The
	# object depends on the binary, so a changed 68k program is linked in again.
	_saturn_builtin_asset(saturn_embed_m68k_program ${program} "${_bin}" ${name}_m68k)
	add_dependencies(${program} ${name})
endfunction()

function(saturn_add_sound_driver program)
	cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "COMPILE_OPTIONS")
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_sound_driver(${program}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	if(NOT TARGET ${program})
		message(FATAL_ERROR "saturn_add_sound_driver: no program '${program}' (saturn_add_disc makes it)")
	endif()
	if(NOT SATURN_JANUS_STAGE)
		message(FATAL_ERROR "saturn_add_sound_driver(${program}): SATURN_JANUS_STAGE is not set: the driver "
			"reads the mailbox's layout from Janus's scsp/sound.h")
	endif()
	# The driver's sources: sdk/sound in the repository, share/janus/sound in an installed Janus, both beside
	# this file's folder.
	get_filename_component(_sound "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../sound" ABSOLUTE)
	# One driver per program, built in the program's folder: a custom command's output reaches a target of
	# another folder only through Ninja, and a 1.5 KB program costs nothing to build twice.
	set(_driver ${program}_sound_driver)
	saturn_add_m68k_program(${_driver}
		SOURCES "${_sound}/vectors.sx" "${_sound}/driver.c"
		COMPILE_OPTIONS ${arg_COMPILE_OPTIONS}
		INCLUDE_DIRECTORIES "${_sound}" "${SATURN_JANUS_STAGE}/include/janus")
	# scsp/sound.h is read from the stage, which janus_stage fills; an installed Janus has no such target.
	if(TARGET janus_stage)
		add_dependencies(${_driver} janus_stage)
	endif()
	get_target_property(_bin ${_driver} SATURN_M68K_BINARY)
	# The symbols scsp_sound_init() copies from (libjanus's scsp_sound.c): one name for every program.
	_saturn_builtin_asset(saturn_add_sound_driver ${program} "${_bin}" janus_sound_driver_m68k)
	_saturn_size_line(${program} asset driver janus_sound_driver_m68k)
	add_dependencies(${program} ${_driver})
endfunction()
