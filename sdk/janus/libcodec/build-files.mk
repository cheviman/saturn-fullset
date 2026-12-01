# -*- mode: makefile -*-

LIB_SRCS:= \
	qoa.c \
	qoa_sh2.sx \
	stream.c

INSTALL_HEADER_FILES:= \
	./:qoa.h:./codec/ \
	./:stream.h:./codec/

USER_FILES:= \
	build/build.codec.mk
