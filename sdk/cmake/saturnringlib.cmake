# Name:         saturnringlib.cmake
# Description:  The folder SaturnRingLib's makefiles take SGL from (its modules/sgl), made of our libraries (#932)
# Version:      0.3.0
# Created:      21-12-2026
# Modified:     24-12-2026 (0.2.0: the sound driver, #935; libcodec, for the CPK functions, #936;
#               0.3.0: DRV/ and DSP/, the files a program with sound looks for on its disc, #935)
# Author:       Sebastian Toyos

# SaturnRingLib's saturnringlib/shared.mk names what it takes from that folder (SGLDIR): LIB/LIBSGL.A, LIBCD.A,
# SEGA_SYS.A, LIBCPK.A and LIBSND.A, sgl.linker, SRC/preloader.cxx, SRC/workarea.c, INC/ and IP.BIN. The target
# saturnringlib_sgl makes it at saturnringlib/sgl of the build tree, with nothing of SaturnRingLib's or of Sega's:
#
#   cmake --build <build> --target saturnringlib_sgl
#   make -C <SaturnRingLib>/Samples/<sample> SGLDIR=<build>/saturnringlib/sgl
#
# (or the folder copied as SaturnRingLib's modules/sgl). SaturnRingLib isn't changed. sdk/tests/srl_link.py links and
# boots its samples with it.
#
# DRV/ and DSP/ are the files shared.mk copies to the disc of a program with SRL_USE_SGL_SOUND_DRIVER, and DSP/'s one with
# SRL_ENABLE_FREQ_ANALYSIS: Sega's driver, its map and a DSP program. SaturnRingLib's srl_sound.hpp starts the sound only
# if the disc has them, and hands them to slInitSound and SND_MoveData. Janus's driver is in the program (sound-driver.a
# below) and so is the DSP program of its analysis. So each is here by its name with a line of ours that says so, which
# isn't an area map nor an effect to libsgl. A program with an effect of its own brings its map and its effect instead (#1019).

set(_srl_dir "${LIBJANUS_DIR}/libsgl")
set(_srl_out "${CMAKE_BINARY_DIR}/saturnringlib/sgl")

# Janus's side, in LIB/janus: libsgl.a beside LIBSGL.A would be the same file where names don't tell case.
set(_srl_built janus-crt0.o init.o sgl-layout.o libsgl.a libmic3d.a libcodec.a liblayer2d.a libtask.a libjanus.a)
list(TRANSFORM _srl_built PREPEND "${SATURN_JANUS_STAGE_BUILT}/")

# Janus's sound driver, which SGL's sound functions start (libsgl's snd.c), as an archive: only a program that calls them
# takes it. It needs the m68k-elf toolchain. Without one its place has an empty script, and a program with sound doesn't
# link, for janus_sound_driver_m68k.
saturn_m68k_found(_srl_m68k)
if(_srl_m68k)
	add_library(saturnringlib_sound STATIC EXCLUDE_FROM_ALL)
	set_target_properties(saturnringlib_sound PROPERTIES LINKER_LANGUAGE C)
	saturn_add_sound_driver(saturnringlib_sound)
	# saturn_add_m68k_program builds with everything; this one only with the folder.
	set_target_properties(saturnringlib_sound_sound_driver PROPERTIES EXCLUDE_FROM_ALL TRUE)
	set(_srl_driver "$<TARGET_FILE:saturnringlib_sound>")
	set(_srl_driver_target saturnringlib_sound)
else()
	set(_srl_driver "${_srl_dir}/srl/empty.ld")
	set(_srl_driver_target "")
endif()

# INC/: the headers a program on the SGL face includes, from libsgl's folder.
file(GLOB _srl_headers CONFIGURE_DEPENDS "${_srl_dir}/include/*.h")

# LIB/<name>.A: ld scripts (srl/libsgl.ld says why). LIBSGL.A has everything, the others nothing.
set(_srl_commands "")
foreach(_name IN ITEMS LIBCD.A SEGA_SYS.A LIBCPK.A LIBSND.A)
	list(APPEND _srl_commands COMMAND "${CMAKE_COMMAND}" -E copy "${_srl_dir}/srl/empty.ld" "${_srl_out}/LIB/${_name}")
endforeach()

# SRC/workarea.c is libsgl's, compiled with each program's sizes. It names libsgl's folder of headers, which is INC here.
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/saturnringlib/sl_def.h" CONTENT "#include <sl_def.h>\n" NEWLINE_STYLE UNIX)

# The IP.BIN: Janus's, with saturn_add_disc's defaults (saturn.cmake), whose boot stacks sgl.linker gives. One for every
# program, so the first read size is 0, saturn_add_disc's default too.
set(_srl_ip "${CMAKE_CURRENT_BINARY_DIR}/saturnringlib/ip")
add_custom_command(OUTPUT "${_srl_ip}/IP.BIN"
	COMMAND "${CMAKE_COMMAND}" -E make_directory "${_srl_ip}"
	COMMAND "${CMAKE_COMMAND}" "-DIP_SX_IN=${SATURN_IP_SX}" "-DIP_SX_OUT=${_srl_ip}/ip.sx"
		"-DFIRST_READ_BINARY=0.bin" -DIP_PRODUCT_ID=JANUS -DIP_VERSION=V1.000 -DIP_RELEASE_DATE=19940101
		-DIP_AREAS=JTUBKAEL -DIP_PERIPHERALS=JAMKST "-DIP_TITLE=SATURNRINGLIB ON JANUS"
		-DIP_MASTER_STACK_ADDR=0x06004000 -DIP_SLAVE_STACK_ADDR=0x06001E00
		-DIP_1ST_READ_ADDR=0x06004000 -DIP_1ST_READ_SIZE=0
		-P "${CMAKE_CURRENT_LIST_DIR}/saturn_make_ip.cmake"
	COMMAND "${SATURN_AS}" --fatal-warnings "-I${SATURN_IP_DIR}"
		-o "${_srl_ip}/ip.o" "${_srl_ip}/ip.sx"
	COMMAND "${CMAKE_C_COMPILER}" -nostdlib -m2 -mb -nostartfiles "-B${SATURN_JANUS_STAGE}/lib" -specs=ip.specs
		"${_srl_ip}/ip.o" -o "${_srl_ip}/IP.BIN"
	DEPENDS "${SATURN_IP_SX}" "${CMAKE_CURRENT_LIST_DIR}/saturn_make_ip.cmake"
		"${SATURN_JANUS_STAGE}/lib/ip.specs" "${SATURN_JANUS_STAGE}/lib/ldscripts/ip.x"
	COMMENT "IP.BIN of SaturnRingLib's programs"
	VERBATIM)

# The files of a program with sound, by the names srl_sound.hpp looks for (SaturnRingLib 796552f). A line each: a file of no
# bytes would be a disc's file with no sector.
set(_srl_sound "${CMAKE_CURRENT_BINARY_DIR}/saturnringlib/sound")
foreach(_file IN ITEMS DRV/SDDRVS.TSK DRV/BOOTSND.MAP DSP/3BANDANA.EXB)
	file(CONFIGURE OUTPUT "${_srl_sound}/${_file}" CONTENT "Janus's sound driver is in the program.\n" NEWLINE_STYLE UNIX)
endforeach()

file(GLOB _srl_scripts CONFIGURE_DEPENDS "${SATURN_JANUS_STAGE}/lib/ldscripts/*.x")
set(_srl_sources "${_srl_dir}/workarea.c" "${_srl_dir}/sgl_layout.h" "${_srl_dir}/srl/sgl.linker"
	"${_srl_dir}/srl/libsgl.ld" "${_srl_dir}/srl/empty.ld" "${_srl_dir}/srl/preloader.cxx")
add_custom_command(OUTPUT "${_srl_out}/made.txt"
	COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_srl_out}"
	COMMAND "${CMAKE_COMMAND}" -E make_directory "${_srl_out}/INC" "${_srl_out}/LIB/janus" "${_srl_out}/SRC/include"
	COMMAND "${CMAKE_COMMAND}" -E copy ${_srl_headers} "${_srl_out}/INC"
	COMMAND "${CMAKE_COMMAND}" -E copy ${_srl_built} "${_srl_out}/LIB/janus"
	COMMAND "${CMAKE_COMMAND}" -E copy "${_srl_driver}" "${_srl_out}/LIB/janus/sound-driver.a"
	COMMAND "${CMAKE_COMMAND}" -E copy_directory "${SATURN_JANUS_STAGE}/lib/ldscripts" "${_srl_out}/LIB/ldscripts"
	COMMAND "${CMAKE_COMMAND}" -E copy "${_srl_dir}/srl/libsgl.ld" "${_srl_out}/LIB/LIBSGL.A"
	COMMAND "${CMAKE_COMMAND}" -E copy_directory "${_srl_sound}" "${_srl_out}"
	${_srl_commands}
	COMMAND "${CMAKE_COMMAND}" -E copy "${_srl_dir}/workarea.c" "${_srl_dir}/sgl_layout.h" "${_srl_dir}/srl/preloader.cxx"
		"${_srl_out}/SRC"
	COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_BINARY_DIR}/saturnringlib/sl_def.h" "${_srl_out}/SRC/include"
	COMMAND "${CMAKE_COMMAND}" -E copy "${_srl_dir}/srl/sgl.linker" "${_srl_ip}/IP.BIN" "${_srl_out}"
	COMMAND "${CMAKE_COMMAND}" -E touch "${_srl_out}/made.txt"
	DEPENDS ${_srl_headers} ${_srl_built} ${_srl_scripts} ${_srl_sources} "${_srl_ip}/IP.BIN" ${_srl_driver_target}
	COMMENT "saturnringlib/sgl: the SGL folder of SaturnRingLib's makefiles, from our libraries"
	VERBATIM)
add_custom_target(saturnringlib_sgl DEPENDS "${_srl_out}/made.txt")
if(TARGET janus_stage)
	add_dependencies(saturnringlib_sgl janus_stage)
endif()
