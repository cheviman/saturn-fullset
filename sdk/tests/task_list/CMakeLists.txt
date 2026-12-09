# Name:         CMakeLists.txt
# Description:  libtask's task list (#570): task_list runs main.c over the library as the build archived it;
#               task_list_copy over a copy of task_list.c built into the program, and task_list_control over the
#               same copy with the run's step taken from the running task's own link once its function returns,
#               which a task that closed itself no longer has: the run then ends there and skips the next task.
#               sdk/tests/task_list.py configures it, builds the discs and runs them. task_list_over and
#               task_list_over_control do the same for a list over the caller's memory (over.c, #578), the
#               control with the free stack taken as a queue.
# Version:      0.2.1
# Created:      08-12-2026
# Modified:     08-12-2026 (0.2.0: the list over the caller's memory, #578)
#               09-12-2026 (0.2.1: the queue control over the bounded take, #578)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/task_list -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(task_list LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(task_list
	SOURCES main.c
	LIBRARIES task
	IP_TITLE "SATURN-FULLSET TASK LIST"
)

# The copy and the control, as jobs/CMakeLists.txt makes its own: task_list.c copied at configure time into the
# program, whose definitions are linked in place of the archive's. The copy is task_list.c as it is, so the
# control's program differs from it only by the step (task_list.py compares the two). A task_list.c without the
# step stops the configure: the control follows the real code.
set(_task_source "${SATURN_SDK}/janus/libtask/task_list.c")
file(READ "${_task_source}" _task)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_task_source}")
set(_step "task = list->run_next;")
string(FIND "${_task}" "${_step}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "task_list_control: ${_task_source} has no '${_step}' to change")
endif()
string(REPLACE "${_step}" "task = task->next; /* task_list_control: the step from the task's own link */"
	_control "${_task}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/task_list_copy.c" CONTENT "${_task}" @ONLY NEWLINE_STYLE UNIX)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/task_list_control.c" CONTENT "${_control}" @ONLY
	NEWLINE_STYLE UNIX)
foreach(_disc IN ITEMS copy control)
	saturn_add_disc(task_list_${_disc}
		SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/task_list_${_disc}.c"
		LIBRARIES task
		IP_TITLE "SATURN-FULLSET TASK LIST"
	)
endforeach()

# A list over the caller's memory (#578): task_list_over runs over.c over task_list.h's inline functions, and
# task_list_over_control over a copy of task_list.h, put ahead of the stage's, whose free stack is taken as a queue:
# a take returns the first slot and moves the rest down, so the first given back is the first taken, where
# task_list.h's stack returns the last. A task_list.h without the take stops the configure.
saturn_add_disc(task_list_over
	SOURCES over.c
	LIBRARIES task
	IP_TITLE "SATURN-FULLSET TASK LIST"
)
set(_task_header "${SATURN_SDK}/janus/libtask/task_list.h")
# No CMAKE_CONFIGURE_DEPENDS here: the stage's copy of the header already makes it one (libjanus.cmake), and a
# second gives ninja two rules for it.
file(READ "${_task_header}" _header)
set(_stack_take "return ((__task_link_t *)stack->slots)[count];")
string(FIND "${_header}" "${_stack_take}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "task_list_over_control: ${_task_header} has no '${_stack_take}' to change")
endif()
string(REPLACE "${_stack_take}" "void * const first = stack->slots[0]; /* task_list_over_control: a queue */
	for (uint32_t i = 0; i < count; i++) {
		stack->slots[i] = stack->slots[i + 1];
	}
	return first;" _queue "${_header}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/queue/task_list.h" CONTENT "${_queue}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(task_list_over_control
	SOURCES over.c
	LIBRARIES task
	IP_TITLE "SATURN-FULLSET TASK LIST"
)
target_include_directories(task_list_over_control BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/queue")
