# -*- mode: makefile -*-

LIB_SRCS:= \
	drive.c \
	qoa_feed.c \
	qoa.c \
	qoa_sh2.sx \
	stream.c \
	video.c \
	video_play.c

INSTALL_HEADER_FILES:= \
	./:qoa.h:./codec/ \
	./:stream.h:./codec/ \
	./:video.h:./codec/ \
	./:video_play.h:./codec/

USER_FILES:= \
	build/build.codec.mk
