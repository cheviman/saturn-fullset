# Name:         CMakeLists.txt
# Description:  The CA probe (#403): the 68000's probe (probe.c) in an SH-2 program that loads it and shows what it
#               read, built twice: sound_ca, the probe as the console runs it, and sound_ca_model, the control, whose
#               probe gives the last play's CA for its first SCA_MODEL_STALE reads after a key on. sdk/tests/sound_ca.py
#               configures it and runs both on the native; sound_ca's disc is the one for the console.
# Version:      0.1.0
# Created:      05-12-2026
# Modified:     05-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/sound_replay is: the probe needs the 68000's toolchain, which the SDK's own
# build doesn't.
#   cmake -S sdk/tests/sound_ca -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sound_ca LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The model's stale reads: driver.c's own model gives 4 (sound_replay, #403).
set(SCA_MODEL_STALE 4)

# Each disc and its probe's options, in sound_ca.py's order.
set(_discs sound_ca "" sound_ca_model "-DSCA_MODEL_STALE=${SCA_MODEL_STALE}")
while(_discs)
	list(POP_FRONT _discs _disc _options)
	saturn_add_m68k_program(${_disc}_probe
		SOURCES vectors.sx probe.c
		INCLUDE_DIRECTORIES "${SATURN_SDK}/sound"
		COMPILE_OPTIONS ${_options}
	)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET CA PROBE"
	)
	saturn_embed_m68k_program(${_disc} ${_disc}_probe)
	# Both discs' SH-2 program reads the symbols of the plain probe's name: the model's are renamed to them.
	target_compile_definitions(${_disc} PRIVATE sound_ca_probe_m68k=${_disc}_probe_m68k
		sound_ca_probe_m68k_end=${_disc}_probe_m68k_end)
endwhile()
