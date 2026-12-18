/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP2_SPRITE_H_
#define _JANUS_VDP2_SPRITE_H_

/// @file
/// @brief Declares VDP2 sprite type bit-field masks, packed struct types, and color calculation
/// functions.

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @brief Mask for the 2-bit priority field in sprite type 0.
#define VDP2_SRPITE_TYPE_0_PR_MASK  ((1 << 2) - 1)
/// @brief Mask for the 3-bit color calculation ratio field in sprite type 0.
#define VDP2_SPRITE_TYPE_0_CC_MASK  ((1 << 3) - 1)
/// @brief Mask for the 11-bit dot color data field in sprite type 0.
#define VDP2_SPRITE_TYPE_0_DC_MASK  ((1 << 11) - 1)

/// @brief Mask for the 3-bit priority field in sprite type 1.
#define VDP2_SRPITE_TYPE_1_PR_MASK  ((1 << 3) - 1)
/// @brief Mask for the 2-bit color calculation ratio field in sprite type 1.
#define VDP2_SPRITE_TYPE_1_CC_MASK  ((1 << 2) - 1)
/// @brief Mask for the 11-bit dot color data field in sprite type 1.
#define VDP2_SPRITE_TYPE_1_DC_MASK  ((1 << 11) - 1)

/// @brief Mask for the 1-bit shadow (or sprite window) field in sprite type 2.
#define VDP2_SRPITE_TYPE_2_SDW_MASK ((1 << 1) - 1)
/// @brief Mask for the 1-bit priority field in sprite type 2.
#define VDP2_SRPITE_TYPE_2_PR_MASK  ((1 << 1) - 1)
/// @brief Mask for the 3-bit color calculation ratio field in sprite type 2.
#define VDP2_SPRITE_TYPE_2_CC_MASK  ((1 << 3) - 1)
/// @brief Mask for the 11-bit dot color data field in sprite type 2.
#define VDP2_SPRITE_TYPE_2_DC_MASK  ((1 << 11) - 1)

/// @brief Mask for the 1-bit shadow (or sprite window) field in sprite type 3.
#define VDP2_SRPITE_TYPE_3_SDW_MASK ((1 << 1) - 1)
/// @brief Mask for the 2-bit priority field in sprite type 3.
#define VDP2_SRPITE_TYPE_3_PR_MASK  ((1 << 2) - 1)
/// @brief Mask for the 2-bit color calculation ratio field in sprite type 3.
#define VDP2_SPRITE_TYPE_3_CC_MASK  ((1 << 2) - 1)
/// @brief Mask for the 11-bit dot color data field in sprite type 3.
#define VDP2_SPRITE_TYPE_3_DC_MASK  ((1 << 11) - 1)

/// @brief Mask for the 1-bit shadow (or sprite window) field in sprite type 4.
#define VDP2_SRPITE_TYPE_4_SDW_MASK ((1 << 1) - 1)
/// @brief Mask for the 2-bit priority field in sprite type 4.
#define VDP2_SRPITE_TYPE_4_PR_MASK  ((1 << 2) - 1)
/// @brief Mask for the 3-bit color calculation ratio field in sprite type 4.
#define VDP2_SPRITE_TYPE_4_CC_MASK  ((1 << 3) - 1)
/// @brief Mask for the 10-bit dot color data field in sprite type 4.
#define VDP2_SPRITE_TYPE_4_DC_MASK  ((1 << 10) - 1)

/// @brief Mask for the 1-bit shadow (or sprite window) field in sprite type 5.
#define VDP2_SRPITE_TYPE_5_SDW_MASK ((1 << 1) - 1)
/// @brief Mask for the 3-bit priority field in sprite type 5.
#define VDP2_SRPITE_TYPE_5_PR_MASK  ((1 << 3) - 1)
/// @brief Mask for the 1-bit color calculation ratio field in sprite type 5.
#define VDP2_SPRITE_TYPE_5_CC_MASK  ((1 << 1) - 1)
/// @brief Mask for the 11-bit dot color data field in sprite type 5.
#define VDP2_SPRITE_TYPE_5_DC_MASK  ((1 << 11) - 1)

/// @brief Mask for the 1-bit shadow (or sprite window) field in sprite type 6.
#define VDP2_SRPITE_TYPE_6_SDW_MASK ((1 << 1) - 1)
/// @brief Mask for the 3-bit priority field in sprite type 6.
#define VDP2_SRPITE_TYPE_6_PR_MASK  ((1 << 3) - 1)
/// @brief Mask for the 2-bit color calculation ratio field in sprite type 6.
#define VDP2_SPRITE_TYPE_6_CC_MASK  ((1 << 2) - 1)
/// @brief Mask for the 10-bit dot color data field in sprite type 6.
#define VDP2_SPRITE_TYPE_6_DC_MASK  ((1 << 10) - 1)

/// @brief Mask for the 1-bit shadow (or sprite window) field in sprite type 7.
#define VDP2_SRPITE_TYPE_7_SDW_MASK ((1 << 1) - 1)
/// @brief Mask for the 3-bit priority field in sprite type 7.
#define VDP2_SRPITE_TYPE_7_PR_MASK  ((1 << 3) - 1)
/// @brief Mask for the 3-bit color calculation ratio field in sprite type 7.
#define VDP2_SPRITE_TYPE_7_CC_MASK  ((1 << 3) - 1)
/// @brief Bit mask ((1 << 9) - 1) for the dc field of sprite type 7.
#define VDP2_SPRITE_TYPE_7_DC_MASK  ((1 << 9) - 1)

/// @brief Bit mask ((1 << 1) - 1) for the pr field of sprite type 8.
#define VDP2_SRPITE_TYPE_8_PR_MASK  ((1 << 1) - 1)
/// @brief Bit mask ((1 << 7) - 1) for the dc field of sprite type 8.
#define VDP2_SPRITE_TYPE_8_DC_MASK  ((1 << 7) - 1)

/// @brief Bit mask ((1 << 1) - 1) for the pr field of sprite type 9.
#define VDP2_SRPITE_TYPE_9_PR_MASK  ((1 << 1) - 1)
/// @brief Bit mask ((1 << 1) - 1) for the cc field of sprite type 9.
#define VDP2_SRPITE_TYPE_9_CC_MASK  ((1 << 1) - 1)
/// @brief Bit mask ((1 << 6) - 1) for the dc field of sprite type 9.
#define VDP2_SPRITE_TYPE_9_DC_MASK  ((1 << 6) - 1)

/// @brief Bit mask ((1 << 2) - 1) for the pr field of sprite type A.
#define VDP2_SRPITE_TYPE_A_PR_MASK  ((1 << 2) - 1)
/// @brief Bit mask ((1 << 6) - 1) for the dc field of sprite type A.
#define VDP2_SPRITE_TYPE_A_DC_MASK  ((1 << 6) - 1)

/// @brief Bit mask ((1 << 2) - 1) for the cc field of sprite type B.
#define VDP2_SRPITE_TYPE_B_CC_MASK  ((1 << 2) - 1)
/// @brief Bit mask ((1 << 6) - 1) for the dc field of sprite type B.
#define VDP2_SPRITE_TYPE_B_DC_MASK  ((1 << 6) - 1)

/// @brief Bit mask ((1 << 1) - 1) for the sp field of sprite type C.
#define VDP2_SRPITE_TYPE_C_SP_MASK  ((1 << 1) - 1)
/// @brief Bit mask ((1 << 7) - 1) for the dc field of sprite type C.
#define VDP2_SPRITE_TYPE_C_DC_MASK  ((1 << 7) - 1)

/// @brief Bit mask ((1 << 1) - 1) for the sp field of sprite type D.
#define VDP2_SRPITE_TYPE_D_SP_MASK  ((1 << 1) - 1)
/// @brief Bit mask ((1 << 1) - 1) for the sc field of sprite type D.
#define VDP2_SRPITE_TYPE_D_SC_MASK  ((1 << 1) - 1)
/// @brief Bit mask ((1 << 6) - 1) for the dc field of sprite type D.
#define VDP2_SPRITE_TYPE_D_DC_MASK  ((1 << 6) - 1)

/// @brief Bit mask ((1 << 2) - 1) for the sp field of sprite type E.
#define VDP2_SRPITE_TYPE_E_SP_MASK  ((1 << 2) - 1)
/// @brief Bit mask ((1 << 6) - 1) for the dc field of sprite type E.
#define VDP2_SPRITE_TYPE_E_DC_MASK  ((1 << 6) - 1)

/// @brief Bit mask ((1 << 2) - 1) for the sc field of sprite type F.
#define VDP2_SRPITE_TYPE_F_SC_MASK  ((1 << 2) - 1)
/// @brief Bit mask ((1 << 6) - 1) for the dc field of sprite type F.
#define VDP2_SPRITE_TYPE_F_DC_MASK  ((1 << 6) - 1)

/// @brief A 32-bit sprite register value.
typedef uint32_t vdp2_sprite_register_t;
/// @brief A 32-bit sprite type value.
typedef uint32_t vdp2_sprite_type_t;

/// @brief Packed layout of a sprite type 0 entry: pr, cc, dc fields.
typedef struct vdp2_sprite_type_0 {
    /// @brief Priority bits, 2 bits wide.
    unsigned int pr:2;  /* Bit 15 */ /* Priority bit(s) */
    /// @brief Color calculation ratio bits, 3 bits wide.
    unsigned int cc:3;  /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits, 11 bits wide.
    unsigned int dc:11; /* Dot color data bits */
} __packed vdp2_sprite_type_0_t;

/// @brief Packed layout of a sprite type 1 entry: pr, cc, dc fields.
typedef struct vdp2_sprite_type_1 {
    /// @brief Priority bits, 3 bits wide.
    unsigned int pr:3;  /* Priority bit(s) */
    /// @brief Color calculation ratio bits, 2 bits wide.
    unsigned int cc:2;  /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits, 11 bits wide.
    unsigned int dc:11; /* Dot color data bits */
} __packed vdp2_sprite_type_1_t;

/// @brief Packed layout of a sprite type 2 entry: sdw, pr, cc, dc fields.
typedef struct vdp2_sprite_type_2 {
    /// @brief Shadow (or sprite window) bit.
    unsigned int sdw:1; /* Shadow (or sprite window) bit */
    /// @brief Priority bit(s).
    unsigned int pr:1;  /* Priority bit(s) */
    /// @brief Color calculation ratio bit(s).
    unsigned int cc:3;  /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits.
    unsigned int dc:11; /* Dot color data bits */
} __packed vdp2_sprite_type_2_t;

/// @brief Sprite type 3 word layout.
typedef struct vdp2_sprite_type_3 {
    /// @brief Shadow (or sprite window) bit.
    unsigned int sdw:1; /* Shadow (or sprite window) bit */
    /// @brief Priority bit(s).
    unsigned int pr:2;  /* Priority bit(s) */
    /// @brief Color calculation ratio bit(s).
    unsigned int cc:2;  /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits.
    unsigned int dc:11; /* Dot color data bits */
} __packed vdp2_sprite_type_3_t;

/// @brief Sprite type 4 word layout.
typedef struct vdp2_sprite_type_4 {
    /// @brief Shadow (or sprite window) bit.
    unsigned int sdw:1; /* Shadow (or sprite window) bit */
    /// @brief Priority bit(s).
    unsigned int pr:2;  /* Priority bit(s) */
    /// @brief Color calculation ratio bit(s).
    unsigned int cc:3;  /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits.
    unsigned int dc:10; /* Dot color data bits */
} __packed vdp2_sprite_type_4_t;

/// @brief Sprite type 5 word layout.
typedef struct vdp2_sprite_type_5 {
    /// @brief Shadow (or sprite window) bit.
    unsigned int sdw:1; /* Shadow (or sprite window) bit */
    /// @brief Priority bit(s).
    unsigned int pr:3;  /* Priority bit(s) */
    /// @brief Color calculation ratio bit(s).
    unsigned int cc:1;  /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits.
    unsigned int dc:11; /* Dot color data bits */
} __packed vdp2_sprite_type_5_t;

/// @brief Sprite type 6 word layout.
typedef struct vdp2_sprite_type_6 {
    /// @brief Shadow (or sprite window) bit.
    unsigned int sdw:1; /* Shadow (or sprite window) bit */
    /// @brief Priority bit(s).
    unsigned int pr:3;  /* Priority bit(s) */
    /// @brief Color calculation ratio bit(s).
    unsigned int cc:2;  /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits.
    unsigned int dc:10; /* Dot color data bits */
} __packed vdp2_sprite_type_6_t;

/// @brief Sprite type 7 word layout.
typedef struct vdp2_sprite_type_7 {
    /// @brief Shadow (or sprite window) bit.
    unsigned int sdw:1; /* Shadow (or sprite window) bit */
    /// @brief Priority bit(s).
    unsigned int pr:3;  /* Priority bit(s) */
    /// @brief Color calculation ratio bit(s).
    unsigned int cc:3;  /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits.
    unsigned int dc:9;  /* Dot color data bits */
} __packed vdp2_sprite_type_7_t;

/// @brief Sprite type 8 word layout.
typedef struct vdp2_sprite_type_8 {
    /// @brief Priority bit(s), 1 bit wide.
    unsigned int pr:1; /* Priority bit(s) */
    /// @brief Dot color data bits, 7 bits wide.
    unsigned int dc:7; /* Dot color data bits */
} __packed vdp2_sprite_type_8_t;

/// @brief Sprite pixel format type 9: 1 priority bit, 1 colour calculation bit, 6 dot colour data bits.
typedef struct vdp2_sprite_type_9 {
    /// @brief Priority bit(s), 1 bit wide.
    unsigned int pr:1; /* Priority bit(s) */
    /// @brief Color calculation ratio bit(s), 1 bit wide.
    unsigned int cc:1; /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits, 6 bits wide.
    unsigned int dc:6; /* Dot color data bits */
} __packed vdp2_sprite_type_9_t;

/// @brief Sprite pixel format type A: 2 priority bits, 6 dot colour data bits, no colour calculation
/// bits.
typedef struct vdp2_sprite_type_a {
    /// @brief Priority bit(s), 2 bits wide.
    unsigned int pr:2; /* Priority bit(s) */
    /// @brief Dot color data bits, 6 bits wide.
    unsigned int dc:6; /* Dot color data bits */
} __packed vdp2_sprite_type_a_t;

/// @brief Sprite pixel format type B: 2 colour calculation bits, 6 dot colour data bits, no priority
/// bits.
typedef struct vdp2_sprite_type_b {
    /// @brief Color calculation ratio bit(s), 2 bits wide.
    unsigned int cc:2; /* Color calculation ratio bit(s) */
    /// @brief Dot color data bits, 6 bits wide.
    unsigned int dc:6; /* Dot color data bits */
} __packed vdp2_sprite_type_b_t;

/// @brief Sprite pixel format type C: 1 shared priority/CRAM-address bit, 7 dot colour data bits.
typedef struct vdp2_sprite_type_c {
    /// @brief Priority, CRAM addr. shared bit(s), 1 bit wide.
    unsigned int sp:1; /* Priority, CRAM addr. shared bit(s) */
    /// @brief Dot color data bits, 7 bits wide.
    unsigned int dc:7; /* Dot color data bits */
} __packed vdp2_sprite_type_c_t;

/// @brief Sprite pixel format type D: shared priority and colour-calculation bits, 6 dot colour data
/// bits.
typedef struct vdp2_sprite_type_d {
    /// @brief Priority, CRAM addr. shared bit(s), 1 bit wide.
    unsigned int sp:1; /* Priority, CRAM addr. shared bit(s) */
    /// @brief Color calculation ratio, CRAM addr. shared bit(s), 1 bit wide.
    unsigned int sc:1; /* Color calculation ratio, CRAM addr. shared
                        * bit(s) */
    /// @brief Dot color data bits, 6 bits wide.
    unsigned int dc:6; /* Dot color data bits */
} __packed vdp2_sprite_type_d_t;

/// @brief Sprite pixel format type E: 2 shared priority/CRAM-address bits, 6 dot colour data bits.
typedef struct vdp2_sprite_type_e {
    /// @brief Priority, CRAM addr. shared bit(s), 2 bits wide.
    unsigned int sp:2; /* Priority, CRAM addr. shared bit(s) */
    /// @brief Dot color data bits, 6 bits wide.
    unsigned int dc:6; /* Dot color data bits */
} __packed vdp2_sprite_type_e_t;

/// @brief Sprite pixel format type F: 2 shared colour-calculation/CRAM-address bits, 6 dot colour data
/// bits.
typedef struct vdp2_sprite_type_f {
    /// @brief Color calculation ratio, CRAM addr. shared bit(s), 2 bits wide.
    unsigned int sc:2; /* Color calculation ratio, CRAM addr. shared
                        * bit(s) */
    /// @brief Dot color data bits, 6 bits wide.
    unsigned int dc:6; /* Dot color data bits */
} __packed vdp2_sprite_type_f_t;

/// @brief Sets the 3-bit priority for one of the eight sprite registers in PRISA to PRISD.
/// @chip VDP2 (PRISA, PRISB, PRISC, PRISD)
/// @param sprite_register Sprite register 0 to 7.
/// @param priority Priority value; masked to 3 bits (0 to 7).
///
/// ### Example
/// @code{.c}
/// vdp2_sprite_register_t reg = 0;
/// uint8_t pri = 3;
/// vdp2_sprite_priority_set(reg, pri);
/// @endcode
extern void vdp2_sprite_priority_set(vdp2_sprite_register_t sprite_register,
  uint8_t priority);

/// Which sprite dots the colour calculation takes, SPCTL's SPCCCS (bits 13-12), against the condition
/// number SPCCN (bits 10-8), ST-058-R2 p. 205 and p. 207 (#69). The priority compared is the one the dot's
/// priority bits select (PRISA to PRISD), not the bits themselves.
typedef enum vdp2_sprite_cc_condition {
    /// Priority number <= the condition number.
    VDP2_SPRITE_CC_PRIORITY_LE = 0,
    /// Priority number == the condition number.
    VDP2_SPRITE_CC_PRIORITY_EQ = 1,
    /// Priority number >= the condition number.
    VDP2_SPRITE_CC_PRIORITY_GE = 2,
    /// The colour data's MSB is 1; an RGB dot always is. The condition number is ignored.
    VDP2_SPRITE_CC_MSB         = 3
} vdp2_sprite_cc_condition_t;

// The ratio (0 to 31) of sprite colour calculation ratio register 0 to 7 (CCRSA to CCRSD, p. 210), which a
// dot's colour calculation bits select (vdp2_scrn_cc.c); the condition and its number.
/// @brief Sets one of the sprite's eight colour calculation ratio registers (CCRSA to CCRSD).
/// @chip VDP2 (CCRSA, CCRSB, CCRSC, CCRSD)
/// @param sprite_register Sprite register 0 to 7.
/// @param ratio Ratio value 0 to 31.
///
/// ### Example
/// @code{.c}
/// vdp2_sprite_register_t reg = 0;
/// uint8_t ratio = 16;
/// vdp2_sprite_cc_ratio_set(reg, ratio);
/// @endcode
extern void vdp2_sprite_cc_ratio_set(vdp2_sprite_register_t sprite_register,
  uint8_t ratio);
/// @brief Sets the sprite colour calculation condition and number in SPCTL.
/// @chip VDP2 (SPCTL, SPCCCS bits 13-12, SPCCN bits 10-8)
/// @param condition Comparison mode: PRIORITY_LE, PRIORITY_EQ, PRIORITY_GE, or MSB.
/// @param number Condition number 0 to 7; ignored when condition is VDP2_SPRITE_CC_MSB.
///
/// ### Example
/// @code{.c}
/// vdp2_sprite_cc_condition_t cond = VDP2_SPRITE_CC_PRIORITY_LE;
/// uint8_t num = 3;
/// vdp2_sprite_cc_condition_set(cond, num);
/// @endcode
extern void vdp2_sprite_cc_condition_set(vdp2_sprite_cc_condition_t condition,
  uint8_t number);

__END_DECLS

#endif /* !_JANUS_VDP2_SPRITE_H_ */
