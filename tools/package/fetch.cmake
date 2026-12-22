# Name:         fetch.cmake
# Description:  Downloads one file and checks its SHA-256 (#20). build_tools.py runs it, so the package's download
#               uses the certificates of the CMake that is already making the package, on the three platforms.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos
#
# cmake -DURL=<url> -DOUT=<file> -DSHA256=<hash> -P fetch.cmake

file(DOWNLOAD "${URL}" "${OUT}" TLS_VERIFY ON STATUS _status INACTIVITY_TIMEOUT 60)
list(GET _status 0 _code)
if(NOT _code EQUAL 0)
	file(REMOVE "${OUT}")
	message(FATAL_ERROR "fetch: ${URL}: ${_status}")
endif()
file(SHA256 "${OUT}" _got)
if(NOT _got STREQUAL "${SHA256}")
	file(REMOVE "${OUT}")
	message(FATAL_ERROR "fetch: ${URL} has the SHA-256 ${_got}, not ${SHA256}")
endif()
