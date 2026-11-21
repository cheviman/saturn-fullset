# Name:         saturn_m68k.cmake
# Description:  saturn_add_m68k_program(): a program for the SCSP's 68EC000, built with m68k-elf-gcc into a
#               flat binary that starts at sound RAM 0, vectors first; saturn_embed_m68k_program(): that
#               binary inside an SH-2 program, which copies it into sound RAM. No shell.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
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
# <program> is a target saturn_add_disc made, <name> one saturn_add_m68k_program made. The binary goes in
# the program's .rodata between the symbols <name>_m68k and <name>_m68k_end (extern const uint8_t[] in C),
# and the program copies it into sound RAM before SMPC's SNDON.
#
# The 68k toolchain is looked for in SATURN_M68K_TOOLCHAIN (a CMake variable or an environment variable),
# and by default where janus-build-scripts' crosstool-ng configuration installs it (CT_PREFIX_DIR):
# ~/.local/x-tools/m68k-elf. A project with no 68k program doesn't need it: it is looked for only when
# saturn_add_m68k_program is called.

include_guard(GLOBAL)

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
	if(CMAKE_HOST_WIN32)
		set(_exe ".exe")
	else()
		set(_exe "")
	endif()
	if(NOT SATURN_M68K_TOOLCHAIN)
		if(DEFINED ENV{SATURN_M68K_TOOLCHAIN})
			set(SATURN_M68K_TOOLCHAIN "$ENV{SATURN_M68K_TOOLCHAIN}")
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
	if(NOT EXISTS "${_prefix}gcc${_exe}")
		message(FATAL_ERROR "No ${SATURN_M68K_PREFIX}-gcc in ${SATURN_M68K_TOOLCHAIN}/bin. Build the toolchain "
			"(sdk/toolchain/README.md) or point SATURN_M68K_TOOLCHAIN at it.")
	endif()
	set(SATURN_M68K_COMPILE_FLAGS ${SATURN_M68K_COMPILE_FLAGS} PARENT_SCOPE)
	set(SATURN_M68K_LINK_FLAGS ${SATURN_M68K_LINK_FLAGS} PARENT_SCOPE)
	set(_saturn_m68k_gcc "${_prefix}gcc${_exe}" PARENT_SCOPE)
	set(_saturn_m68k_objcopy "${_prefix}objcopy${_exe}" PARENT_SCOPE)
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
	get_filename_component(_ld "${arg_LINKER_SCRIPT}" ABSOLUTE)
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
		get_filename_component(_src "${_src}" ABSOLUTE)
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

	#? A file linked into a program is #89's (saturn_add_disc's own way to link a file in, bin2o style):
	#? until it is there, the binary goes in through an assembly file of its own with .incbin, which the
	#? SH-2's assembler reads at assembly time. When #89 lands, this becomes a call to it.
	# The SH-2's C symbols carry a leading underscore (sh-elf's USER_LABEL_PREFIX), so <name>_m68k in C
	# is _<name>_m68k here. Aligned to 4 so the program can copy it in longs or words.
	set(_sx "${CMAKE_CURRENT_BINARY_DIR}/${name}.m68k/${name}_m68k.sx")
	file(CONFIGURE OUTPUT "${_sx}" CONTENT "\
/* Written by saturn_embed_m68k_program (sdk/cmake/saturn_m68k.cmake): ${name}.bin, the 68000 program. */
	.section .rodata.${name}_m68k, \"a\"
	.balign 4
	.global _${name}_m68k
_${name}_m68k:
	.incbin \"${_bin}\"
	.global _${name}_m68k_end
_${name}_m68k_end:
" @ONLY)
	target_sources(${program} PRIVATE "${_sx}")
	# .incbin is no dependency the compiler reports, so the binary is named as one: a changed 68k program
	# assembles the file again. CMake's ASM takes .s and .S, not .sx (libjanus's own .sx files go through
	# custom commands), so the language is said; gcc reads .sx as assembly through the preprocessor.
	set_source_files_properties("${_sx}" TARGET_DIRECTORY ${program} PROPERTIES LANGUAGE ASM
		OBJECT_DEPENDS "${_bin}")
	add_dependencies(${program} ${name})
endfunction()
