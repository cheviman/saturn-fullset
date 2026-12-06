# Name:         Makefile
# Description:  The performance meter in programs built by make (#29): meter_limits' fields disc (libmeter and
#               liblayer2d) and its mic3d disc (with libmic3d too), built as libyaul's programs are, on Janus installed
#               by make (sdk/janus/Makefile: libjanus-, libmeter-, liblayer2d- and libmic3d-install-release)
# Version:      0.1.0
# Created:      05-12-2026
# Modified:     05-12-2026
# Author:       Sebastian Toyos
#
# With janus.env.in's variables set:
#   make -C sdk/tests/meter_limits/make PROGRAM=meter_limits_fields SH_BUILD_DIR=<folder>/meter_limits_fields
#   	SH_OUTPUT_DIR=<folder>
#   make -C sdk/tests/meter_limits/make PROGRAM=meter_limits_mic3d SH_BUILD_DIR=<folder>/meter_limits_mic3d
#   	SH_OUTPUT_DIR=<folder>
# Each SH_BUILD_DIR gets IP.BIN and the program's .bin. meter_limits.py --make <folder> puts each on a disc folder, the
# program as A.BIN, and checks it as the CMake disc of the same name.

ifeq ($(strip $(JANUS_INSTALL_ROOT)),)
  $(error Undefined JANUS_INSTALL_ROOT (install root directory))
endif

# Before any include: the last makefile read is this one.
THIS_DIR:= $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))

PROGRAM?= meter_limits_fields
ifeq ($(PROGRAM),meter_limits_fields)
  SOURCE:= fields.c
  IP_TITLE:= SATURN-FULLSET METER FIELDS
else ifeq ($(PROGRAM),meter_limits_mic3d)
  SOURCE:= mic3d.c
  IP_TITLE:= SATURN-FULLSET METER MIC3D
else
  $(error PROGRAM is meter_limits_fields or meter_limits_mic3d, not $(PROGRAM))
endif

# Before build.pre.mk, which names its map after it.
SH_PROGRAM:= $(PROGRAM)

include $(JANUS_INSTALL_ROOT)/share/build.pre.mk
include $(JANUS_INSTALL_ROOT)/share/build.meter.mk
include $(JANUS_INSTALL_ROOT)/share/build.layer2d.mk
include $(JANUS_INSTALL_ROOT)/share/build.mic3d.mk

SH_SRCS:= $(THIS_DIR)/../$(SOURCE)

SH_CFLAGS+= $(METER_CFLAGS) $(LAYER2D_CFLAGS)
SH_LDFLAGS+= $(METER_LDFLAGS) $(LAYER2D_LDFLAGS)
ifeq ($(PROGRAM),meter_limits_mic3d)
  SH_CFLAGS+= $(MIC3D_CFLAGS)
  SH_LDFLAGS+= $(MIC3D_LDFLAGS)
endif

IP_VERSION:= V1.000
IP_RELEASE_DATE:= 19940101
IP_AREAS:= JTUBKAEL
IP_PERIPHERALS:= JAMKST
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
