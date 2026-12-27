/**
 *    Name:         socket.h
 *    Description:  POSIX's <sys/socket.h> for libnet's sockets (#47). What isn't POSIX of them is in libnet's README
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The constants' values are Linux's, so that a dump of a program is read as one of the PC's.
 */

#ifndef _LIBNET_SYS_SOCKET_H_
#define _LIBNET_SYS_SOCKET_H_

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t socklen_t;
typedef uint16_t sa_family_t;

struct sockaddr {
	sa_family_t sa_family;
	char sa_data[14];
};

struct sockaddr_storage {
	sa_family_t ss_family;
	char __ss_padding[14];
	uint32_t __ss_align[4];
};

struct linger {
	int l_onoff;
	int l_linger;
};

#define AF_UNSPEC	0
#define AF_INET		2
#define PF_UNSPEC	AF_UNSPEC
#define PF_INET		AF_INET

#define SOCK_STREAM	1
#define SOCK_DGRAM	2
/* With the type, in socket(): fcntl(O_NONBLOCK) in one call. */
#define SOCK_NONBLOCK	0x0800
#define SOCK_CLOEXEC	0

#define SOL_SOCKET	1

#define SO_REUSEADDR	2
#define SO_TYPE		3
#define SO_ERROR	4
#define SO_BROADCAST	6
#define SO_SNDBUF	7
#define SO_RCVBUF	8
#define SO_KEEPALIVE	9
#define SO_LINGER	13
#define SO_RCVTIMEO	20
#define SO_SNDTIMEO	21
#define SO_ACCEPTCONN	30

#define MSG_PEEK	0x0002
#define MSG_DONTWAIT	0x0040
#define MSG_WAITALL	0x0100
#define MSG_NOSIGNAL	0x4000

#define SHUT_RD		0
#define SHUT_WR		1
#define SHUT_RDWR	2

/* The sockets of the listener that wait for accept(), at most: more is taken as this. */
#define SOMAXCONN	4

int socket(int domain, int type, int protocol);
int bind(int fd, const struct sockaddr *address, socklen_t length);
int listen(int fd, int backlog);
int accept(int fd, struct sockaddr *address, socklen_t *length);
int connect(int fd, const struct sockaddr *address, socklen_t length);
int shutdown(int fd, int how);
ssize_t send(int fd, const void *buffer, size_t size, int flags);
ssize_t recv(int fd, void *buffer, size_t size, int flags);
ssize_t sendto(int fd, const void *buffer, size_t size, int flags, const struct sockaddr *address, socklen_t length);
ssize_t recvfrom(int fd, void *buffer, size_t size, int flags, struct sockaddr *address, socklen_t *length);
int getsockname(int fd, struct sockaddr *address, socklen_t *length);
int getpeername(int fd, struct sockaddr *address, socklen_t *length);
int getsockopt(int fd, int level, int name, void *value, socklen_t *length);
int setsockopt(int fd, int level, int name, const void *value, socklen_t length);

#ifdef __cplusplus
}
#endif

#endif /* !_LIBNET_SYS_SOCKET_H_ */
