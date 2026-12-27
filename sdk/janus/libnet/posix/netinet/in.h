/**
 *    Name:         in.h
 *    Description:  POSIX's <netinet/in.h> for libnet's sockets (#47): IPv4
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LIBNET_NETINET_IN_H_
#define _LIBNET_NETINET_IN_H_

/// @file
/// @brief POSIX's IPv4 addresses.

#include <stdint.h>
#include <sys/socket.h>

/// @addtogroup NET
/// @{

/* picolibc's <sys/types.h> gives these two under _DEFAULT_SOURCE. */
#ifndef _IN_ADDR_T_DECLARED
/// @brief An address, in network order.
typedef uint32_t in_addr_t;
#define _IN_ADDR_T_DECLARED
#endif
#ifndef _IN_PORT_T_DECLARED
/// @brief A port, in network order.
typedef uint16_t in_port_t;
#define _IN_PORT_T_DECLARED
#endif

/* In network order. */
/// @brief An address.
struct in_addr {
	/// In network order: htonl(INADDR_LOOPBACK).
	in_addr_t s_addr;
};

/// @brief An address and a port, for a `struct sockaddr *`.
struct sockaddr_in {
	/// AF_INET.
	sa_family_t sin_family;
	/// The port, in network order: htons(7000).
	in_port_t sin_port;
	/// The address.
	struct in_addr sin_addr;
	/// Not used.
	unsigned char sin_zero[8];
};

#define IPPROTO_IP	0	///< IP.
#define IPPROTO_ICMP	1	///< ICMP: there are no raw sockets to use it with.
#define IPPROTO_TCP	6	///< SOCK_STREAM's, and the level of TCP_NODELAY.
#define IPPROTO_UDP	17	///< SOCK_DGRAM's.

/* In the machine's order: htonl(INADDR_ANY). */
#define INADDR_ANY		((in_addr_t)0x00000000)	///< Any of this machine's, to bind().
#define INADDR_LOOPBACK		((in_addr_t)0x7F000001)	///< This machine, 127.0.0.1.
#define INADDR_BROADCAST	((in_addr_t)0xFFFFFFFF)	///< Everyone, 255.255.255.255.
#define INADDR_NONE		((in_addr_t)0xFFFFFFFF)	///< inet_addr()'s error.

#define INET_ADDRSTRLEN	16	///< Room for an address's text with its end.

/// @}

#include <arpa/inet.h>

#endif /* !_LIBNET_NETINET_IN_H_ */
