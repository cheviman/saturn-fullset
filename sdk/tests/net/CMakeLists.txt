# Name:         CMakeLists.txt
# Description:  net_test (#47): libnet and lwIP built for the PC, two machines of them joined by a line that loses, changes,
#               repeats and swaps bytes; and the controls, libnet with one rule broken, each of which must fail in the case
#               that is about it. And isp_server, the provider that tests/netlink.py's Saturn calls.
# Version:      0.2.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/net -B build/net
#   cmake --build build/net --config Release
#   ctest --test-dir build/net -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(net_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(NET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libnet")
set(ECHO "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/net_echo/echo.c")
find_package(Threads REQUIRED)

# The library's list is its own, less what is the Saturn's.
file(READ "${NET_DIR}/build-files.mk" _list)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${NET_DIR}/build-files.mk")
string(REGEX MATCHALL "[A-Za-z0-9_/-]+\\.c" NET_SOURCES "${_list}")
list(REMOVE_ITEM NET_SOURCES clock.c modem.c sci.c)
set(OWN_SOURCES ${NET_SOURCES})
list(FILTER OWN_SOURCES EXCLUDE REGEX "^lwip/")
list(FILTER NET_SOURCES INCLUDE REGEX "^lwip/")
# lwIP's files with changes of ours (libnet's README) are built with the library's, so that a control can undo them.
set(PATCHED_SOURCES lwip/netif/ppp/lcp.c lwip/netif/ppp/chap-new.c)
list(REMOVE_ITEM NET_SOURCES ${PATCHED_SOURCES})
list(TRANSFORM NET_SOURCES PREPEND "${NET_DIR}/")

function(net_flags target)
	target_include_directories(${target} BEFORE PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}" "${NET_DIR}" "${NET_DIR}/posix" "${NET_DIR}/port" "${NET_DIR}/lwip/include"
		"${CMAKE_CURRENT_SOURCE_DIR}/host/include")
	# lwIP's PPP server is the check's provider's (isp.c), not the library's.
	# lwIP's guards around each buffer of its heap and its pools, looked at when it is given back.
	target_compile_definitions(${target} PRIVATE NET_HOST PPP_SERVER=1 MEM_OVERFLOW_CHECK=1 MEMP_OVERFLOW_CHECK=1)
	set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
	if(APPLE)
		target_include_directories(${target} BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/host/macos")
	endif()
	if(WIN32)
		target_include_directories(${target} BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/host/windows")
		target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
	else()
		target_compile_definitions(${target} PRIVATE _GNU_SOURCE)
	endif()
	if(MSVC)
		target_compile_options(${target} PRIVATE "/FI${CMAKE_CURRENT_SOURCE_DIR}/host/include/net_names.h" /utf-8 /wd4103)
	else()
		target_compile_options(${target} PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/host/include/net_names.h" -U_FORTIFY_SOURCE)
	endif()
endfunction()

add_library(lwip OBJECT ${NET_SOURCES})
net_flags(lwip)

add_library(net_program OBJECT end.c isp.c "${ECHO}")
net_flags(net_program)
set_source_files_properties("${ECHO}" PROPERTIES COMPILE_DEFINITIONS main=echo_main)

# Two modules of the same, so that the program that loads both has two machines.
function(add_machines name)
	add_library(${name}_own OBJECT ${ARGN})
	net_flags(${name}_own)
	foreach(_end IN ITEMS a b)
		add_library(${name}_${_end} MODULE $<TARGET_OBJECTS:${name}_own> $<TARGET_OBJECTS:lwip> $<TARGET_OBJECTS:net_program>)
	endforeach()
endfunction()

# The provider a Saturn on the emulator calls (tests/netlink.py): isp.c's, its line a TCP connection. isp_line.c is built
# without libnet's names, as it is the PC's sockets.
add_library(isp_line STATIC isp_line.c)
if(WIN32)
	target_link_libraries(isp_line PUBLIC ws2_32)
	target_compile_definitions(isp_line PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
	target_compile_definitions(isp_line PRIVATE _DEFAULT_SOURCE)
endif()

add_executable(net_test net_test.c)
target_include_directories(net_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(net_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})

enable_testing()

list(TRANSFORM OWN_SOURCES PREPEND "${NET_DIR}/" OUTPUT_VARIABLE _own)
# Not a control's copy: its code may leave a parameter unused.
if(MSVC)
	set_source_files_properties(${_own} PROPERTIES COMPILE_OPTIONS "/W4;/WX")
else()
	set_source_files_properties(${_own} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
endif()
list(APPEND OWN_SOURCES ${PATCHED_SOURCES})
list(TRANSFORM PATCHED_SOURCES PREPEND "${NET_DIR}/" OUTPUT_VARIABLE _patched)
add_machines(net ${_own} ${_patched})
add_executable(isp_server isp_server.c isp.c ${_own} ${_patched} $<TARGET_OBJECTS:lwip>)
net_flags(isp_server)
target_link_libraries(isp_server PRIVATE isp_line)
add_test(NAME net_test COMMAND net_test $<TARGET_FILE:net_a> $<TARGET_FILE:net_b>)

# libnet with one rule broken: name, file, the case that must fail, text, what takes its place. It passes when the run says
# that this case failed.
function(add_source_control name file case from to)
	file(READ "${NET_DIR}/${file}" source)
	string(FIND "${source}" "${from}" place)
	if(place EQUAL -1)
		message(FATAL_ERROR "control ${name}: ${file} doesn't have \"${from}\"")
	endif()
	string(REPLACE "${from}" "${to}" source "${source}")
	get_filename_component(copy "${file}" NAME)
	set(copy "${CMAKE_CURRENT_BINARY_DIR}/${name}/${copy}")
	file(CONFIGURE OUTPUT "${copy}" CONTENT "${source}" @ONLY NEWLINE_STYLE UNIX)
	set(_sources ${OWN_SOURCES})
	list(REMOVE_ITEM _sources "${file}")
	list(TRANSFORM _sources PREPEND "${NET_DIR}/")
	add_machines(broken_${name} ${_sources} "${copy}")
	add_test(NAME control_${name} COMMAND net_test $<TARGET_FILE:broken_${name}_a> $<TARGET_FILE:broken_${name}_b> ${case})
	set_tests_properties(control_${name} PROPERTIES PASS_REGULAR_EXPRESSION "FAIL ${case}:")
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${NET_DIR}/${file}")
endfunction()

# The link: its frames.
add_source_control(crc_table link.c greeting "0x8408, 0x9489" "0x8408, 0x9488")
add_source_control(crc_unread link.c "echo changed" "(_frame_crc == CRC_GOOD)" "true")
add_source_control(escape_half link.c greeting "(byte == FRAME_FLAG) || (byte == FRAME_ESCAPE)" "byte == FRAME_FLAG")
add_source_control(frame_cut link.c greeting "#define FRAME_SIZE_MAX		(1 + NET_LINK_MTU + CRC_SIZE)" "#define FRAME_SIZE_MAX		NET_LINK_MTU")
# Its greeting.
add_source_control(same_number link.c "greeting same end" "if (number == _number) {" "if (false) {")
add_source_control(silence link.c restart "(now - _heard_ms) >= SILENCE_MS" "false")
add_source_control(both_first link.c greeting "return (_number < _heard);" "return true;")
add_source_control(address_moves link.c "restart third" "(_end != _heard_end)" "(false)")
# The sockets.
add_source_control(error_kept socket.c errors "	s->error = 0;

	return error;" "	return error;")
add_source_control(refused_silent socket.c errors "(error == ERR_RST) ? ECONNREFUSED : ETIMEDOUT" "ETIMEDOUT")
add_source_control(limit_unread socket.c waiting "- start) > limit_ms" "- start) > (limit_ms * 2)")
add_source_control(descriptor_past socket.c errors "(fd < (NET_DESCRIPTOR_FIRST + NET_SOCKETS_MAX))" "(fd < NET_DESCRIPTOR_FIRST)")
add_source_control(datagrams_over socket.c datagram "(s->datagrams_count == DATAGRAMS_MAX)" "(s->datagrams_count == (DATAGRAMS_MAX - 1))")
add_source_control(peek_takes socket.c stream "	if (peek) {
		return count;
	}" "")
add_source_control(end_lost socket.c stream "(void)tcp_shutdown(s->tcp, 0, 1);" "")
add_source_control(window_shut socket.c stream "tcp_recved(s->tcp, count);" "")
add_source_control(poll_silent socket.c errors "if (s->error != 0) {
		events |= POLLERR;" "if (false) {
		events |= POLLERR;")
add_source_control(digits_loose netdb.c names "(number > 255)" "(number > 999)")
add_source_control(wait_still net.c datagram "	net_poll();

	if (_wait != NULL)" "	if (_wait != NULL)")
# PPP.
add_source_control(flag_missing ppp.c "ppp refused" "_send[0] = FRAME_FLAG;" "_send[0] = 0;")
add_source_control(names_unasked ppp.c ppp "ppp_set_usepeerdns(_ppp, 1);" "ppp_set_usepeerdns(_ppp, 0);")
add_source_control(refused_lost ppp.c "ppp refused" "_state = NET_PPP_REFUSED;" "_state = NET_PPP_LOST;")
add_source_control(pap_given ppp.c "ppp pap refused" "config->allow_pap ?" "true ?")
# Our changes to lwIP undone.
add_source_control(nak_unbound lwip/netif/ppp/lcp.c "ppp flood units" "+ CILEN_MAXNAK > nakroom" "+ CILEN_MAXNAK > 65535")
add_source_control(nak_past_request lwip/netif/ppp/lcp.c "ppp flood logins" "+ CILEN_MAXNAK > nakroom" "+ CILEN_MAXNAK > nakp->len")
add_source_control(nak_past_pool lwip/netif/ppp/lcp.c "ppp flood short" "+ CILEN_MAXNAK > nakroom" "+ CILEN_MAXNAK > nakp->len")
set(_checks "	if ((pcb->chap_client.flags & (LOWERUP | AUTH_STARTED)) != (LOWERUP | AUTH_STARTED))
		return;		/* not ready */
	if (len < 2 || len < pkt[0] + 1)
		return;		/* too short */

")
set(_taking "	p = pbuf_alloc(PBUF_RAW, (u16_t)(RESP_MAX_PKTLEN), PBUF_RAM);
	if(NULL == p)
		return;
	if(p->tot_len != p->len) {
		pbuf_free(p);
		return;
	}

")
add_source_control(challenge_kept lwip/netif/ppp/chap-new.c "ppp challenges" "${_checks}${_taking}" "${_taking}${_checks}")
add_source_control(challenge_kept_unready lwip/netif/ppp/chap-new.c "ppp challenges unready" "${_checks}${_taking}"
	"${_taking}${_checks}")
