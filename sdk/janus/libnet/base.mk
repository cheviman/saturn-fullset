# -*- mode: makefile -*-

SHARED_INCLUDE_DIRS+= \
	. \
	posix \
	port \
	lwip/include

# lwIP's files are its own, unchanged.
SH_CFLAGS+= -Wno-duplicated-branches

include ../library_base.mk
