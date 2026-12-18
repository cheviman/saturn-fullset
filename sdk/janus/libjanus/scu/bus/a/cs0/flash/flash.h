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
#include <cpu/frt.h>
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

/// @brief The pause in ms after the ID entry, before the IDs are read, and after the ID exit, before the flash is
/// read again.
///
/// AT29C010A datasheet (Atmel 0394F, 02/03), Software Product Identification Entry and Exit, p. 12: "PAUSE 10 mS"
/// after the last write of each sequence, before the chip is in the mode. Taken as the least the chip needs (#897).
#define FLASH_ID_PAUSE_MS   10

/// @cond
// The ticks added to each millisecond's count: CPU_FRT_COUNT_1MS rounds a millisecond to the nearest tick, so a count
// can be short by up to half a tick, and FLASH_ID_PAUSE_MS of them by up to FLASH_ID_PAUSE_MS / 2 ticks (5 in PAL
// 320 mode at phi/128: 10 x 208 = 2080 ticks, where 10 ms is 2085). One more tick a millisecond covers it.
#define __FLASH_ID_PAUSE_ROUNDING_TICKS_1MS 1U

// The tick added to the whole wait: the first read of FRC may come just before it counts, so a wait of n ticks by
// FRC lasts more than n - 1.
#define __FLASH_ID_PAUSE_PHASE_TICKS        1U

// Waits FLASH_ID_PAUSE_MS on the FRT of the CPU that calls, by FRC and cpu_frt_count_1ms_get(), which gives the
// ticks of 1 ms at the divisor, the CPU clock and the TV standard in force (cpu/frt.h). Never less than
// FLASH_ID_PAUSE_MS, and at most 15 ticks more over the twelve clocks and divisors (NTSC 352 mode at phi/8: 35,811
// ticks waited, where 10 ms is 35,796, 4.2 us more; the most in time is 13 ticks at phi/128 there, 58 us), plus the
// time the CPU takes from one read of FRC to the next. The longest wait, 35,811 ticks, is
// under FRC's 65,536, so FRC's difference since the start, taken in 16 bits, never wraps past it.
// An FRT that counts an external clock (CPU_FRT_CLOCK_DIV_RISING_EDGE) has no millisecond: no wait then.
//? With CPU_FRT_CLOCK_DIV_RISING_EDGE the caller gets no pause, and the chip may not be in the mode yet: no other
//? clock of libjanus's knows the time without the FRT.
static inline void __always_inline
__flash_id_pause(void)
{
    const uint16_t count_1ms = cpu_frt_count_1ms_get();

    if (count_1ms == 0) {
        return;
    }

    const uint16_t ticks = (uint16_t)((FLASH_ID_PAUSE_MS * (count_1ms + __FLASH_ID_PAUSE_ROUNDING_TICKS_1MS)) +
      __FLASH_ID_PAUSE_PHASE_TICKS);
    const uint16_t start = cpu_frt_count_get();

    while ((uint16_t)(cpu_frt_count_get() - start) < ticks) {
    }
}
/// @endcond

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
/// @details Waits FLASH_ID_PAUSE_MS after the ID entry and again after the exit, by the calling CPU's FRT: about
/// 20 ms in all. With the FRT on an external clock (CPU_FRT_CLOCK_DIV_RISING_EDGE) it can't time them and doesn't
/// wait.
///
/// ### Example
/// @code{.c}
/// const uint16_t vendor_id = flash_vendor_get();
/// @endcode
static inline uint16_t __always_inline
flash_vendor_get(void)
{
    flash_command_write(FLASH_CMD_ID_ENTRY);
    __flash_id_pause();
    const uint16_t vendor_id = MEMORY_READ(16, FLASH(VENDOR_ID));
    flash_command_write(FLASH_CMD_ID_EXIT);
    __flash_id_pause();

    return vendor_id;
}

/// @return The 16-bit device ID read from FLASH(DEVICE_ID) in ID-entry mode: one byte per chip, so 0xD5D5 on the
/// Action Replay's two AT29C010A (the device code 0xD5: datasheet 0394F, Operating Modes, note 4, p. 5).
///
/// @details Waits FLASH_ID_PAUSE_MS after the ID entry and again after the exit, by the calling CPU's FRT: about
/// 20 ms in all. With the FRT on an external clock (CPU_FRT_CLOCK_DIV_RISING_EDGE) it can't time them and doesn't
/// wait.
///
/// ### Example
/// @code{.c}
/// const uint16_t device = flash_device_get();
/// @endcode
static inline uint16_t __always_inline
flash_device_get(void)
{
    flash_command_write(FLASH_CMD_ID_ENTRY);
    __flash_id_pause();
    const uint16_t device_id = MEMORY_READ(16, FLASH(DEVICE_ID));
    flash_command_write(FLASH_CMD_ID_EXIT);
    __flash_id_pause();

    return device_id;
}

/// @}

__END_DECLS

#endif /* !_JANUS_FLASH_H_ */
