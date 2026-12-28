# Name:         CMakeLists.txt
# Description:  The log test's project (#26). sdk/tests/log.py builds it in Debug, in Release and in Release with
#               LIBJANUS_DEBUG_RELEASE=0 and LIBJANUS_LOG_LEVEL=debug, runs its discs and reads its binaries.
# Version:      0.3.0
# Created:      30-11-2026
# Modified:     28-12-2026 (0.3.0: log_save, #1117)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/log -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake -DSATURN_SDK=<sdk>
#   	-DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(log LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# -Werror: a format that doesn't match its arguments fails the build, below the threshold too. -Wformat turns back
# on what the SDK's -Wno-format leaves out.
function(log_program name)
	target_compile_options(${name} PRIVATE -Werror -Wformat)
endfunction()

# The levels: the build's own threshold, and the two ends.
saturn_add_disc(log_levels SOURCES levels.c IP_TITLE "SATURN-FULLSET LOG")
saturn_add_disc(log_levels_error SOURCES levels.c IP_TITLE "SATURN-FULLSET LOG" LOG_LEVEL error)
saturn_add_disc(log_levels_trace SOURCES levels.c IP_TITLE "SATURN-FULLSET LOG" LOG_LEVEL trace)

# No symbols (#25): a Debug build's have the lines of the sources, which these programs' comparison is not about.
# A program whose calls are all below its threshold, the same program with no calls, whose binary must be the same,
# and the control, the calls kept, whose binary must not.
saturn_add_program(log_quiet SOURCES quiet.c LOG_LEVEL error CRASH_SYMBOLS OFF)
saturn_add_program(log_quiet_empty SOURCES quiet.c LOG_LEVEL error CRASH_SYMBOLS OFF)
target_compile_definitions(log_quiet_empty PRIVATE QUIET_EMPTY)
saturn_add_program(log_quiet_control SOURCES quiet.c LOG_LEVEL trace CRASH_SYMBOLS OFF)
# The stacks' symbols are the IP.BIN's (saturn.cmake); these have none. saturn_add_disc's defaults.
foreach(_name IN ITEMS log_quiet log_quiet_empty log_quiet_control)
	target_link_options(${_name} PRIVATE
		-Wl,--defsym=___master_stack=0x06004000 -Wl,--defsym=___slave_stack=0x06001E00
		-Wl,--defsym=___master_stack_end=0x06001E00 -Wl,--defsym=___slave_stack_end=0x06000E00)
endforeach()

# The FIFO, full and not.
saturn_add_disc(log_buffer SOURCES buffer.c IP_TITLE "SATURN-FULLSET LOG")

# The log beside stdout. The controls: a stdout that writes TDR itself, as before #26, and a program that stops with
# interrupts masked and doesn't go through _exit.
saturn_add_disc(log_order SOURCES order.c IP_TITLE "SATURN-FULLSET LOG")
saturn_add_disc(log_order_control_stdout SOURCES order.c IP_TITLE "SATURN-FULLSET LOG")
target_compile_definitions(log_order_control_stdout PRIVATE ORDER_CONTROL_STDOUT)
saturn_add_disc(log_order_control_exit SOURCES order.c IP_TITLE "SATURN-FULLSET LOG")
target_compile_definitions(log_order_control_exit PRIVATE ORDER_CONTROL_EXIT)

# The screen as a second output, and a program with TE at 0. The controls: no output set, and TE left at 1.
saturn_add_disc(log_screen SOURCES screen.c IP_TITLE "SATURN-FULLSET LOG")
saturn_add_disc(log_screen_control SOURCES screen.c IP_TITLE "SATURN-FULLSET LOG")
target_compile_definitions(log_screen_control PRIVATE SCREEN_CONTROL)
saturn_add_disc(log_silent SOURCES silent.c IP_TITLE "SATURN-FULLSET LOG")
saturn_add_disc(log_silent_control SOURCES silent.c IP_TITLE "SATURN-FULLSET LOG")
target_compile_definitions(log_silent_control PRIVATE SILENT_CONTROL)

# Lines still going out as the saves start.
saturn_add_disc(log_save SOURCES save.c IP_TITLE "SATURN-FULLSET LOG")

# The log from C++. The control is the same program at another threshold.
saturn_add_disc(log_cxx SOURCES cxx.cxx IP_TITLE "SATURN-FULLSET LOG")
saturn_add_disc(log_cxx_trace SOURCES cxx.cxx IP_TITLE "SATURN-FULLSET LOG" LOG_LEVEL trace)

foreach(_name IN ITEMS log_levels log_levels_error log_levels_trace log_quiet log_quiet_empty log_quiet_control
		log_buffer log_order log_order_control_stdout log_order_control_exit log_screen log_screen_control
		log_silent log_silent_control log_save log_cxx log_cxx_trace)
	log_program(${_name})
endforeach()
