# Name:         CMakeLists.txt
# Description:  A sound looping as a program fails (#1213): main.c's discs, which sdk/tests/crash_sound.py runs, and
#               their controls, with __reset() leaving the sound alone.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

set(_libjanus "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus")

set(_case 0)
foreach(_name IN ITEMS master_address master_assert slave_address slave_assert handler_address handler_assert)
	foreach(_kind IN ITEMS "" _control)
		set(_disc crash_sound_${_name}${_kind})
		set(_sources main.c)
		if(_kind)
			# A copy of reset-internal.c defines every symbol its libjanus member does, so ld never takes that member
			# from the archive.
			list(APPEND _sources "${_libjanus}/kernel/reset-internal.c")
		endif()
		saturn_add_disc(${_disc} SOURCES ${_sources} IP_TITLE "SATURN-FULLSET CRASH SOUND")
		# DEBUG keeps the program's own assert in Release.
		target_compile_definitions(${_disc} PRIVATE DEBUG CASE=${_case})
		if(_kind)
			target_compile_definitions(${_disc} PRIVATE RESET_TEST_SOUND_GOES_ON)
			target_include_directories(${_disc} PRIVATE "${_libjanus}/kernel" "${_libjanus}/scu/bus/cpu"
				"${_libjanus}/scu/bus/cpu/smpc" "${_libjanus}/scu")
		endif()
	endforeach()
	math(EXPR _case "${_case} + 1")
endforeach()
