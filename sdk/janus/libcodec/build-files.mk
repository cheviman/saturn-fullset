# -*- mode: makefile -*-

LIB_SRCS:= \
	cinepak.c \
	drive.c \
	film.c \
	qoa_feed.c \
	qoa_pool.c \
	qoa.c \
	qoa_sh2.sx \
	stream.c \
	stream_pcm.c \
	video.c \
	video_play.c

INSTALL_HEADER_FILES:= \
	./:cinepak.h:./codec/ \
	./:film.h:./codec/ \
	./:qoa.h:./codec/ \
	./:qoa_pool.h:./codec/ \
	./:stream.h:./codec/ \
	./:video.h:./codec/ \
	./:video_play.h:./codec/

USER_FILES:= \
	build/build.codec.mk
