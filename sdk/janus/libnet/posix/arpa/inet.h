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

/// @file
/// @brief POSIX's order of the network and addresses as texts.

/* picolibc's guard: whatever includes it after this one has what it gives. */
#define __ARPA_INET_H__

#include <netinet/in.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @addtogroup NET
/// @{

/* Macros too, as picolibc's are: glibc's <netinet/in.h> on the PC isn't read beside these. */
#if defined(__DOXYGEN__) || (defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__))
/// @brief A 32-bit number of the machine in network order. The SH-2 is big-endian: the same number.
/// @param value The number.
#define htonl(value)	((uint32_t)(value))
/// @brief A 16-bit one.
/// @param value The number.
#define htons(value)	((uint16_t)(value))
#else
#define htonl(value)	((uint32_t)((((uint32_t)(value) & 0xFFU) << 24) | (((uint32_t)(value) & 0xFF00U) << 8) | \
			(((uint32_t)(value) >> 8) & 0xFF00U) | ((uint32_t)(value) >> 24)))
#define htons(value)	((uint16_t)((((uint16_t)(value) & 0xFFU) << 8) | ((uint16_t)(value) >> 8)))
#endif
/// @brief htonl() the other way.
/// @param value The number.
#define ntohl(value)	htonl(value)
/// @brief htons() the other way.
/// @param value The number.
#define ntohs(value)	htons(value)

/// @brief An address from its text, for a program that has it: inet_pton() tells 255.255.255.255 from an error.
///
/// @param text Its four numbers with points.
/// @return It in network order, or INADDR_NONE.
///
/// ### Example
/// @code{.c}
/// const in_addr_t address = inet_addr("10.0.0.1");
///
/// if (address == INADDR_NONE) {
/// 	dbgio_puts("Not an address\n");
/// }
/// @endcode
in_addr_t inet_addr(const char *text);

/// @brief An address from its text, in any of the forms the old calls take (hexadecimal, fewer numbers).
///
/// @param text The text.
/// @param address Takes it.
/// @return 1, or 0 when it isn't one.
///
/// ### Example
/// @code{.c}
/// struct in_addr address;
///
/// if (inet_aton("10.0.0.1", &address) == 0) {
/// 	dbgio_puts("Not an address\n");
/// }
/// @endcode
int inet_aton(const char *text, struct in_addr *address);
/// @brief An address as its text.
///
/// @param address The address.
/// @return The text, the library's until the next call.
///
/// ### Example
/// @code{.c}
/// const struct in_addr address = {.s_addr = htonl(INADDR_LOOPBACK)};
///
/// dbgio_puts(inet_ntoa(address));
/// @endcode
char *inet_ntoa(struct in_addr address);

/// @brief An address from its text, its four decimal numbers alone.
///
/// @param family AF_INET.
/// @param text The text.
/// @param address Takes it, a `struct in_addr`.
/// @return 1, 0 when it isn't one, or -1 with EAFNOSUPPORT for another family.
///
/// ### Example
/// @code{.c}
/// bool
/// address_read(const char *text, struct in_addr *address)
/// {
/// 	return (inet_pton(AF_INET, text, address) == 1);
/// }
/// @endcode
int inet_pton(int family, const char *text, void *address);

/// @brief An address as its text.
///
/// @param family AF_INET.
/// @param address The address, a `struct in_addr`.
/// @param text Takes it.
/// @param size Its room: INET_ADDRSTRLEN is enough.
/// @return `text`, or NULL with ENOSPC or EAFNOSUPPORT.
///
/// ### Example
/// @code{.c}
/// const struct in_addr address = {.s_addr = htonl(INADDR_LOOPBACK)};
/// char text[INET_ADDRSTRLEN];
///
/// if (inet_ntop(AF_INET, &address, text, sizeof(text)) != NULL) {
/// 	dbgio_puts(text);
/// }
/// @endcode
const char *inet_ntop(int family, const void *address, char *text, socklen_t size);

/// @}

#ifdef __cplusplus
}
#endif

#endif /* !_LIBNET_ARPA_INET_H_ */
