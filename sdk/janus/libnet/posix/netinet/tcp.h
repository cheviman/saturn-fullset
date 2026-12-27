/**
 *    Name:         tcp.h
 *    Description:  POSIX's <netinet/tcp.h> for libnet's sockets (#47)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LIBNET_NETINET_TCP_H_
#define _LIBNET_NETINET_TCP_H_

/// @file
/// @brief POSIX's options of TCP.

/// @addtogroup NET
/// @{

/// @brief Not 0: what is sent leaves at once, however small. A game that sends its buttons each frame wants it.
#define TCP_NODELAY	1

/// @}

#endif /* !_LIBNET_NETINET_TCP_H_ */
