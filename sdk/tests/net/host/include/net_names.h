/**
 *    Name:         net_names.h
 *    Description:  Read before every file of the PC's build of libnet (#47): its calls take other names, as the PC's own C
 *                  library has the same ones and uses them
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef NET_NAMES_H
#define NET_NAMES_H

#define socket		net_host_socket
#define bind		net_host_bind
#define listen		net_host_listen
#define accept		net_host_accept
#define connect		net_host_connect
#define shutdown	net_host_shutdown
#define send		net_host_send
#define recv		net_host_recv
#define sendto		net_host_sendto
#define recvfrom	net_host_recvfrom
#define getsockname	net_host_getsockname
#define getpeername	net_host_getpeername
#define getsockopt	net_host_getsockopt
#define setsockopt	net_host_setsockopt
#define close		net_host_close
#define read		net_host_read
#define write		net_host_write
#define fcntl		net_host_fcntl
#define poll		net_host_poll
#define select		net_host_select
#define inet_addr	net_host_inet_addr
#define inet_aton	net_host_inet_aton
#define inet_ntoa	net_host_inet_ntoa
#define inet_pton	net_host_inet_pton
#define inet_ntop	net_host_inet_ntop
#define getaddrinfo	net_host_getaddrinfo
#define freeaddrinfo	net_host_freeaddrinfo
#define gai_strerror	net_host_gai_strerror
#define getnameinfo	net_host_getnameinfo
#define gethostbyname	net_host_gethostbyname

#endif /* !NET_NAMES_H */
