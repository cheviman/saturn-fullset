/**
 *    Name:         inet.h
 *    Description:  POSIX's <arpa/inet.h> for libnet's sockets (#47): picolibc's has the byte orders alone
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LIBNET_ARPA_INET_H_
#define _LIBNET_ARPA_INET_H_

/* picolibc's guard: whatever includes it after this one has what it gives. */
#define __ARPA_INET_H__

#include <netinet/in.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Macros too, as picolibc's are: glibc's <netinet/in.h> on the PC isn't read beside these. */
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define htonl(value)	((uint32_t)(value))
#define htons(value)	((uint16_t)(value))
#else
#define htonl(value)	((uint32_t)((((uint32_t)(value) & 0xFFU) << 24) | (((uint32_t)(value) & 0xFF00U) << 8) | \
			(((uint32_t)(value) >> 8) & 0xFF00U) | ((uint32_t)(value) >> 24)))
#define htons(value)	((uint16_t)((((uint16_t)(value) & 0xFFU) << 8) | ((uint16_t)(value) >> 8)))
#endif
#define ntohl(value)	htonl(value)
#define ntohs(value)	htons(value)

in_addr_t inet_addr(const char *text);
int inet_aton(const char *text, struct in_addr *address);
/* The text is the library's, until the next call. */
char *inet_ntoa(struct in_addr address);
int inet_pton(int family, const char *text, void *address);
const char *inet_ntop(int family, const void *address, char *text, socklen_t size);

#ifdef __cplusplus
}
#endif

#endif /* !_LIBNET_ARPA_INET_H_ */
