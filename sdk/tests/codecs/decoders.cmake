# Name:         decoders.cmake
# Description:  The codecs test's decoders (#50), for its discs and its host programs alike: codecs_add_decoder()
#               gives a target the sources of one, with its third-party files' heap counted (alloc.h).
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# The candidates' sources, checkouts outside the repository (audio_codecs.py gets them and names their commits).
foreach(_var IN ITEMS CODECS_TREMOR CODECS_OGG CODECS_DR_LIBS)
	if(NOT IS_DIRECTORY "${${_var}}")
		message(FATAL_ERROR "${_var} is not a folder: '${${_var}}' (audio_codecs.py sets it)")
	endif()
endforeach()

# qoa_c is the portable C of libcodec's decoder, the one its SH-2 assembly is measured against.
set(CODECS_DECODERS qoa qoa_c vorbis flac)
set(CODECS_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(codecs_add_decoder target decoder)
	set(_dir "${CODECS_DIR}")
	set(_codec "${CODECS_DIR}/../../janus/libcodec")
	set(_third_party "")
	set(_include "")
	if(decoder STREQUAL "qoa" OR decoder STREQUAL "qoa_c")
		# libcodec's own files, with their C when there is no SH-2 or qoa_c asks for it.
		target_sources(${target} PRIVATE "${_dir}/dec_qoa.c" "${_codec}/qoa.c")
		set(_include "${_codec}")
		if(decoder STREQUAL "qoa_c")
			target_compile_definitions(${target} PRIVATE CODEC_QOA_C)
		elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^sh")
			target_sources(${target} PRIVATE "${_codec}/qoa_sh2.sx")
			set_source_files_properties("${_codec}/qoa_sh2.sx" PROPERTIES LANGUAGE ASM)
		endif()
	elseif(decoder STREQUAL "vorbis")
		# Tremor's main branch, with libogg for the pages and the bits.
		foreach(_file IN ITEMS block codebook floor0 floor1 info mapping0 mdct registry res012 sharedbook synthesis
				vorbisfile window)
			list(APPEND _third_party "${CODECS_TREMOR}/${_file}.c")
		endforeach()
		list(APPEND _third_party "${CODECS_OGG}/src/bitwise.c" "${CODECS_OGG}/src/framing.c")
		set(_include "${_dir}/config" "${CODECS_OGG}/include" "${CODECS_TREMOR}")
		target_sources(${target} PRIVATE "${_dir}/dec_vorbis.c")
	elseif(decoder STREQUAL "none")
		target_sources(${target} PRIVATE "${_dir}/dec_none.c")
	elseif(decoder STREQUAL "flac")
		set(_third_party "${_dir}/dec_flac.c")
		set(_include "${CODECS_DR_LIBS}")
	else()
		message(FATAL_ERROR "codecs_add_decoder: no decoder '${decoder}'")
	endif()

	target_sources(${target} PRIVATE ${_third_party} "${_dir}/alloc.c")
	target_include_directories(${target} PRIVATE "${_dir}" ${_include})
	# Each third party's code as it is, with its warnings off, and its heap counted.
	if(MSVC)
		set(_options "/W0;/FI${_dir}/alloc.h;/DCODECS_ALLOC_TAKE")
	else()
		set(_options "-w;-include;${_dir}/alloc.h;-DCODECS_ALLOC_TAKE")
	endif()
	if(_third_party)
		set_property(SOURCE ${_third_party} APPEND PROPERTY COMPILE_OPTIONS ${_options})
	endif()
endfunction()
