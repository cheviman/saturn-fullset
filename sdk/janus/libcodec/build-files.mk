# -*- mode: makefile -*-

LIB_SRCS:= \
	qoa.c \
	qoa_sh2.sx

INSTALL_HEADER_FILES:= \
	./:qoa.h:./codec/

USER_FILES:= \
	build/build.codec.mk
