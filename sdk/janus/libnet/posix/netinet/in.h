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

#include <stdint.h>
#include <sys/socket.h>

/* picolibc's <sys/types.h> gives these two under _DEFAULT_SOURCE. */
#ifndef _IN_ADDR_T_DECLARED
typedef uint32_t in_addr_t;
#define _IN_ADDR_T_DECLARED
#endif
#ifndef _IN_PORT_T_DECLARED
typedef uint16_t in_port_t;
#define _IN_PORT_T_DECLARED
#endif

/* In network order. */
struct in_addr {
	in_addr_t s_addr;
};

struct sockaddr_in {
	sa_family_t sin_family;
	in_port_t sin_port;
	struct in_addr sin_addr;
	unsigned char sin_zero[8];
};

#define IPPROTO_IP	0
#define IPPROTO_ICMP	1
#define IPPROTO_TCP	6
#define IPPROTO_UDP	17

/* In the machine's order: htonl(INADDR_ANY). */
#define INADDR_ANY		((in_addr_t)0x00000000)
#define INADDR_LOOPBACK		((in_addr_t)0x7F000001)
#define INADDR_BROADCAST	((in_addr_t)0xFFFFFFFF)
#define INADDR_NONE		((in_addr_t)0xFFFFFFFF)

#define INET_ADDRSTRLEN	16

#include <arpa/inet.h>

#endif /* !_LIBNET_NETINET_IN_H_ */
