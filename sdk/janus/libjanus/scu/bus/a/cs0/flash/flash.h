/*-
 * Copyright (c) 2012, 2015 Anders Montonen
 *
 * Original software by ExCyber. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 * this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE. */

#ifndef _JANUS_FLASH_H_
#define _JANUS_FLASH_H_

/// @file
/// @brief Flash ROM access helpers: unlock sequence, command write, and vendor/device ID reads.

#include <scu/map.h>
#include <flash/map.h>

#include <sys/cdefs.h>

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

__BEGIN_DECLS

/// @defgroup FLASH Flashing related

/// @addtogroup FLASH
/// @{

/// @brief The command value 0x9090, written to FLASH(ADDR_55) to enter ID-entry mode.
#define FLASH_CMD_ID_ENTRY  0x9090

/// @brief The command value 0xF0F0, written to FLASH(ADDR_55) to exit ID-entry mode.
#define FLASH_CMD_ID_EXIT   0xF0F0

/// @brief The command value 0xA0A0, written to FLASH(ADDR_55) to initiate a page write.
#define FLASH_CMD_PAGEWRITE 0xA0A0

/// @brief Writes the unlock sequence 0xAAAA then 0x5555 to FLASH(ADDR_55) and FLASH(ADDR_AA).
/// @chip The cartridge's flash on the A-bus (FLASH(ADDR_55), FLASH(ADDR_AA))
///
/// ### Example
/// @code{.c}
/// flash_unlock();
/// @endcode
static inline void __always_inline
flash_unlock(void)
{
    MEMORY_WRITE(16, FLASH(ADDR_55), 0xAAAA);
    MEMORY_WRITE(16, FLASH(ADDR_AA), 0x5555);
}

/// @param command The command word to write to FLASH(ADDR_55) after the unlock sequence.
///
/// ### Example
/// @code{.c}
/// flash_command_write(FLASH_CMD_PAGEWRITE);
/// @endcode
static inline void __always_inline
flash_command_write(const uint16_t command)
{
    flash_unlock();

    MEMORY_WRITE(16, FLASH(ADDR_55), command);
}

/// @return The 16-bit vendor ID read from FLASH(VENDOR_ID) in ID-entry mode: one byte per chip, so 0x1F1F on the
/// Action Replay's two AT29C010A (Atmel's manufacturer code 0x1F: datasheet 0394F, Operating Modes, note 4, p. 5).
///
/// ### Example
/// @code{.c}
/// const uint16_t vendor_id = flash_vendor_get();
/// @endcode
static inline uint16_t __always_inline
flash_vendor_get(void)
{
    flash_command_write(FLASH_CMD_ID_ENTRY);
    //? No pause after the entry or the exit, where the AT29C010A's datasheet has 10 ms each (#897).
    const uint16_t vendor_id = MEMORY_READ(16, FLASH(VENDOR_ID));
    flash_command_write(FLASH_CMD_ID_EXIT);

    return vendor_id;
}

/// @return The 16-bit device ID read from FLASH(DEVICE_ID) in ID-entry mode: one byte per chip, so 0xD5D5 on the
/// Action Replay's two AT29C010A (the device code 0xD5: datasheet 0394F, Operating Modes, note 4, p. 5).
///
/// ### Example
/// @code{.c}
/// const uint16_t device = flash_device_get();
/// @endcode
static inline uint16_t __always_inline
flash_device_get(void)
{
    flash_command_write(FLASH_CMD_ID_ENTRY);
    //? No pause after the entry or the exit, where the AT29C010A's datasheet has 10 ms each (#897).
    const uint16_t device_id = MEMORY_READ(16, FLASH(DEVICE_ID));
    flash_command_write(FLASH_CMD_ID_EXIT);

    return device_id;
}

/// @}

__END_DECLS

#endif /* !_JANUS_FLASH_H_ */
