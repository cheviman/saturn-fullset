# Name:         saturn_build_id.cmake
# Description:  Rewrites the build id of a program with overlays (#905) right after its link, as the SHA-1 of the ELF
#               without its debug information, symbols and .comment (#1228). ld's --build-id=sha1 hashes the whole
#               output, the debug information with it, which holds the paths of the tree and the toolchain: the same
#               sources gave another id, and so other 20 bytes in A.BIN, from a tree at another path (Linux's and
#               macOS's runners). What the id ties together, the program and its overlays' files, is all in what stays.
#               ld still writes the note, so its place and size are the link's.
#               Run by saturn.cmake: cmake -DELF=<program.elf> -DWORK=<folder> -DOBJCOPY=<objcopy> -DCC=<gcc>
#               -P saturn_build_id.cmake
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

foreach(_var ELF WORK OBJCOPY CC)
	if(NOT DEFINED ${_var})
		message(FATAL_ERROR "saturn_build_id.cmake: ${_var} is not set")
	endif()
endforeach()

function(_run)
	execute_process(COMMAND ${ARGN} RESULT_VARIABLE _result)
	if(NOT _result EQUAL 0)
		message(FATAL_ERROR "saturn_build_id.cmake: ${ARGN}: ${_result}")
	endif()
endfunction()

file(MAKE_DIRECTORY "${WORK}")
set(_note "${WORK}/build-id.note")
_run("${OBJCOPY}" -O binary -j .note.gnu.build-id "${ELF}" "${_note}")
file(READ "${_note}" _old HEX)
# The note's header is 16 bytes (name's size, id's size, type, "GNU") and ld's SHA-1 20 (overlay_file.h).
string(LENGTH "${_old}" _length)
if(NOT _length EQUAL 72)
	message(FATAL_ERROR "saturn_build_id.cmake: ${ELF}: its build id's note isn't ld's --build-id=sha1")
endif()
string(SUBSTRING "${_old}" 0 32 _header)
string(SUBSTRING "${_old}" 32 40 _id)

# Hashed with the id taken out, so a second run over the same ELF gives the same one.
_run("${OBJCOPY}" --strip-all --remove-section=.comment "${ELF}" "${WORK}/build-id.stripped")
file(READ "${WORK}/build-id.stripped" _image HEX)
string(REPLACE "${_id}" "" _image "${_image}")
string(SHA1 _new "${_image}")

# CMake writes no zero bytes to a file: the assembler makes the new note.
string(REGEX REPLACE "(..)" "0x\\1," _bytes "${_header}${_new}")
string(REGEX REPLACE ",$" "" _bytes "${_bytes}")
file(WRITE "${WORK}/build-id.s" "\t.section .note.gnu.build-id,\"a\"\n\t.byte ${_bytes}\n")
_run("${CC}" -c "${WORK}/build-id.s" -o "${WORK}/build-id.o")
_run("${OBJCOPY}" -O binary -j .note.gnu.build-id "${WORK}/build-id.o" "${_note}")
_run("${OBJCOPY}" --update-section ".note.gnu.build-id=${_note}" "${ELF}")
