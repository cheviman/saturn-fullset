/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_CRAM_H_
#define _JANUS_VDP2_CRAM_H_

/// @file
/// @brief Declares VDP2 Color RAM (CRAM) access macros, mode constants, and mode/offset functions.

#include <sys/cdefs.h>

#include <stdint.h>

#include <vdp2/map.h>
#include <vdp2/scrn.h>

__BEGIN_DECLS

/* Color RAM (CRAM) holds the color data for sprites and scroll screens.
 *
 * The CPU and DMA controller(s) can perform R/W access, though the image may
 * be corrupted by the access timing. Transfers are permitted only in word and
 * long word units; byte access is not
 * allowed */

/// @brief Computes a CPU byte address in CRAM from a word-level address.
/// @param address The 16-bit word within CRAM; the result is 0x25F00000 + (address << 1).
#define VDP2_CRAM_ADDR(address) (0x25F00000UL + ((address) << 1))

/// @brief Computes a CPU byte address in CRAM for mode 0 (RGB 555, 1024 colors).
/// @param _256_bank The 256-colour bank (512 bytes each).
/// @param _16_bank The 16-colour bank (32 bytes each), added to the 256-colour bank's address.
/// @param color_index The colour (2 bytes each), added to the banks' address.
#define VDP2_CRAM_MODE_0_OFFSET(_256_bank, _16_bank, color_index)              \
    (0x25F00000UL + ((_256_bank) << 9) +                                       \
                    ((_16_bank) << 5) +                                        \
                    ((color_index) << 1))
/// @brief Computes a CPU byte address in CRAM for mode 1 (RGB 555, 2048 colors).
/// @details Identical to VDP2_CRAM_MODE_0_OFFSET; same address layout.
/// @param _256_bank The 256-colour bank (512 bytes each).
/// @param _16_bank The 16-colour bank (32 bytes each), added to the 256-colour bank's address.
/// @param color_index The colour (2 bytes each), added to the banks' address.
#define VDP2_CRAM_MODE_1_OFFSET(_256_bank, _16_bank, color_index)              \
    VDP2_CRAM_MODE_0_OFFSET(_256_bank, _16_bank, color_index)
/// @brief Computes a CPU byte address in CRAM for mode 2 (RGB 888, 1024 colors).
/// @param _256_bank The 256-colour bank (1024 bytes each).
/// @param _16_bank The 16-colour bank (64 bytes each), added to the 256-colour bank's address.
/// @param color_index The colour (4 bytes each), added to the banks' address.
#define VDP2_CRAM_MODE_2_OFFSET(_256_bank, _16_bank, color_index)              \
     (0x25F00000UL + ((_256_bank) << 10) +                                     \
                     ((_16_bank) << 6) +                                       \
                     ((color_index) << 2))

/*-
 * CRAM Modes
 *
 * Mode 0: RGB 555 1,024 colors mirrored
 * Mode 1: RGB 555 2,048 colors
 * Mode 2: RGB 888 1,024 colors
 */

/// @brief Colour RAM mode 0, RAMCTL's CRMD 0: 1024 RGB 5:5:5 colours of 2 bytes, the second half of CRAM a copy of
/// the first (ST-058-R2 3.4, Color RAM Mode, p. 43-45, Figure 3.10; RAMCTL's CRMD table, p. 333).
#define VDP2_CRAM_MODE_0        0
/// @brief Colour RAM mode 1, CRMD 1: 2048 RGB 5:5:5 colours of 2 bytes (the same pages). The coefficient table in
/// colour RAM takes this mode (CRKTE, p. 45).
#define VDP2_CRAM_MODE_1        1
/// @brief Colour RAM mode 2, CRMD 2: 1024 RGB 8:8:8 colours of 4 bytes (the same pages). CRMD 3 is a setting the
/// manual doesn't allow (p. 333), so mode 2 is the last; @ref vdp2_cram_mode_set refuses any past it.
#define VDP2_CRAM_MODE_2        2
/// @brief How many colour RAM modes the manual gives: 3, @ref VDP2_CRAM_MODE_0 to @ref VDP2_CRAM_MODE_2, for a table
/// with an entry a mode.
#define VDP2_CRAM_MODES         3

/// @brief CRAM's bytes in mode 0: 1024 RGB 5:5:5 colours of 2 bytes (the rest mirrors them).
#define VDP2_CRAM_MODE_0_SIZE   0x0800
/// @brief CRAM's bytes in mode 1: 2048 RGB 5:5:5 colours of 2 bytes.
#define VDP2_CRAM_MODE_1_SIZE   0x1000
/// @brief CRAM's bytes in mode 2: 1024 RGB 8:8:8 colours of 4 bytes.
#define VDP2_CRAM_MODE_2_SIZE   0x1000

/// @brief CRAM's size: 0x1000 bytes.
#define VDP2_CRAM_SIZE          0x1000

/// @brief The value 0x0000; not used anywhere in the SDK's sources.
#define COLOR_PALETTE_DATA      0x0000
/// @brief The value 0x8000; not used anywhere in the SDK's sources.
#define COLOR_RGB_DATA          0x8000

/// @brief Holds a VDP2 CRAM mode (@ref VDP2_CRAM_MODE_0, @ref VDP2_CRAM_MODE_1 or @ref VDP2_CRAM_MODE_2), stored
/// in bits 13-12 of RAMCTL.
typedef uint32_t vdp2_cram_mode_t;

/// @brief Reads the current CRAM mode from the VDP2 shadow RAMCTL register.
/// @chip VDP2 (RAMCTL, bits 13-12 of the shadow register).
/// @return The current CRAM mode: @ref VDP2_CRAM_MODE_0, @ref VDP2_CRAM_MODE_1 or @ref VDP2_CRAM_MODE_2.
///
/// ### Example
/// @code{.c}
/// vdp2_cram_mode_t mode = vdp2_cram_mode_get();
/// @endcode
extern vdp2_cram_mode_t vdp2_cram_mode_get(void);
/// @brief Sets the CRAM mode in RAMCTL's CRMD (bits 13-12), leaving the register's other bits as they are.
/// @details Asserts that the mode is one the manual gives (@ref VDP2_CRAM_MODE_0 to @ref VDP2_CRAM_MODE_2); with
/// libjanus's asserts left out, the mode's bits past CRMD's two are dropped.
/// @chip VDP2 (RAMCTL register, via shadow_regs.ramctl).
/// @param mode @ref VDP2_CRAM_MODE_0, @ref VDP2_CRAM_MODE_1 or @ref VDP2_CRAM_MODE_2.
///
/// ### Example
/// @code{.c}
/// vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
/// @endcode
extern void vdp2_cram_mode_set(vdp2_cram_mode_t mode);
/// @brief Sets the CRAM offset field for a given scroll screen in CRAOFA or CRAOFB.
/// @chip VDP2 (CRAOFA and CRAOFB registers, via shadow_regs).
/// @param scroll_screen The scroll screen whose CRAM offset field to set.
/// @param cram A CRAM byte address; shifted right by 9 (modes 0/1) or 10 (mode 2) and masked to 3 bits.
///
/// ### Example
/// @code{.c}
/// vdp2_cram_offset_set(VDP2_SCRN_NBG0, VDP2_CRAM_ADDR(0));
/// @endcode
extern void vdp2_cram_offset_set(vdp2_scrn_t scroll_screen, vdp2_cram_t cram);

__END_DECLS

#endif /* !_JANUS_VDP2_CRAM_H_ */
