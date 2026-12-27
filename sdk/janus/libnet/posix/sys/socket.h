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

/// @file
/// @brief POSIX's sockets: the calls and their constants, over the link cable, PPP or this machine itself.

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @addtogroup NET
/// @{

/// @brief The size of an address or of an option's value.
typedef uint32_t socklen_t;
/// @brief An address's family: AF_INET.
typedef uint16_t sa_family_t;

/// @brief An address of any family, as the calls take it: a `struct sockaddr_in *` cast to this one.
struct sockaddr {
	/// AF_INET.
	sa_family_t sa_family;
	/// The address itself, by its family.
	char sa_data[14];
};

/// @brief Room for an address of any family.
struct sockaddr_storage {
	/// AF_INET.
	sa_family_t ss_family;
	char __ss_padding[14];
	uint32_t __ss_align[4];
};

/// @brief SO_LINGER's value: what close() does with what hasn't been sent.
struct linger {
	/// Not 0 for l_linger to count.
	int l_onoff;
	/// The seconds: with 0 close() resets the connection. Any other is as if there were none, since close()
	/// never waits here.
	int l_linger;
};

#define AF_UNSPEC	0	///< Any family.
#define AF_INET		2	///< IPv4, the only one there is.
#define PF_UNSPEC	AF_UNSPEC	///< AF_UNSPEC.
#define PF_INET		AF_INET	///< AF_INET.

#define SOCK_STREAM	1	///< A connection, TCP: every byte, in order.
#define SOCK_DGRAM	2	///< Datagrams, UDP: each whole or lost, in any order.
/// @brief With the type, in socket(): fcntl(O_NONBLOCK) in one call.
#define SOCK_NONBLOCK	0x0800
#define SOCK_CLOEXEC	0	///< Nothing: there is no exec().

#define SOL_SOCKET	1	///< The level of the SO_ options.

#define SO_REUSEADDR	2	///< bind() takes a port that a closed connection is still leaving.
#define SO_TYPE		3	///< Read only: SOCK_STREAM or SOCK_DGRAM.
#define SO_ERROR	4	///< Read only: the error that waits, which reading it clears.
#define SO_BROADCAST	6	///< Lets sendto() use the broadcast address.
#define SO_SNDBUF	7	///< Taken and changes nothing: it reads as what the library has.
#define SO_RCVBUF	8	///< As SO_SNDBUF.
#define SO_KEEPALIVE	9	///< Asks an idle connection's other end whether it is there.
#define SO_LINGER	13	///< What close() does with what is left: a `struct linger`.
#define SO_RCVTIMEO	20	///< How long a call that receives waits: a `struct timeval`, 0 for ever.
#define SO_SNDTIMEO	21	///< How long a call that sends, or connect(), waits.
#define SO_ACCEPTCONN	30	///< Read only: whether it listens.

#define MSG_PEEK	0x0002	///< Leaves what it reads to be read again.
#define MSG_DONTWAIT	0x0040	///< As O_NONBLOCK, for this call.
#define MSG_WAITALL	0x0100	///< Waits for all the bytes asked.
#define MSG_NOSIGNAL	0x4000	///< Taken: there are no signals.

#define SHUT_RD		0	///< No more is received.
#define SHUT_WR		1	///< No more is sent: the other end reads an end.
#define SHUT_RDWR	2	///< Both.

/// @brief The sockets of the listener that wait for accept(), at most: more is taken as this.
#define SOMAXCONN	4

/// @brief Makes a socket.
///
/// @param domain AF_INET.
/// @param type SOCK_STREAM or SOCK_DGRAM, with SOCK_NONBLOCK or not.
/// @param protocol 0, or the one the type has.
/// @return Its descriptor, for close() too, or -1 with the reason in errno: EMFILE with NET_SOCKETS_MAX open.
///
/// ### Example
/// @code{.c}
/// const int fd = socket(AF_INET, SOCK_DGRAM, 0);
///
/// if (fd < 0) {
/// 	dbgio_puts("No socket left\n");
/// }
/// @endcode
int socket(int domain, int type, int protocol);

/// @brief Gives a socket its port, and its address when the machine has several.
///
/// @param fd The socket.
/// @param address A `struct sockaddr_in`: INADDR_ANY for any of its own, port 0 for one that is free.
/// @param length Its size.
/// @return 0, or -1 with the reason in errno: EADDRINUSE when another has the port.
///
/// ### Example
/// @code{.c}
/// #include <netinet/in.h>
///
/// bool
/// port_take(int fd)
/// {
/// 	const struct sockaddr_in in = {.sin_family = AF_INET, .sin_port = htons(7000)};
///
/// 	return (bind(fd, (const struct sockaddr *)&in, sizeof(in)) == 0);
/// }
/// @endcode
int bind(int fd, const struct sockaddr *address, socklen_t length);

/// @brief Makes a stream socket wait for connections, which accept() gives.
///
/// @param fd The socket, after bind().
/// @param backlog How many wait for accept() at most: SOMAXCONN or fewer.
/// @return 0, or -1 with the reason in errno.
///
/// ### Example
/// @code{.c}
/// bool
/// server_start(int fd)
/// {
/// 	return (listen(fd, SOMAXCONN) == 0);
/// }
/// @endcode
int listen(int fd, int backlog);

/// @brief Takes the next connection of a socket that listens, and waits for one unless it is O_NONBLOCK.
///
/// @param fd The socket that listens.
/// @param address Takes who it is, or NULL.
/// @param length The room there, then the size taken. NULL with NULL.
/// @return The connection's own descriptor, or -1 with the reason in errno: EAGAIN when there is none.
///
/// ### Example
/// @code{.c}
/// int
/// player_wait(int listener)
/// {
/// 	return accept(listener, NULL, NULL);
/// }
/// @endcode
int accept(int fd, struct sockaddr *address, socklen_t *length);

/// @brief Connects a stream socket, and waits for it unless it is O_NONBLOCK. On a datagram socket it only sets whom send() and
/// recv() are with.
///
/// @param fd The socket.
/// @param address The other end, a `struct sockaddr_in`.
/// @param length Its size.
/// @return 0, or -1 with the reason in errno: EINPROGRESS when it goes on by itself, ECONNREFUSED, ETIMEDOUT.
///
/// ### Example
/// @code{.c}
/// #include <net.h>
/// #include <netinet/in.h>
///
/// bool
/// other_console_connect(int fd)
/// {
/// 	const struct sockaddr_in in = {
/// 		.sin_family = AF_INET,
/// 		.sin_port = htons(7000),
/// 		.sin_addr.s_addr = htonl(NET_LINK_ADDRESS_FIRST)
/// 	};
///
/// 	return (connect(fd, (const struct sockaddr *)&in, sizeof(in)) == 0);
/// }
/// @endcode
int connect(int fd, const struct sockaddr *address, socklen_t length);

/// @brief Ends one way of a connection, or both, with the descriptor still open.
///
/// @param fd The socket.
/// @param how SHUT_RD, SHUT_WR or SHUT_RDWR.
/// @return 0, or -1 with the reason in errno: ENOTCONN.
///
/// ### Example
/// @code{.c}
/// void
/// last_words(int fd)
/// {
/// 	(void)send(fd, "bye", 3, 0);
/// 	(void)shutdown(fd, SHUT_WR);
/// }
/// @endcode
int shutdown(int fd, int how);

/// @brief Sends to the other end of a connected socket. With no room it waits, unless it is O_NONBLOCK or MSG_DONTWAIT.
///
/// @param fd The socket.
/// @param buffer The bytes.
/// @param size How many. A datagram is sent whole or not at all.
/// @param flags 0 or MSG_DONTWAIT.
/// @return How many it took, which can be fewer on a stream that doesn't wait, or -1 with the reason in errno: EAGAIN,
/// EPIPE, EMSGSIZE.
///
/// ### Example
/// @code{.c}
/// bool
/// buttons_send(int fd, uint16_t buttons)
/// {
/// 	const uint8_t bytes[2] = {(uint8_t)(buttons >> 8), (uint8_t)buttons};
///
/// 	return (send(fd, bytes, sizeof(bytes), MSG_DONTWAIT) == sizeof(bytes));
/// }
/// @endcode
ssize_t send(int fd, const void *buffer, size_t size, int flags);

/// @brief Takes what came to a socket. With nothing there it waits, unless it is O_NONBLOCK or MSG_DONTWAIT.
///
/// @param fd The socket.
/// @param buffer Takes the bytes.
/// @param size Its room. What a datagram has past it is lost.
/// @param flags 0, or MSG_DONTWAIT, MSG_PEEK and MSG_WAITALL.
/// @return How many, 0 when the other end of a connection sends no more, or -1 with the reason in errno: EAGAIN with
/// nothing there, ECONNRESET.
///
/// ### Example
/// @code{.c}
/// void
/// bytes_take(int fd)
/// {
/// 	uint8_t bytes[64];
///
/// 	while (recv(fd, bytes, sizeof(bytes), MSG_DONTWAIT) > 0) {
/// 		// what came
/// 	}
/// }
/// @endcode
ssize_t recv(int fd, void *buffer, size_t size, int flags);

/// @brief send() to an address of its own, for a datagram socket.
///
/// @param fd The socket.
/// @param buffer The bytes.
/// @param size How many.
/// @param flags 0 or MSG_DONTWAIT.
/// @param address Whom to, or NULL for the one connect() set.
/// @param length Its size.
/// @return As send().
///
/// ### Example
/// @code{.c}
/// #include <netinet/in.h>
///
/// void
/// all_greet(int fd, const struct sockaddr_in *to)
/// {
/// 	(void)sendto(fd, "hi", 2, 0, (const struct sockaddr *)to, sizeof(*to));
/// }
/// @endcode
ssize_t sendto(int fd, const void *buffer, size_t size, int flags, const struct sockaddr *address, socklen_t length);

/// @brief recv() that also says who sent it.
///
/// @param fd The socket.
/// @param buffer Takes the bytes.
/// @param size Its room.
/// @param flags As recv()'s.
/// @param address Takes the sender, or NULL.
/// @param length The room there, then the size taken. NULL with NULL.
/// @return As recv().
///
/// ### Example
/// @code{.c}
/// #include <netinet/in.h>
///
/// void
/// echo_turn(int fd)
/// {
/// 	uint8_t bytes[64];
/// 	struct sockaddr_in from;
/// 	socklen_t length = sizeof(from);
/// 	const ssize_t size = recvfrom(fd, bytes, sizeof(bytes), MSG_DONTWAIT, (struct sockaddr *)&from, &length);
///
/// 	if (size > 0) {
/// 		(void)sendto(fd, bytes, (size_t)size, 0, (const struct sockaddr *)&from, length);
/// 	}
/// }
/// @endcode
ssize_t recvfrom(int fd, void *buffer, size_t size, int flags, struct sockaddr *address, socklen_t *length);

/// @brief The socket's own address and port.
///
/// @param fd The socket.
/// @param address Takes them, a `struct sockaddr_in`.
/// @param length The room there, then the size taken.
/// @return 0, or -1 with the reason in errno.
///
/// ### Example
/// @code{.c}
/// #include <netinet/in.h>
///
/// uint16_t
/// port_get(int fd)
/// {
/// 	struct sockaddr_in in;
/// 	socklen_t length = sizeof(in);
///
/// 	return (getsockname(fd, (struct sockaddr *)&in, &length) == 0) ? ntohs(in.sin_port) : 0;
/// }
/// @endcode
int getsockname(int fd, struct sockaddr *address, socklen_t *length);

/// @brief The other end's address and port.
///
/// @param fd The socket.
/// @param address Takes them, a `struct sockaddr_in`.
/// @param length The room there, then the size taken.
/// @return 0, or -1 with the reason in errno: ENOTCONN.
///
/// ### Example
/// @code{.c}
/// bool
/// is_connected(int fd)
/// {
/// 	struct sockaddr_storage other;
/// 	socklen_t length = sizeof(other);
///
/// 	return (getpeername(fd, (struct sockaddr *)&other, &length) == 0);
/// }
/// @endcode
int getpeername(int fd, struct sockaddr *address, socklen_t *length);

/// @brief Reads an option.
///
/// @param fd The socket.
/// @param level SOL_SOCKET or IPPROTO_TCP.
/// @param name The option.
/// @param value Takes it: an int, but for SO_LINGER and the two times.
/// @param length The room there, then the size taken.
/// @return 0, or -1 with the reason in errno: ENOPROTOOPT for one there isn't.
///
/// ### Example
/// @code{.c}
/// int
/// connect_error_get(int fd)
/// {
/// 	int error = 0;
/// 	socklen_t length = sizeof(error);
///
/// 	return (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) == 0) ? error : -1;
/// }
/// @endcode
int getsockopt(int fd, int level, int name, void *value, socklen_t *length);

/// @brief Sets an option.
///
/// @param fd The socket.
/// @param level SOL_SOCKET or IPPROTO_TCP.
/// @param name The option.
/// @param value Its value: an int, but for SO_LINGER and the two times.
/// @param length Its size.
/// @return 0, or -1 with the reason in errno: ENOPROTOOPT for one there isn't.
///
/// ### Example
/// @code{.c}
/// #include <sys/time.h>
///
/// void
/// two_seconds_at_most(int fd)
/// {
/// 	const struct timeval time = {.tv_sec = 2};
///
/// 	(void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &time, sizeof(time));
/// }
/// @endcode
int setsockopt(int fd, int level, int name, const void *value, socklen_t length);

/// @}

#ifdef __cplusplus
}
#endif

#endif /* !_LIBNET_SYS_SOCKET_H_ */
