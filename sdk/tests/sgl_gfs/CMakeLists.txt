# Name:         CMakeLists.txt
# Description:  The GFS functions on libsgl (#932): the discs sdk/tests/sgl_gfs.py runs, listed by it in SGL_GFS_DISCS as
#               <disc>=<program>=<control>: the program main.c is, 1 to 6, and the function it leaves out, or "none"
# Version:      0.2.0
# Created:      21-12-2026
# Modified:     25-12-2026 (0.2.0: programs 3 to 6, gfs3.txt's, #948)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory. SGL_GFS_FILES
# is the folder where sgl_gfs.py writes the files of spec/sgl/records/gfs.txt's disc, and in its folder "more" those
# gfs2.txt's adds: program 2's disc has both.

cmake_minimum_required(VERSION 3.21)
project(sgl_gfs LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_GFS_DISCS SGL_GFS_FILES)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_gfs.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

file(GLOB _root CONFIGURE_DEPENDS "${SGL_GFS_FILES}/*.BIN")
file(GLOB _more CONFIGURE_DEPENDS "${SGL_GFS_FILES}/more/*.BIN")

foreach(_item IN LISTS SGL_GFS_DISCS)
	string(REPLACE "=" ";" _item "${_item}")
	list(POP_FRONT _item _disc _program _control)
	set(_files ${_root})
	set(_folders "${SGL_GFS_FILES}/DIR1" "${SGL_GFS_FILES}/DIR2")
	if(_program EQUAL 2)
		list(APPEND _files ${_more})
		list(APPEND _folders "${SGL_GFS_FILES}/more/DIRBIG")
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		FILES ${_files}
		FOLDERS ${_folders}
		IP_TITLE "SATURN-FULLSET SGL GFS"
	)
	target_compile_options(${_disc} PRIVATE -Werror)
	target_compile_definitions(${_disc} PRIVATE SGL_GFS_PROGRAM=${_program} CONTROL_${_control})
endforeach()
