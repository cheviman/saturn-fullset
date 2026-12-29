# -*- mode: makefile -*-

LIB_SRCS:= \
	perf_meter.c \
	perf_meter_dbgio.c \
	janus_vdp_sync.c

INSTALL_HEADER_FILES:= \
	./:perf_meter.h:./meter/

USER_FILES:= \
	build/build.meter.mk
