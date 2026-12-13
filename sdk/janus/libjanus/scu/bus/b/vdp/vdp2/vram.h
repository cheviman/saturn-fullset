/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_VRAM_H_
#define _JANUS_VDP2_VRAM_H_

/// @file
/// @brief VDP2 VRAM layout, bank partitioning, access-timing control and per-bank CYCP settings.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdint.h>
#include <stdbool.h>

#include <vdp2/access.h>
#include <vdp2/map.h>

__BEGIN_DECLS

/*-
 *           4 Mbit
 * 0x000000 +----------+
 *          |    A0    |
 * 0x020000 +----------+
 *          |    A1    |
 * 0x040000 +----------+
 *          |    B0    |
 * 0x060000 +----------+
 *          |    B1    |
 * 0x080000 +----------+
 */

/// @brief Computes the CPU address of a VDP2 VRAM location from a bank and offset.
/// @param bank Bank index shifted left 17 bits to form the address.
/// @param offset Byte offset within the bank.
#define VDP2_VRAM_ADDR(bank, offset) (0x25E00000UL + ((bank) << 17) + (offset))

/// @brief Extracts the bank index from a VDP2 VRAM address.
/// @param addr A VDP2 VRAM address.
/// @return Bits 17-19 of the address, masked to 0x0007.
#define VDP2_VRAM_BANK(addr) (((addr) >> 17) & 0x0007)

/// @brief Total VDP2 VRAM size in bytes: 0x00080000 (512 KiB).
#define VDP2_VRAM_SIZE (0x00080000UL)

/* 4 Mbit 2-split VRAM bank size */
/// @brief VRAM bank size when the memory is split into two halves: VDP2_VRAM_SIZE / 2.
#define VDP2_VRAM_BSIZE_2 (VDP2_VRAM_SIZE / 2)

/* 4 Mbit 4-split VRAM bank size */
/// @brief VRAM bank size when the memory is split into four quarters: VDP2_VRAM_SIZE / 4.
#define VDP2_VRAM_BSIZE_4 (VDP2_VRAM_SIZE / 4)

/// @brief Identifies one of the four VDP2 VRAM banks: A0, A1, B0, B1.
typedef enum vdp2_vram_bank {
    /// @brief VRAM bank A0, the first bank at CPU address 0x25E00000.
    VDP2_VRAM_BANK_A0,
    /// @brief VRAM bank A1, the second bank at CPU address 0x25E20000.
    VDP2_VRAM_BANK_A1,
    /// @brief VRAM bank B0, the third bank at CPU address 0x25E40000.
    VDP2_VRAM_BANK_B0,
    /// @brief VRAM bank B1, the fourth bank at CPU address 0x25E60000.
    VDP2_VRAM_BANK_B1
} vdp2_vram_bank_t;

/// @brief VRAM bank partition mode: which banks are split into two.
typedef enum vdp2_vram_mode {
    /// @brief No partition; VRAM-A is not split into two banks (value 0x00).
    VDP2_VRAM_CTL_MODE_NO_PART_BANK_A = 0x00,
    /// @brief No partition; VRAM-B is not split into two banks (value 0x00).
    VDP2_VRAM_CTL_MODE_NO_PART_BANK_B = 0x00,
    /// Partition VRAM-A into two banks
    VDP2_VRAM_CTL_MODE_PART_BANK_A    = 0x01,
    /// Partition VRAM-B into two banks
    VDP2_VRAM_CTL_MODE_PART_BANK_B    = 0x02,
    /// @brief VRAM-A and VRAM-B each split in two banks (value 0x03).
    VDP2_VRAM_CTL_MODE_PART_BANK_BOTH = 0x03
} vdp2_vram_ctl_mode_t;

/// @brief Selects whether the coefficient table is stored in VRAM or CRAM.
typedef enum vdp2_vram_ctl_coeff_table {
    /// Store coefficient table in VRAM.
    VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
    /// Store coefficient table in CRAM.
    VDP2_VRAM_CTL_COEFF_TABLE_CRAM
} vdp2_vram_ctl_coeff_table_t;

/// @brief Declares the data type stored in a VRAM bank for access-timing purposes.
typedef enum vdp2_vram_usage_type {
    /// @brief No data type assigned to the bank.
    VDP2_VRAM_USAGE_TYPE_NONE,
    /// @brief Bank holds a coefficient table.
    VDP2_VRAM_USAGE_TYPE_COEFF_TBL,
    /// @brief Bank holds pattern name data (PND).
    VDP2_VRAM_USAGE_TYPE_PND,
    /// @brief Bank holds cell pattern data or bit-map pattern data (CPD/BPD).
    VDP2_VRAM_USAGE_TYPE_CPD_BPD
} __packed vdp2_vram_usage_type_t;

/// @brief Per-bank usage types for all four VRAM banks (A0, A1, B0, B1).
typedef struct vdp2_vram_usage {
    /// @brief Usage type for VRAM bank A0.
    vdp2_vram_usage_type_t a0;
    /// @brief Usage type for VRAM bank A1.
    vdp2_vram_usage_type_t a1;
    /// @brief Usage type for VRAM bank B0.
    vdp2_vram_usage_type_t b0;
    /// @brief Usage type for VRAM bank B1.
    vdp2_vram_usage_type_t b1;
} __packed __aligned(4) vdp2_vram_usage_t;

static_assert(sizeof(vdp2_vram_usage_t) == 4);

/// @brief VDP2 VRAM control settings: coefficient table location and bank partition mode.
typedef struct vdp2_vram_ctl {
    /// Coefficient table.
    vdp2_vram_ctl_coeff_table_t coeff_table;
    /// VRAM mode bank partitions.
    vdp2_vram_ctl_mode_t vram_mode;
} __aligned(4) vdp2_vram_ctl_t;

/* The access commands (VDP2_VRAM_CYCP_*) are in <vdp2/access.h>, with the rules of the timings (#531). */

/// @brief Per-bank CYCP access-timing pattern: eight 4-bit timing slots T0-T7.
typedef struct vdp2_vram_cycp_bank {
    /*
     * General guideline for number of accesses required
     *
     *   1 - Pattern name data (1-word or 2-words)
     *   1 - 16-color character pattern or bitmapped data
     *   2 - 256-color character pattern or bitmapped data
     *   4 - 2048-color character pattern or bitmapped data
     *   4 - 32K-color character pattern or bitmapped data
     *   8 - 16M-color character pattern or bitmapped data
     *   1 - Vertical cell scroll table data
     */

    union {
        /// @brief Raw 32-bit value of the CYCP timing word.
        uint32_t raw;

        struct {
            /// @brief Timing T0's access command code (4 bits).
            unsigned int t0:4; /* Timing T0 */
            /// @brief Timing T1, 4 bits of the bank's cycle pattern word.
            unsigned int t1:4; /* Timing T1 */
            /// @brief Timing T2, 4 bits of the bank's cycle pattern word.
            unsigned int t2:4; /* Timing T2 */
            /// @brief Timing T3, 4 bits of the bank's cycle pattern word.
            unsigned int t3:4; /* Timing T3 */
            /// @brief Timing T4, 4 bits of the bank's cycle pattern word.
            unsigned int t4:4; /* Timing T4 */
            /// @brief Timing T5, 4 bits of the bank's cycle pattern word.
            unsigned int t5:4; /* Timing T5 */
            /// @brief Timing T6, 4 bits of the bank's cycle pattern word.
            unsigned int t6:4; /* Timing T6 */
            /// @brief Timing T7, 4 bits of the bank's cycle pattern word.
            unsigned int t7:4; /* Timing T7 */
        } __packed;
    };
} __packed vdp2_vram_cycp_bank_t;

/// @brief The four banks' cycle pattern words, as Janus writes them.
/// @details vdp2_vram_cycp_set takes pt[0] to pt[3] as banks A0, A1, B0 and B1.
typedef struct vdp2_vram_cycp {
    /// @brief The cycle pattern word of each bank, in the order A0, A1, B0, B1.
    vdp2_vram_cycp_bank_t pt[4];
} __packed vdp2_vram_cycp_t;

/// @brief Writes CRKTE and the VRAM mode into RAMCTL and keeps the control in the state.
/// @chip VDP2, the RAM Control Register (ramctl); vrsize is written 0x0000
/// @details The other RAMCTL bits keep their value; the control given is stored, not its address.
/// With the coefficient table in colour RAM, colour RAM mode 1 must already be set.
/// @param vram_ctl The coefficient table storage and the VRAM mode bank partitions to write.
/// @par Example
/// @code{.c}
/// vdp2_vram_ctl_t vram_ctl = {0};
/// vram_ctl.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM;
/// vram_ctl.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH;
/// vdp2_vram_control_set(&vram_ctl);
/// @endcode
extern void vdp2_vram_control_set(const vdp2_vram_ctl_t *vram_ctl);

/// @brief Sets the four 2-bit bank usage fields of the shadow RAM Control Register.
/// @chip VDP2, the shadow RAM Control Register (ramctl), bits 0 to 7
/// @details The high byte is left as it is and nothing is written to the VDP2's registers here.
/// @param vram_usage Each bank's use: a0, a1, b0 and b1, 2 bits each, from bit 0 up.
/// @par Example
/// @code{.c}
/// vdp2_vram_usage_t usage = {0};
/// usage.a1 = VDP2_VRAM_USAGE_TYPE_PND;
/// usage.b0 = VDP2_VRAM_USAGE_TYPE_CPD_BPD;
/// vdp2_vram_usage_set(&usage);
/// @endcode
extern void vdp2_vram_usage_set(const vdp2_vram_usage_t *vram_usage);

/// @brief The state's own cycle pattern words, for the caller to change.
/// @return A pointer to the four shadow cycle pattern words (cyc).
/// @par Example
/// @code{.c}
/// vdp2_vram_cycp_t *cycp = vdp2_vram_cycp_get();
/// cycp->pt[0].raw = 0x00000000;
/// @endcode
extern vdp2_vram_cycp_t *vdp2_vram_cycp_get(void);
/// @brief Writes the four banks' cycle pattern words into the state's shadow registers.
/// @chip VDP2, the shadow cycle pattern words (cyc)
/// @details Only the shadow words are changed; the low 2 bits of the bank number pick each one.
/// @param vram_cycp The four words, in the order A0, A1, B0 and B1.
/// @par Example
/// @code{.c}
/// vdp2_vram_cycp_t cycp = {0};
/// unsigned int i = 0;
/// for (; i < 4; i++) { cycp.pt[i].raw = 0x00000000; }
/// vdp2_vram_cycp_set(&cycp);
/// @endcode
extern void vdp2_vram_cycp_set(const vdp2_vram_cycp_t *vram_cycp);
/// @brief Sets the four banks' cycle pattern words in the state's shadow registers to 0xFFFFFFFF.
/// @details Reset calls it, and a program that sets its own planes calls it before dbgio starts.
/// @par Example
/// @code{.c}
/// vdp2_vram_cycp_clear();
/// @endcode
extern void vdp2_vram_cycp_clear(void);

/// @brief The state's cycle pattern word of one bank, for the caller to change.
/// @param bank Which bank; only its low 2 bits are used.
/// @return A pointer to that bank's shadow cycle pattern word (cyc).
/// @par Example
/// @code{.c}
/// vdp2_vram_cycp_bank_t *cycp_bank = vdp2_vram_cycp_bank_get(VDP2_VRAM_BANK_A0);
/// cycp_bank->raw = 0x00000000;
/// @endcode
extern vdp2_vram_cycp_bank_t *vdp2_vram_cycp_bank_get(vdp2_vram_bank_t bank);
/// @brief Writes one bank's cycle pattern word into the state's shadow registers.
/// @chip VDP2, the shadow cycle pattern word of that bank (cyc)
/// @details Only the shadow word is changed; the low 2 bits of the bank number pick it.
/// @param bank Which bank: VDP2_VRAM_BANK_A0, A1, B0 or B1.
/// @param cycp_bank The word to write; its raw field is copied.
/// @par Example
/// @code{.c}
/// vdp2_vram_cycp_bank_t cycp_bank = {0};
/// cycp_bank.raw = 0x00000000;
/// vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_bank);
/// @endcode
extern void vdp2_vram_cycp_bank_set(vdp2_vram_bank_t bank,
  const vdp2_vram_cycp_bank_t *cycp_bank);
/// @brief Sets one bank's cycle pattern word in the state's shadow registers to 0xFFFFFFFF.
/// @param bank Which bank; only its low 2 bits are used.
/// @par Example
/// @code{.c}
/// vdp2_vram_cycp_bank_clear(VDP2_VRAM_BANK_A0);
/// @endcode
extern void vdp2_vram_cycp_bank_clear(vdp2_vram_bank_t bank);

__END_DECLS

#endif /* !_JANUS_VDP2_VRAM_H_ */
