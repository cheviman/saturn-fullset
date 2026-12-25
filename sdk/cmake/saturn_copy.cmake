# Name:         saturn_copy.cmake
# Description:  Copies the files a list names, one a line, into a folder (#1053). Run by saturn_add_disc with cmake -P,
#               so the command that copies a disc's files has the same length for one file and for a thousand.
# Version:      0.1.0
# Created:      25-12-2026
# Modified:     25-12-2026
# Author:       Sebastian Toyos

# In:  LIST, the list's path; TO, the folder, which is there already.

foreach(_var IN ITEMS LIST TO)
	if(NOT DEFINED ${_var})
		message(FATAL_ERROR "saturn_copy.cmake: ${_var} is not set")
	endif()
endforeach()

file(STRINGS "${LIST}" _files ENCODING UTF-8)
foreach(_file IN LISTS _files)
	get_filename_component(_name "${_file}" NAME)
	# As cmake -E copy: the contents, and not the source's time. A file(COPY) would keep it, and the image takes its dates
	# from the build's.
	file(COPY_FILE "${_file}" "${TO}/${_name}" RESULT _result)
	if(NOT _result STREQUAL "0")
		message(FATAL_ERROR "saturn_copy.cmake: ${_file} to ${TO}: ${_result}")
	endif()
endforeach()
