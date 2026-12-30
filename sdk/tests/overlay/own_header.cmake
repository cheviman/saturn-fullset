# Name:         own_header.cmake
# Description:  A header of the overlay test's own (#1232): OUT defines NAME, in capitals, as IN's number. Each run adds
#               a line to <OUT>.runs, which overlay.py counts. It takes a while before it writes, so that a compile that
#               doesn't wait for it starts first.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

file(APPEND "${OUT}.runs" "run\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1)
file(READ "${IN}" _number)
string(STRIP "${_number}" _number)
string(TOUPPER "${NAME}" NAME)
file(WRITE "${OUT}" "#define ${NAME} ${_number}\n")
