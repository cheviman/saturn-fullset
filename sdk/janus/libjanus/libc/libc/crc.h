#ifndef _LIB_CRC_H_
#define _LIB_CRC_H_

#include <stdint.h>

#include <sys/cdefs.h>

typedef uint8_t crc_t;

__BEGIN_DECLS

extern crc_t crc_calculate(const uint8_t *buffer, size_t len);
/* crc_calculate(a + b) is crc_update(crc_calculate(a), b): the same CRC taken in pieces. */
extern crc_t crc_update(crc_t crc, const uint8_t *buffer, size_t len);

__END_DECLS

#endif /* _LIB_CRC_H_ */
