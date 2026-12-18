#ifndef _LIB_CRC_H_
#define _LIB_CRC_H_

/// @file
/// @brief CRC-8 (polynomial 0x07, initial 0, no reflection, no final XOR) over a byte buffer.

#include <stdint.h>

#include <sys/cdefs.h>

/// @brief The 8-bit CRC value, stored in a uint8_t.
typedef uint8_t crc_t;

__BEGIN_DECLS

/// @brief Computes the CRC-8 over an entire buffer starting from an initial value of 0.
/// @param buffer Pointer to the input data.
/// @param len Number of bytes in the buffer.
/// @return The CRC-8 of the buffer.
///
/// ### Example
/// @code{.c}
/// uint8_t data[] = {0x01, 0x02, 0x03};
/// crc_t crc = crc_calculate(data, 3);
/// @endcode
extern crc_t crc_calculate(const uint8_t *buffer, size_t len);
/* crc_calculate(a + b) is crc_update(crc_calculate(a), b): the same CRC taken in pieces. */
/// @brief Continues a CRC-8 computation from a given intermediate state over the next bytes.
/// @param crc The running CRC value from a previous computation.
/// @param buffer Pointer to the next segment of data.
/// @param len Number of bytes in the buffer.
/// @return The updated CRC-8 value.
///
/// ### Example
/// @code{.c}
/// uint8_t data[] = {0x01, 0x02, 0x03};
/// crc_t crc = crc_update(0x00, data, 3);
/// @endcode
extern crc_t crc_update(crc_t crc, const uint8_t *buffer, size_t len);

__END_DECLS

#endif /* _LIB_CRC_H_ */
