# -*- mode: makefile -*-

LIB_SRCS:= \
	clock.c \
	link.c \
	net.c \
	netdb.c \
	rollback.c \
	sci.c \
	socket.c

# lwIP 2.2.1's own files, unchanged (README.md)
LIB_SRCS+= \
	lwip/core/def.c \
	lwip/core/dns.c \
	lwip/core/inet_chksum.c \
	lwip/core/init.c \
	lwip/core/ip.c \
	lwip/core/ipv4/icmp.c \
	lwip/core/ipv4/ip4.c \
	lwip/core/ipv4/ip4_addr.c \
	lwip/core/mem.c \
	lwip/core/memp.c \
	lwip/core/netif.c \
	lwip/core/pbuf.c \
	lwip/core/tcp.c \
	lwip/core/tcp_in.c \
	lwip/core/tcp_out.c \
	lwip/core/timeouts.c \
	lwip/core/udp.c

INSTALL_HEADER_FILES:= \
	./:net.h:./net/ \
	./:rollback.h:./net/net/ \
	./posix/:arpa/inet.h:./net/ \
	./posix/:netdb.h:./net/ \
	./posix/:netinet/in.h:./net/ \
	./posix/:netinet/tcp.h:./net/ \
	./posix/:sys/socket.h:./net/

USER_FILES:= \
	build/build.net.mk
