# Name:         CMakeLists.txt
# Description:  The crash tests' project (#25, #368, #411). sdk/tests/crash.py builds it, runs its discs and reads
#               the screen and the SCIs.
# Version:      0.1.5
# Created:      30-11-2026
# Modified:     05-12-2026 (#25: crash_slave_own_entry)
#               14-12-2026 (#778: crash_slave_hold)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/crash -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake -DSATURN_SDK=<sdk>
#   	-DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(crash LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(_title IP_TITLE "SATURN-FULLSET CRASH")

# crash.py --old-sdk: a tree from before CRASH_SYMBOLS, whose libjanus has no symbols to look at.
option(CRASH_OLD_SDK "The sdk has no CRASH_SYMBOLS" OFF)
set(_symbols CRASH_SYMBOLS ON)
set(_no_symbols CRASH_SYMBOLS OFF)
if(CRASH_OLD_SDK)
	set(_symbols)
	set(_no_symbols)
endif()

# #25: the failures on the master, each with its symbols. `nosymbols` is `address` without them, the control, and
# `default` says nothing of them: a Debug build has them and a Release one doesn't.
set(_case 0)
foreach(_name IN ITEMS address undefined null assert unknown registers wild copy place broken overwrite nested interrupt
		oversize heap)
	if(NOT _name STREQUAL "place" AND NOT (CRASH_OLD_SDK AND _name MATCHES "^(broken|overwrite|oversize|heap)$"))
		saturn_add_disc(crash_${_name} SOURCES main.c nounwind.sx ${_title} ${_symbols})
		target_compile_definitions(crash_${_name} PRIVATE DEBUG CRASH_CASE=${_case})
	endif()
	math(EXPR _case "${_case} + 1")
endforeach()
# #397: CASE_ADDRESS called through assembly whose .cfi rows gas writes to .eh_frame (15), and through C++ built with
# -fexceptions (16), whose rows GCC writes there.
if(NOT CRASH_OLD_SDK)
	saturn_add_disc(crash_cfi SOURCES main.c cfi.sx ${_title} ${_symbols})
	target_compile_definitions(crash_cfi PRIVATE DEBUG CRASH_CASE=15)
	saturn_add_disc(crash_cxx SOURCES main.c cxx_frame.cpp ${_title} ${_symbols})
	target_compile_definitions(crash_cxx PRIVATE DEBUG CRASH_CASE=16)
	set_source_files_properties(cxx_frame.cpp PROPERTIES COMPILE_OPTIONS "-fexceptions")
	# #398: a failure inside a static function inlined twice, in a function inlined into main (inline.c).
	saturn_add_disc(crash_inline SOURCES inline.c ${_title} ${_symbols})
	target_compile_definitions(crash_inline PRIVATE DEBUG)
endif()
saturn_add_disc(crash_nosymbols SOURCES main.c ${_title} ${_no_symbols})
target_compile_definitions(crash_nosymbols PRIVATE DEBUG CRASH_CASE=0)
saturn_add_disc(crash_default SOURCES main.c ${_title})
target_compile_definitions(crash_default PRIVATE DEBUG CRASH_CASE=0)

# Where an address error's access can be (places.sx), in its order. 8 is CASE_PLACE.
set(_place 0)
foreach(_name IN ITEMS row loaded branch slot call call_slot ret ret_slot not_taken two ret_tail
		write write_branch write_call write_ret word write_second slot_second call_slot_second ret_slot_second)
	saturn_add_disc(crash_place_${_name} SOURCES main.c places.sx ${_title} ${_symbols})
	target_compile_definitions(crash_place_${_name} PRIVATE DEBUG CRASH_CASE=8 CRASH_PLACE=${_place})
	math(EXPR _place "${_place} + 1")
endforeach()

# #368: a job that fails on the slave, an assert and an address error, for each way the master waits, and the
# control, a job that takes five seconds and ends. DEBUG keeps the program's own assert in Release.
set(_case 0)
foreach(_job IN ITEMS assert address slow)
	set(_way 0)
	foreach(_wait IN ITEMS all job poll)
		set(_name crash_job_${_job}_${_wait})
		saturn_add_disc(${_name} SOURCES job.c ${_title} ${_symbols})
		target_compile_definitions(${_name} PRIVATE DEBUG JOB_CASE=${_case} JOB_WAIT=${_way})
		math(EXPR _way "${_way} + 1")
	endforeach()
	math(EXPR _case "${_case} + 1")
endforeach()

# #368: the slave's failure with the master in each state (slave.c).
set(_case 0)
foreach(_name IN ITEMS masked own_nmi own_nmi_out both master stack abort nmi clock clock_master late)
	# `late` uses flags an older tree doesn't have.
	if(NOT (CRASH_OLD_SDK AND _name STREQUAL "late"))
		saturn_add_disc(crash_slave_${_name} SOURCES slave.c ${_title} ${_symbols})
		target_compile_definitions(crash_slave_${_name} PRIVATE DEBUG SLAVE_CASE=${_case})
	endif()
	math(EXPR _case "${_case} + 1")
endforeach()
# #25: as own_nmi_out, with the program's own master entry (cpu_dual_master_set) and the master's interrupts
# unmasked, where the slave's notification ends up once its NMIs go unanswered.
saturn_add_disc(crash_slave_own_entry SOURCES slave.c ${_title} ${_symbols})
target_compile_definitions(crash_slave_own_entry PRIVATE DEBUG SLAVE_CASE=14)
# #778: as masked, the slave failing in a handler that comes while it holds the SMPC's lock for a command.
saturn_add_disc(crash_slave_hold SOURCES slave.c ${_title} ${_symbols})
target_compile_definitions(crash_slave_hold PRIVATE DEBUG SLAVE_CASE=15)

# #25: what the boot ROM's clock change does to the master's vector table (clock_vector.c), and how much stack a crash
# takes, an address error's and an assert's, with the stack below main painted (main.c's CRASH_STACK_PAINT).
saturn_add_disc(crash_clock_vector SOURCES clock_vector.c ${_title} ${_symbols})
target_compile_definitions(crash_clock_vector PRIVATE DEBUG)
saturn_add_disc(crash_stack_address SOURCES main.c nounwind.sx ${_title} ${_symbols})
target_compile_definitions(crash_stack_address PRIVATE DEBUG CRASH_CASE=0 CRASH_STACK_PAINT)
saturn_add_disc(crash_stack_assert SOURCES main.c nounwind.sx ${_title} ${_symbols})
target_compile_definitions(crash_stack_assert PRIVATE DEBUG CRASH_CASE=3 CRASH_STACK_PAINT)

# #411: the slave's NMI while the master is in its own crash's entry. The discs have copies of Janus's entries,
# assembled with kernel/crash/crash-asm.h's CRASH_TEST_ENTRY_PAUSE (1: at the entry's first instruction, 2: before
# its call to C): a copy defines every symbol its libjanus member does, so ld never takes that member from the
# archive (as cpu_dual_entry's control). `entry_out` is the control: the master waits as long in its own code before
# it fails, and the slave's crash is the one shown.
if(NOT CRASH_OLD_SDK)
	set(_exceptions "${SATURN_SDK}/janus/libjanus/scu/bus/cpu/cpu_exceptions.sx")
	set(_assert_entry "${SATURN_SDK}/janus/libjanus/libc/exit/assert_entry.sx")
	saturn_add_disc(crash_slave_entry SOURCES slave.c ${_exceptions} ${_title} ${_symbols})
	target_compile_definitions(crash_slave_entry PRIVATE DEBUG SLAVE_CASE=11 CRASH_TEST_ENTRY_PAUSE=1)
	saturn_add_disc(crash_slave_entry_call SOURCES slave.c ${_exceptions} ${_title} ${_symbols})
	target_compile_definitions(crash_slave_entry_call PRIVATE DEBUG SLAVE_CASE=11 CRASH_TEST_ENTRY_PAUSE=2)
	saturn_add_disc(crash_slave_entry_assert SOURCES slave.c ${_assert_entry} ${_title} ${_symbols})
	target_compile_definitions(crash_slave_entry_assert PRIVATE DEBUG SLAVE_CASE=12 CRASH_TEST_ENTRY_PAUSE=1)
	saturn_add_disc(crash_slave_entry_out SOURCES slave.c ${_title} ${_symbols})
	target_compile_definitions(crash_slave_entry_out PRIVATE DEBUG SLAVE_CASE=13)
	foreach(_target IN ITEMS crash_slave_entry crash_slave_entry_call crash_slave_entry_assert)
		# <crash/crash-asm.h>, as libjanus's own build finds it.
		target_include_directories(${_target} PRIVATE "${SATURN_SDK}/janus/libjanus/kernel")
	endforeach()
endif()

# jsym.h, which isn't installed.
get_property(_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(_target IN LISTS _targets)
	get_target_property(_type ${_target} TYPE)
	if(_type STREQUAL "EXECUTABLE")
		target_include_directories(${_target} PRIVATE "${SATURN_SDK}/janus/libjanus/kernel/crash")
	endif()
endforeach()
