/**
 *    Name:         config_types.h
 *    Description:  libogg's types for the codecs test (#50), which its configure script would write.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef __CONFIG_TYPES_H__
#define __CONFIG_TYPES_H__

// Tremor gives int variables to functions that take ogg_int32_t pointers, and the SH-2's int32_t is a long, as wide
// as an int but another type to GCC: so int and not stdint.h's. Every machine here has 16, 32 and 64 bits in these.
typedef short ogg_int16_t;
typedef unsigned short ogg_uint16_t;
typedef int ogg_int32_t;
typedef unsigned int ogg_uint32_t;
typedef long long ogg_int64_t;
typedef unsigned long long ogg_uint64_t;

#endif
