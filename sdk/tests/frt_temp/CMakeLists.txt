# Name:         CMakeLists.txt
# Description:  The FRT's shared TEMP register (#837): main.c reads and writes FRC, ICR, OCRA and OCRB while the
#               watchdog's interrupt reads FRC, and prints the values that came out wrong over the master's SCI;
#               frt_temp_unmasked is its control, the same accesses with no interrupt mask. frt_temp.py builds this
#               project from a reference build of the sdk, runs its discs on the native emulator and checks them.
#               frt_ocrs (ocrs.c): OCRA and OCRB behind TOCR's OCRS, cpu_frt_oca_set in a loop while the watchdog's
#               interrupt calls cpu_frt_ocb_set (#854); frt_ocrs_old, its control, links the two functions as they
#               were at 6365bf5c (old_cpu_frt.c).
# Version:      0.2.0
# Created:      16-12-2026
# Modified:     17-12-2026 (0.2.0: the frt_ocrs discs, #854)
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(frt_temp LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(frt_temp
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FRT TEMP"
)
target_compile_options(frt_temp PRIVATE -Werror)

saturn_add_disc(frt_temp_unmasked
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FRT TEMP NO MASK"
)
target_compile_options(frt_temp_unmasked PRIVATE -Werror)
target_compile_definitions(frt_temp_unmasked PRIVATE FRT_TEMP_UNMASKED)

saturn_add_disc(frt_ocrs
	SOURCES ocrs.c
	IP_TITLE "SATURN-FULLSET FRT OCRS"
)
target_compile_options(frt_ocrs PRIVATE -Werror)

saturn_add_disc(frt_ocrs_old
	SOURCES ocrs.c old_cpu_frt.c
	IP_TITLE "SATURN-FULLSET FRT OCRS OLD"
)
target_compile_options(frt_ocrs_old PRIVATE -Werror)
# old_cpu_frt.c includes the library's cpu_frt.c, which includes its internal headers (cmake/libjanus.cmake's folders)
set(_janus "${SATURN_SDK}/janus")
target_include_directories(frt_ocrs_old PRIVATE "${_janus}" "${_janus}/libjanus" "${_janus}/libjanus/kernel"
	"${_janus}/libjanus/scu" "${_janus}/libjanus/scu/bus/cpu" "${_janus}/libjanus/scu/bus/b/vdp")
