/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_VDP1_ENV_H_
#define _JANUS_VDP1_ENV_H_

/// @file
/// @brief VDP1 environment: the draw-environment settings (bpp, rotation, HDTV, color mode, erase color
/// and
/// points), the coordinate set used to build the command preamble, and the functions that initialize
/// and
/// apply them.

#include <stdint.h>
#include <stdbool.h>

#include <vdp1/cmdt.h>
#include <vdp1/map.h>

#include <gamemath/color.h>
#include <gamemath/int16.h>

__BEGIN_DECLS

/// @defgroup VDP1_ENV_DEFINES VDP1 environment: definitions
/// @defgroup VDP1_ENV_STRUCTURES VDP1 environment: structures
/// @defgroup VDP1_ENV_FUNCTIONS VDP1 environment: functions

/// @addtogroup VDP1_ENV_DEFINES
/// @{

/// @brief Number of CMDTs in the preamble: the minimum array size for preamble_populate.
#define VDP1_ENV_CMDT_PREAMBLE_COUNT (4)

/// @}

/// @brief The VDP1 environment's rotation setting.
typedef enum vdp1_env_rotation {
    /// @brief No rotation (value 0); the default environment uses this.
    VDP1_ENV_ROTATION_0  = 0,
    /// @brief 90-degree rotation (value 1).
    VDP1_ENV_ROTATION_90 = 1
} vdp1_env_rotation_t;

/// @brief The VDP1 environment's bits-per-pixel setting.
typedef enum vdp1_env_bpp {
    /// @brief 16 bits per pixel (value 0); the default environment uses this.
    VDP1_ENV_BPP_16 = 0,
    /// @brief 8 bits per pixel (value 1).
    VDP1_ENV_BPP_8  = 1
} vdp1_env_bpp_t;

/// @brief The VDP1 environment's HDTV setting.
typedef enum vdp1_env_hdtv {
    /// @brief HDTV off (value 0); the default environment uses this.
    VDP1_ENV_HDTV_OFF = 0,
    /// @brief HDTV on (value 1).
    VDP1_ENV_HDTV_ON  = 1
} vdp1_env_hdtv_t;

/// @brief The VDP1 environment's color mode setting.
typedef enum vdp1_env_color_mode {
    /// @brief Palette color mode (value 0).
    VDP1_ENV_COLOR_MODE_PALETTE     = 0,
    /// @brief RGB palette color mode (value 1); the default environment uses this.
    VDP1_ENV_COLOR_MODE_RGB_PALETTE = 1
} vdp1_env_color_mode_t;

/// @addtogroup VDP1_ENV_STRUCTURES
/// @{

/// @brief VDP1 environment: bpp, rotation, HDTV, color mode, sprite type,
/// erase color and erase points.
typedef struct vdp1_env {
    unsigned int :8;

    struct {
        unsigned int :1;
        /// @brief Bits per pixel: VDP1_ENV_BPP_16 or VDP1_ENV_BPP_8.
        vdp1_env_bpp_t bpp:1;
        /// @brief Rotation: VDP1_ENV_ROTATION_0 or VDP1_ENV_ROTATION_90.
        vdp1_env_rotation_t rotation:1;
        /// @brief HDTV: VDP1_ENV_HDTV_OFF or VDP1_ENV_HDTV_ON.
        vdp1_env_hdtv_t hdtv:1;
        /// @brief Color mode: VDP1_ENV_COLOR_MODE_PALETTE or VDP1_ENV_COLOR_MODE_RGB_PALETTE.
        vdp1_env_color_mode_t color_mode:1;
        /// @brief The VDP2 sprite type used by the environment, a 4-bit value.
        vdp2_sprite_type_t sprite_type:4;
    } __packed;

    /// @brief The RGB555 color the environment erases with.
    rgb1555_t erase_color;

    /// @brief The two erase points, as int16_vec2_t coordinates.
    int16_vec2_t erase_points[2];
} vdp1_env_t;

/// @brief Coordinate set for the command preamble: system and user clip regions
/// and the local coordinate, each as an int16_vec2_t pair.
typedef struct {
    /// @brief The system clip region, as an int16_vec2_t pair.
    int16_vec2_t system_clip;
    /// @brief The user clip region's upper-left corner, as an int16_vec2_t pair.
    int16_vec2_t user_clip_ul;
    /// @brief The user clip region's lower-right corner, as an int16_vec2_t pair.
    int16_vec2_t user_clip_lr;
    /// @brief The local coordinate, as an int16_vec2_t pair.
    int16_vec2_t local;
} vdp1_env_coords_t;

/// @}

/// @addtogroup VDP1_ENV_FUNCTIONS
/// @{

/// @brief Copies the default VDP1 environment into a caller-provided structure.
/// @param env Pointer to a vdp1_env_t to fill with the default settings.
///
/// ### Example
/// @code{.c}
/// vdp1_env_t env;
/// vdp1_env_default_init(&env);
/// @endcode
extern void vdp1_env_default_init(vdp1_env_t *env);

/// @return Pointer to the current environment, the one last passed to vdp1_env_set.
///
/// ### Example
/// @code{.c}
/// const vdp1_env_t *env = vdp1_env_get();
/// uint8_t bpp = (env->bpp == VDP1_ENV_BPP_8) ? 8 : 16;
/// @endcode
const vdp1_env_t *vdp1_env_get(void);
/// @brief The VDP1's registers as Janus last wrote them: TVMR, EWDR, EWLR and EWRR from vdp1_env_set. They are
/// write-only (ST-013-R3, EWLR and EWRR, p. 47), so this copy is where a program reads them back; MODR, which
/// the CPU can read, shows TVMR's TVM bits from the chip itself (4.9, Mode Status Register).
/// @return Pointer to the shadowed VDP1 IO registers written by the last vdp1_env_set call.
///
/// ### Example
/// @code{.c}
/// const vdp1_ioregs_t *regs = vdp1_env_regs_get();
/// uint16_t tvmr = regs->tvmr;
/// @endcode
extern const vdp1_ioregs_t *vdp1_env_regs_get(void);
/// @brief Applies the default VDP1 environment to the hardware.
/// @chip VDP1 (TVMR, EWDR, EWLR, EWRR, through vdp1_env_set), VDP2 (SPCTL in the register shadow)
///
/// ### Example
/// @code{.c}
/// vdp1_env_default_set();
/// @endcode
extern void vdp1_env_default_set(void);
/// @param env Pointer to the environment to apply; must not be NULL.
///
/// ### Example
/// @code{.c}
/// vdp1_env_t env;
/// vdp1_env_default_init(&env);
/// env.bpp = VDP1_ENV_BPP_8;
/// env.rotation = VDP1_ENV_ROTATION_90;
/// vdp1_env_set(&env);
/// @endcode
extern void vdp1_env_set(const vdp1_env_t *env);

/// @brief Stops VDP1: zeroes Janus's copy of its registers and writes 0 to TVMR, PTMR and FBCR.
/// @chip VDP1 (TVMR, PTMR, FBCR)
///
/// ### Example
/// @code{.c}
/// vdp1_env_stop();
/// @endcode
extern void vdp1_env_stop(void);

/// @param cmdts Pointer to an array of at least VDP1_ENV_CMDT_PREAMBLE_COUNT CMDTs; zeroed then filled.
/// @param env_coords Pointer to the coordinate set used to build the clip and local preamble entries.
///
/// ### Example
/// @code{.c}
/// vdp1_cmdt_t cmdts[VDP1_ENV_CMDT_PREAMBLE_COUNT];
/// const vdp1_env_coords_t coords = {
/// 	.system_clip = INT16_VEC2_INITIALIZER(319, 223), .user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
/// 	.user_clip_lr = INT16_VEC2_INITIALIZER(319, 223), .local = INT16_VEC2_INITIALIZER(160, 112)
/// };
/// vdp1_env_preamble_populate(cmdts, &coords); // a 320 by 224 screen, its origin in the middle
/// @endcode
extern void vdp1_env_preamble_populate(vdp1_cmdt_t *cmdts,
  const vdp1_env_coords_t *env_coords);

/// @}

__END_DECLS

#endif /* !_JANUS_VDP1_ENV_H_ */
