# -*- mode: makefile -*-

LIB_SRCS:= huffman.c \
	lz.c \
	prs.c \
	rle.c \
	bcl_lz4.c \
	bcl_lzsa2.c \
	lz4/lz4.c \
	lzsa/expand_block_v2.c \
	lzsa/frame.c \
	fs_load.c

INSTALL_HEADER_FILES:= \
	./:bcl.h:./bcl/ \
	./:fs_load.h:./bcl/ \
	./:fs_pack.h:./bcl/

USER_FILES:= \
	build/build.bcl.mk
