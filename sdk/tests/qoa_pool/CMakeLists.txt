# Name:         CMakeLists.txt
# Description:  Sound effects kept as QOA and decoded into a pool of sound RAM (#1096): qoa_pool decodes on the master and
#               qoa_pool_slave by jobs of the slave. qoa_pool_nohold is the control: it clears nothing ahead of a slot, so a
#               held frame lets it reach an old sound. sdk/tests/qoa_pool.py makes the sounds in QOA_POOL_SOUNDS, builds the
#               three and runs them, and from.c's two (#1148): qoa_pool_from plays from a sample on with the
#               master decoding, qoa_pool_begins with the beginnings left to the slave's jobs. Each but the control is built
#               again with the pool in 8 bits, its name ending in _pcm8b (#1160). samples.c's two play sounds kept as
#               samples, in a pool of 16 bits and in one of 8 (#1169). replace.c's five play a sound
#               in the place of a slot's (#1175). qoa_pool_budget and qoa_pool_budget_slave change config.slices at every
#               update (#1225).
# Version:      0.6.0
# Created:      27-12-2026
# Modified:     29-12-2026 (0.6.0: the _budget discs, #1225);
#               29-12-2026 (0.5.0: replace.c's discs, #1175);
#               29-12-2026 (0.4.0: samples.c's discs, #1169);
#               29-12-2026 (0.3.0: the discs with the pool in 8 bits, #1160);
#               29-12-2026 (0.2.0: from.c's discs, #1148);
#               27-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(qoa_pool LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT QOA_POOL_SOUNDS)
	message(FATAL_ERROR "QOA_POOL_SOUNDS is not set: the folder with qoa_pool.py's sounds")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc qoa_pool qoa_pool_slave qoa_pool_nohold qoa_pool_pcm8b qoa_pool_slave_pcm8b qoa_pool_budget
	qoa_pool_budget_slave)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES codec
		IP_TITLE "SATURN-FULLSET QOA POOL"
	)
	saturn_add_sound_driver(${_disc})
	foreach(_sound a b c d loop sides fill long)
		saturn_add_asset(${_disc} "${QOA_POOL_SOUNDS}/${_sound}.wav" FORMAT qoa NAME snd_${_sound})
	endforeach()
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
foreach(_disc qoa_pool_from qoa_pool_begins qoa_pool_from_pcm8b qoa_pool_begins_pcm8b)
	saturn_add_disc(${_disc}
		SOURCES from.c
		LIBRARIES codec
		IP_TITLE "SATURN-FULLSET QOA POOL"
	)
	saturn_add_sound_driver(${_disc})
	foreach(_sound a b c d loop sides long)
		saturn_add_asset(${_disc} "${QOA_POOL_SOUNDS}/${_sound}.wav" FORMAT qoa NAME snd_${_sound})
	endforeach()
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
foreach(_disc qoa_pool_samples qoa_pool_samples_pcm8b)
	saturn_add_disc(${_disc}
		SOURCES samples.c
		LIBRARIES codec
		IP_TITLE "SATURN-FULLSET QOA POOL"
	)
	saturn_add_sound_driver(${_disc})
	foreach(_sound c fill)
		saturn_add_asset(${_disc} "${QOA_POOL_SOUNDS}/${_sound}.wav" FORMAT qoa NAME snd_${_sound})
	endforeach()
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(qoa_pool_samples_pcm8b PRIVATE QOA_POOL_PCM8B=1)
foreach(_disc qoa_pool_replace qoa_pool_replace_slave qoa_pool_replace_pcm8b qoa_pool_replace_slave_pcm8b
	qoa_pool_replace_begins)
	saturn_add_disc(${_disc}
		SOURCES replace.c
		LIBRARIES codec
		IP_TITLE "SATURN-FULLSET QOA POOL"
	)
	saturn_add_sound_driver(${_disc})
	foreach(_sound b d fill long sides)
		saturn_add_asset(${_disc} "${QOA_POOL_SOUNDS}/${_sound}.wav" FORMAT qoa NAME snd_${_sound})
	endforeach()
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
foreach(_disc qoa_pool_replace_slave qoa_pool_replace_slave_pcm8b qoa_pool_replace_begins)
	target_compile_definitions(${_disc} PRIVATE QOA_POOL_CPUS=CPU_JOB_SLAVE)
endforeach()
foreach(_disc qoa_pool_replace_pcm8b qoa_pool_replace_slave_pcm8b)
	target_compile_definitions(${_disc} PRIVATE QOA_POOL_PCM8B=1)
endforeach()
target_compile_definitions(qoa_pool_replace_begins PRIVATE QOA_POOL_BEGINS=1)
foreach(_disc qoa_pool_begins qoa_pool_begins_pcm8b)
	target_compile_definitions(${_disc} PRIVATE QOA_POOL_BEGINS=1)
endforeach()
foreach(_disc qoa_pool_budget qoa_pool_budget_slave)
	target_compile_definitions(${_disc} PRIVATE QOA_POOL_BUDGETS=1)
endforeach()
foreach(_disc qoa_pool_slave qoa_pool_slave_pcm8b qoa_pool_budget_slave)
	target_compile_definitions(${_disc} PRIVATE QOA_POOL_CPUS=CPU_JOB_SLAVE)
endforeach()
foreach(_disc qoa_pool qoa_pool_slave qoa_pool_from qoa_pool_begins)
	target_compile_definitions(${_disc}_pcm8b PRIVATE QOA_POOL_PCM8B=1)
endforeach()
target_compile_definitions(qoa_pool_nohold PRIVATE QOA_POOL_HOLD_MS=0)
