# Name:         vsix.cmake
# Description:  Packs the Janus extension into janus.vsix (#45): a VSIX is a zip with [Content_Types].xml and
#               extension.vsixmanifest at its root and the extension's files under extension/, which is what
#               code --install-extension takes. Run as a script, so the build needs neither node nor vsce.
#                 cmake -DSOURCE=<sdk/vscode> -DWORK=<folder> -DOUTPUT=<janus.vsix> -P vsix.cmake
# Version:      0.1.0
# Created:      12-12-2026
# Modified:     12-12-2026
# Author:       Sebastian Toyos

foreach(_var SOURCE WORK OUTPUT)
	if(NOT DEFINED ${_var})
		message(FATAL_ERROR "vsix.cmake: ${_var} is not set")
	endif()
endforeach()
# The extension's own files: what package.json's main loads, and the check a test runs with node.
set(_files package.json extension.js docs.js hover_check.js)
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/extension")
foreach(_file IN LISTS _files)
	file(COPY "${SOURCE}/${_file}" DESTINATION "${WORK}/extension")
endforeach()
file(COPY "${SOURCE}/[Content_Types].xml" "${SOURCE}/extension.vsixmanifest" DESTINATION "${WORK}")
file(REMOVE "${OUTPUT}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUTPUT}" --format=zip
		"[Content_Types].xml" extension.vsixmanifest extension
	WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
	message(FATAL_ERROR "vsix.cmake: packing ${OUTPUT} failed: ${_result}")
endif()
