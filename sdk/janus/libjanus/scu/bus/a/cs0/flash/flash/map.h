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

#ifndef _JANUS_FLASH_MAP_H_
#define _JANUS_FLASH_MAP_H_

/// @file
/// @brief Flash memory map for the A bus CS0 area: the FLASH base macro and flash I/O register offsets.

/// @addtogroup MEMORY_MAP_AREAS
/// @{

/// @brief Specify offset @p x for address space.
///
/// @param x The byte offset.
#define FLASH(x) (0x22000000UL + (x))

/// @}

/// @addtogroup MEMORY_MAP
/// @defgroup MEMORY_MAP_FLASH_IO_REGISTERS FLASH I/O
/// @ingroup MEMORY_MAP
/// @{

/// @brief The shift from an address of one of the cartridge's flash chips to its byte offset in FLASH().
///
/// The Action Replay carries two 8-bit flash chips, Atmel AT29C010A-12PC (128 Kbyte each), as 256 Kbyte at
/// 0x22000000, mirrored every 256 Kbyte (Charles MacDonald's "EMS Action Replay Plus notes", SH-2 memory map of
/// the cart). Two 8-bit chips that fill 256 Kbyte of the 16-bit A-bus sit one per byte lane and see the same word
/// address: a chip's address bit 0 is the bus's bit 1, and a command word such as 0x9090 reaches both. ADDR_55 and
/// ADDR_AA are the chips' 0x5555 and 0x2AAA shifted this way (#892).
//? Not measured on a cartridge: the notes give the chips and the range, not the wiring of the address lines. The
//? command words written to both lanes (FLASH_CMD_ID_ENTRY's 0x9090) and ADDR_55 and ADDR_AA say the same.
#define FLASH_CHIP_ADDRESS_SHIFT 1

/// @brief A chip's address of its manufacturer code in software product identification mode.
///
/// AT29C010A datasheet (Atmel 0394F, 02/03), Software Product Identification Entry, note 2 (p. 12): A1-A15 low,
/// the manufacturer code is read with A0 low (#892).
#define FLASH_CHIP_ID_VENDOR 0x00000UL

/// @brief A chip's address of its device code in software product identification mode.
///
/// AT29C010A datasheet (Atmel 0394F, 02/03), Software Product Identification Entry, note 2 (p. 12): A1-A15 low,
/// the device code is read with A0 high (#892).
#define FLASH_CHIP_ID_DEVICE 0x00001UL

/// @brief Flash ID vendor: the offset of the manufacturer code's word, both chips' byte in it.
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define VENDOR_ID (FLASH_CHIP_ID_VENDOR << FLASH_CHIP_ADDRESS_SHIFT)

/// @brief Flash ID device: the offset of the device code's word, both chips' byte in it. Was 0, the vendor's
/// offset, in libyaul (#892).
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define DEVICE_ID (FLASH_CHIP_ID_DEVICE << FLASH_CHIP_ADDRESS_SHIFT)

/// @brief Flash sees this as 0x5555.
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ADDR_55   0x0000AAAAUL

/// @brief Flash sees this as 0x2AAA.
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ADDR_AA   0x00005554UL

/// @}

#endif /* !_JANUS_FLASH_MAP_H_ */
