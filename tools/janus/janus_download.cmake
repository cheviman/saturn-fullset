# Name:         janus_download.cmake
# Description:  A file of a release for janus update (update.c, #43): file(DOWNLOAD) of the CMake in the package's bin/,
#               which has TLS built in, so Janus needs no other program to download. What it brings is checked by
#               update.c: this only says whether it all came.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos
#
#   cmake -DURL=<address> -DOUTPUT=<file> -P janus_download.cmake

cmake_minimum_required(VERSION 3.21)

# A server that goes quiet for this long, in seconds, has stopped.
set(QUIET 60)

file(DOWNLOAD "${URL}" "${OUTPUT}" TLS_VERIFY ON INACTIVITY_TIMEOUT ${QUIET} STATUS status)
list(GET status 0 code)
if(NOT code EQUAL 0)
	file(REMOVE "${OUTPUT}")
	list(GET status 1 reason)
	message(FATAL_ERROR "${reason}")
endif()
