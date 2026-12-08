# Name:         CMakeLists.txt
# Description:  libtask's task list (#570): task_list runs main.c over the library as the build archived it;
#               task_list_copy over a copy of task_list.c built into the program, and task_list_control over the
#               same copy with the run's step taken from the running task's own link once its function returns,
#               which a task that closed itself no longer has: the run then ends there and skips the next task.
#               sdk/tests/task_list.py configures it, builds the discs and runs them.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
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
