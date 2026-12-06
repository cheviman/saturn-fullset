# Name:         Makefile
# Description:  The crash screen in a program built by make (#25): crash.c's CASE_ADDRESS, with its symbols
#               (CRASH_SYMBOLS=1, build.post.bin.mk) or without them (CRASH_SYMBOLS=0, the control), built as libyaul's
#               programs are, on Janus installed by make (sdk/janus/Makefile: libjanus-install-release)
# Version:      0.1.0
# Created:      05-12-2026
# Modified:     05-12-2026
# Author:       Sebastian Toyos
#
# With janus.env.in's variables set, and satsym installed in $(JANUS_INSTALL_ROOT)/bin (or SATSYM given):
#   make -C sdk/tests/crash/make SH_BUILD_DIR=<folder>/crash_make SH_OUTPUT_DIR=<folder>
#   make -C sdk/tests/crash/make CRASH_SYMBOLS=0 SH_BUILD_DIR=<folder>/crash_make_nosymbols SH_OUTPUT_DIR=<folder>
# Each SH_BUILD_DIR gets IP.BIN, crash_make.elf and crash_make.bin. crash.py --make <folder> puts each on a disc
# folder, the program as A.BIN, runs it on the native emulator and checks its screen as crash_address's.

ifeq ($(strip $(JANUS_INSTALL_ROOT)),)
  $(error Undefined JANUS_INSTALL_ROOT (install root directory))
endif

# Before any include: the last makefile read is this one.
THIS_DIR:= $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))

# Before build.pre.mk, which names its map after it.
SH_PROGRAM:= crash_make

include $(JANUS_INSTALL_ROOT)/share/build.pre.mk

SH_SRCS:= \
	$(THIS_DIR)/../main.c \
	$(THIS_DIR)/../nounwind.sx

# main.c's cases read the table as the crash screen does (jsym.h), which an installed Janus doesn't hold: the
# source tree's folder is given, as the CMake build gives libjanus's.
SH_CFLAGS+= -DDEBUG -DCRASH_CASE=0 -I$(THIS_DIR)/../../../janus/libjanus/kernel/crash

CRASH_SYMBOLS?= 1

IP_VERSION:= V1.000
IP_RELEASE_DATE:= 19940101
IP_AREAS:= JTUBKAEL
IP_PERIPHERALS:= JAMKST
IP_TITLE:= SATURN-FULLSET CRASH
IP_MASTER_STACK_ADDR:= 0x06004000
IP_SLAVE_STACK_ADDR:= 0x06001E00
IP_1ST_READ_ADDR:= 0x06004000
IP_1ST_READ_SIZE:= 0

include $(JANUS_INSTALL_ROOT)/share/ip.bin.mk
include $(JANUS_INSTALL_ROOT)/share/build.post.bin.mk

.build: $(SH_BUILD_PATH)/IP.BIN

$(SH_BUILD_PATH)/IP.BIN: $(JANUS_INSTALL_ROOT)/share/janus/ip/ip.sx $(SH_BUILD_PATH)/$(SH_PROGRAM).bin
	$(ECHO)$(JANUS_INSTALL_ROOT)/bin/make-ip \
	    "$(SH_BUILD_PATH)/$(SH_PROGRAM).bin" \
	    "$(IP_VERSION)" \
	    $(IP_RELEASE_DATE) \
	    "$(IP_AREAS)" \
	    "$(IP_PERIPHERALS)" \
	    '"$(IP_TITLE)"' \
	    $(IP_MASTER_STACK_ADDR) \
	    $(IP_SLAVE_STACK_ADDR) \
	    $(IP_1ST_READ_ADDR) \
	    $(IP_1ST_READ_SIZE) \
	    "$(IP_PRODUCT_ID)"
