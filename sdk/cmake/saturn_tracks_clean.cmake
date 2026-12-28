# saturn_tracks_clean.cmake
# Description: before a disc's audio tracks are written (saturn.cmake, step e), takes away those of a build before,
#              which may have had more: NAME-01.bin to NAME-98.bin beside the cue, and the folder NAME.audio that held
#              them before #1116. Only those names.
#              cmake -DDIR=<the cue's folder> -DNAME=<the disc> -P saturn_tracks_clean.cmake
# Version:     0.1.0
# Date:        28-12-2026
# Author:      Sebastian Toyos

foreach(_n RANGE 1 98)
	if(_n LESS 10)
		set(_n "0${_n}")
	endif()
	file(REMOVE "${DIR}/${NAME}-${_n}.bin")
endforeach()
file(REMOVE_RECURSE "${DIR}/${NAME}.audio")
