# Name:         CMakeLists.txt
# Description:  The disc's files on screen (#80): main.c lists the root folder, scrolls it with libmenu and
#               reads a file into low work RAM. The disc holds a few files of its own, each its name and a
#               newline, written here so no line ending depends on a checkout. sdk/tests/files_sample.py
#               checks the listing.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

set(_files "")
foreach(_name IN ITEMS README.TXT LEVEL01.DAT NOEXT)
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cd/${_name}" CONTENT "${_name}\n" @ONLY NEWLINE_STYLE UNIX)
	list(APPEND _files "${CMAKE_CURRENT_BINARY_DIR}/cd/${_name}")
endforeach()

saturn_add_disc(files
	SOURCES main.c
	FILES ${_files}
	LIBRARIES menu
	IP_TITLE "SATURN-FULLSET FILES"
)
