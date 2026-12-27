/**
 *    Name:         cc.h
 *    Description:  What lwIP asks of the compiler and the machine (#47): the SH-2's byte order, a random number and what an
 *                  assert does
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LIBNET_PORT_ARCH_CC_H_
#define _LIBNET_PORT_ARCH_CC_H_

#include <stdint.h>
#include <stdlib.h>

// The PC's (sdk/tests/net) are little endian, the SH-2 of the console big endian.
// glibc's <stdlib.h> already says it.
#ifndef BYTE_ORDER
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define BYTE_ORDER	BIG_ENDIAN
#else
#define BYTE_ORDER	LITTLE_ENDIAN
#endif
#endif

#define LWIP_NO_CTYPE_H		0

uint32_t __net_random(void);

#define LWIP_RAND()		__net_random()

#ifdef NET_HOST
// The PC's checks stop on one, and print it.
void __net_host_assert(const char *text, const char *file, int line);

#define LWIP_PLATFORM_DIAG(x)
#define LWIP_PLATFORM_ASSERT(x)	__net_host_assert(x, __FILE__, __LINE__)
#ifdef _MSC_VER
#define PACK_STRUCT_USE_INCLUDES
#endif
#else
// lwIP's asserts are its own consistency, which the PC's checks run with; their texts alone are 7 KB. Empty and not
// LWIP_NOASSERT, with which the variables that only an assert reads give a warning each.
#define LWIP_PLATFORM_DIAG(x)
#define LWIP_PLATFORM_ASSERT(x)
#endif

#endif /* !_LIBNET_PORT_ARCH_CC_H_ */
