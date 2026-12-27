/**
 *    Name:         lwipopts.h
 *    Description:  How libnet builds lwIP (#47): IPv4, TCP, UDP, ICMP, DNS and PPP, no threads, no malloc, and the memory it
 *                  takes, which is all static
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The sizes below are what sdk/janus/libnet/README.md's table adds up. A program can't change them: the library is
 *    built once.
 */

#ifndef _LIBNET_PORT_LWIPOPTS_H_
#define _LIBNET_PORT_LWIPOPTS_H_

// No operating system: everything runs in net_poll() and in the calls, on one CPU, outside the interrupts. lwIP's own
// sockets need threads, so ours (socket.c) are written over its callbacks.
#define NO_SYS				1
#define SYS_LIGHTWEIGHT_PROT		0
#define LWIP_NETCONN			0
#define LWIP_SOCKET			0

#define LWIP_IPV4			1
#define LWIP_IPV6			0
#define LWIP_ARP			0
#define LWIP_ETHERNET			0
#define LWIP_ICMP			1
#define LWIP_RAW			0
#define LWIP_UDP			1
#define LWIP_TCP			1
#define LWIP_STATS			0

// A datagram doesn't go in pieces: socket.c gives EMSGSIZE for one that doesn't fit the transport's packet. In pieces, one
// lost would lose them all, and the pieces of several would wait in memory.
#define IP_REASSEMBLY			0
#define IP_FRAG				0

// 127.0.0.1, the first transport. The packets to itself wait for net_poll().
#define LWIP_NETIF_LOOPBACK		1
#define LWIP_HAVE_LOOPIF		1
#define LWIP_LOOPBACK_MAX_PBUFS		24

// The names of getaddrinfo(), when the transport gave a server (PPP's does).
#define LWIP_DNS			1
#define DNS_TABLE_SIZE			2
#define DNS_MAX_NAME_LENGTH		128

// The SH-2 reads a longword on 4 bytes only (an address error otherwise).
#define MEM_ALIGNMENT			4

// What is sent and not acknowledged yet, and the datagrams, are here: three connections with their send buffer full.
#define MEM_SIZE			(8 * 1024)

// What is received and not read yet. Small pieces, chained: a game's packets are some tens of bytes each, and one of them in
// a piece of the largest packet's size would leave the rest unused.
#define PBUF_POOL_SIZE			40
#define PBUF_POOL_BUFSIZE		128
#define PBUF_LINK_HLEN			0
#define MEMP_NUM_PBUF			12

#define MEMP_NUM_TCP_PCB		8
#define MEMP_NUM_TCP_PCB_LISTEN		4
#define MEMP_NUM_UDP_PCB		(8 + 1)		// the sockets', and DNS's
#define MEMP_NUM_TCP_SEG		32

// 536 is what every host takes with no path discovery: RFC 1122's 576 bytes less the two headers.
#define TCP_MSS				536
#define TCP_WND				(4 * TCP_MSS)
#define TCP_SND_BUF			(4 * TCP_MSS)
#define TCP_LISTEN_BACKLOG		1

// lwIP counts its waits in halves of a second (TCP_TMR_INTERVAL 250). On a link whose round trip is a few
// milliseconds a lost segment would then stop a game for one; the time measured of each connection's round trips still
// lengthens it over a modem.
#define TCP_TMR_INTERVAL		50
#define LWIP_TCP_RTO_TIME		1000

// PPP for a modem: a user and a password by either of the two ways a provider asks for them. ppp.c starts it.
#define PPP_SUPPORT			1
#define PAP_SUPPORT			1
#define CHAP_SUPPORT			1
#define VJ_SUPPORT			0
#define MEMP_NUM_PPP_PCB		1
// A packet of 1,500 bytes takes 0.4 s of a 28,800 bit/s modem, and a game's waits behind it.
#define PPP_MRU				576
// The other end is asked whether it is there every 10 seconds, and three with no answer end it.
#define LCP_ECHOINTERVAL		10
#define LCP_MAXECHOFAILS		3

#define SO_REUSE			1
#define LWIP_TCP_KEEPALIVE		1

// The program's names are posix/arpa/inet.h's.
#define LWIP_DONT_PROVIDE_BYTEORDER_FUNCTIONS
#define LWIP_RANDOMIZE_INITIAL_LOCAL_PORTS 1

#endif /* !_LIBNET_PORT_LWIPOPTS_H_ */
