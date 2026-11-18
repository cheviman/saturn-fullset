# Name:         libjanus_stage_objects.cmake
# Description:  Copies libjanus's start-up objects to the names its specs files ask for (crt0.o, init.o, c++-support.o).
# Version:      0.1.0
# Created:      17-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

if(NOT DEFINED OBJECTS OR OBJECTS STREQUAL "")
	message(FATAL_ERROR "OBJECTS must be a non-empty ;-separated list of object file paths")
endif()

if(NOT DEFINED DEST OR DEST STREQUAL "")
	message(FATAL_ERROR "DEST must be set to the destination directory")
endif()

file(MAKE_DIRECTORY "${DEST}")

foreach(obj IN LISTS OBJECTS)
	# Extract the filename without directory
	get_filename_component(filename "${obj}" NAME)

	# Strip the object extension (.o or .obj)
	if(filename MATCHES "\\.obj$")
		string(REGEX REPLACE "\\.obj$" "" stem "${filename}")
	elseif(filename MATCHES "\\.o$")
		string(REGEX REPLACE "\\.o$" "" stem "${filename}")
	else()
		message(FATAL_ERROR "Object file ${obj} does not end in .o or .obj")
	endif()

	# Strip the source extension (.c, .cxx, or .sx)
	if(stem MATCHES "\\.sx$")
		string(REGEX REPLACE "\\.sx$" "" base "${stem}")
	elseif(stem MATCHES "\\.cxx$")
		string(REGEX REPLACE "\\.cxx$" "" base "${stem}")
	elseif(stem MATCHES "\\.c$")
		string(REGEX REPLACE "\\.c$" "" base "${stem}")
	else()
		message(FATAL_ERROR "Object file ${obj} does not have a valid source extension (.c, .cxx, or .sx) after stripping object extension")
	endif()

	# Copy to DEST/<base>.o
	file(COPY_FILE "${obj}" "${DEST}/${base}.o" ONLY_IF_DIFFERENT)
endforeach()