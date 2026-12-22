/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <string.h>

#include <vdp1/env.h>
#include <vdp1/map.h>
#include <vdp1/cmdt.h>

#include <vdp2/tvmd.h>

#include "vdp-internal.h"

/* VDP2 TVMD's HRESO, bits 2-0 (ST-058-R2, TVMD, p. 17): 4 and up are the
 * exclusive monitor's modes, and bit 0 picks 352 or 704 dots over 320 or 640 */
#define TVMD_HRESO_MASK      0x0007
#define TVMD_HRESO_EXCLUSIVE 0x0004
#define TVMD_HRESO_352       0x0001

/* The VDP1's screen on the exclusive monitor, HDTV in TVMR (ST-013-R3,
 * Table 4.2, p. 37): 320x240 (31KC) or 352x240 (HDTV) */
#define EXCLUSIVE_WIDTH_320  320
#define EXCLUSIVE_WIDTH_352  352
#define EXCLUSIVE_HEIGHT     240

/* The vertices the clipping and local coordinate commands take (ST-013-R3, their CMDXA to CMDYC) and CMDCTRL's end bit,
 * bit 15 (p. 72) */
#define CMDT_VTX_A  0
#define CMDT_VTX_C  2
#define CMDCTRL_END 0x8000

static vdp1_env_t _default_env = {
    .erase_color     = RGB1555_INITIALIZER(0, 0, 0, 0),
    .erase_points[0] = INT16_VEC2_INITIALIZER(0, 0),
    .erase_points[1] = INT16_VEC2_INITIALIZER(0, 0),
    .bpp             = VDP1_ENV_BPP_16,
    .rotation        = VDP1_ENV_ROTATION_0,
    .color_mode      = VDP1_ENV_COLOR_MODE_RGB_PALETTE,
    .sprite_type     = 0
};

static vdp1_env_t _current_env;

static inline void __always_inline _env_current_update(const vdp1_env_t *env);

static void _env_default_erase_update(void);

void
__vdp1_env_init(void)
{
    _state_vdp1()->current_env = &_current_env;

    _env_current_update(&_default_env);

    vdp1_env_stop();
    vdp1_env_default_set();
}

void
vdp1_env_default_init(vdp1_env_t *env)
{
    assert(env != NULL);

    _env_default_erase_update();

    (void)memcpy(env, &_default_env, sizeof(vdp1_env_t));
}

void
vdp1_env_default_set(void)
{
    _env_default_erase_update();

    vdp1_env_set(&_default_env);
}

const vdp1_env_t *
vdp1_env_get(void)
{
    return &_current_env;
}

void
vdp1_env_set(const vdp1_env_t *env)
{
    assert(env != NULL);

    _env_current_update(env);

    /* Always clear TVM and VBE bits */
    _state_vdp1()->shadow_ioregs.tvmr = (env->hdtv) ? (0x4) : ((env->rotation << 1) | env->bpp);

    _state_vdp1()->shadow_ioregs.ewdr = env->erase_color.raw;

    uint16_t x1;
    x1 = env->erase_points[0].x >> 3;
    /* Add 1 to compensate for the hardware substracting one after
     * shifting to the left by 3 */
    uint16_t x3;
    x3 = (env->erase_points[1].x + 1) >> 3;

    uint16_t y1;
    y1 = env->erase_points[0].y;
    uint16_t y3;
    y3 = env->erase_points[1].y;

    if (env->bpp == VDP1_ENV_BPP_8) {
        x1 >>= 1;
        x3 >>= 1;
    }

    if ((_state_vdp2()->shadow_regs.tvmd & 0xC0) == 0xC0) {
        y1 >>= 1;
        y3 >>= 1;
    }

    _state_vdp1()->shadow_ioregs.ewlr = (x1 << 9) | y1;
    _state_vdp1()->shadow_ioregs.ewrr = (x3 << 9) | y3;

    const uint16_t spclmd = env->color_mode << 5;

    _state_vdp2()->shadow_regs.spctl &= 0xFFC0;

    if ((env->sprite_type < 0x8) && (env->bpp == VDP1_ENV_BPP_16)) {
        /* Disable sprite window (SPWINEN) when SPCLMD bit is set */
        _state_vdp2()->shadow_regs.spctl &= ~(spclmd >> 1);
        _state_vdp2()->shadow_regs.spctl |= spclmd;
    }

    /* Types 0x0 to 0x7 are for low resolution (320 or 352), and types 0x8
     * to 0xF are for high resolution (640 or 704).
     *
     * The frame buffer bit-depth are 16-bits and 8-bits, respectively */
    uint8_t sprite_type;
    sprite_type = env->sprite_type;

    if ((sprite_type < 0x8) && (env->bpp == VDP1_ENV_BPP_8)) {
        sprite_type += 8;
    }

    _state_vdp2()->shadow_regs.spctl |= sprite_type & 0x000F;

    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    vdp1_ioregs->tvmr = _state_vdp1()->shadow_ioregs.tvmr;
    vdp1_ioregs->ewdr = _state_vdp1()->shadow_ioregs.ewdr;
    vdp1_ioregs->ewlr = _state_vdp1()->shadow_ioregs.ewlr;
    vdp1_ioregs->ewrr = _state_vdp1()->shadow_ioregs.ewrr;
}

void
vdp1_env_stop(void)
{
    (void)memset(_state_vdp1()->shadow_ioregs.buffer, 0x00,
      sizeof(vdp1_ioregs_t));

    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    vdp1_ioregs->tvmr = 0x0000;
    vdp1_ioregs->ptmr = 0x0000;
    vdp1_ioregs->fbcr = 0x0000;
    vdp1_ioregs->tvmr = 0x0000;
}

void
vdp1_env_preamble_populate(vdp1_cmdt_t *cmdts, const vdp1_env_coords_t *env_coords)
{
    assert(cmdts != NULL);

    /* Every word of the four tables, not only each one's command and
     * vertices: the command helpers keep CTRL's other bits, and the rest of
     * the table is what the memory held. A heap block that was used before
     * leaves CTRL's jump bits (14-12) and CMDLINK there, which send the VDP1
     * to another table or skip one (ST-013-R3, CMDCTRL's jump mode, p. 72,
     * and CMDLINK, p. 78). draw_list's tables come from malloc (#356).
     * Written once each, as whole tables whose other words are 0: until
     * 21-12-2026 a memset cleared them and the helpers read and wrote CTRL
     * again (#931) */
    cmdts[0] = (vdp1_cmdt_t) {
        .cmd_ctrl     = VDP1_CMDT_SYSTEM_CLIP_COORD,
        .cmd_vertices = { [CMDT_VTX_C] = env_coords->system_clip }
    };
    cmdts[1] = (vdp1_cmdt_t) {
        .cmd_ctrl     = VDP1_CMDT_USER_CLIP_COORD,
        .cmd_vertices = { [CMDT_VTX_A] = env_coords->user_clip_ul, [CMDT_VTX_C] = env_coords->user_clip_lr }
    };
    cmdts[2] = (vdp1_cmdt_t) {
        .cmd_ctrl     = VDP1_CMDT_LOCAL_COORD,
        .cmd_vertices = { [CMDT_VTX_A] = env_coords->local }
    };
    cmdts[3] = (vdp1_cmdt_t) {
        .cmd_ctrl     = CMDCTRL_END
    };
}

static inline void __always_inline
_env_current_update(const vdp1_env_t *env)
{
    assert(env != NULL);

    (void)memcpy(&_current_env, env, sizeof(vdp1_env_t));
}

static void
_env_default_erase_update(void)
{
    const uint16_t hreso = _state_vdp2()->shadow_regs.tvmd & TVMD_HRESO_MASK;

    if (hreso >= TVMD_HRESO_EXCLUSIVE) {
        /* The exclusive monitor: the VDP2 shows 480 lines and up to 704 dots,
         * but the VDP1 draws its own screen, HDTV in TVMR (#384). With the
         * VDP2's size, EWRR's X3 was 80 or 88 at 640 and 704 dots, which the
         * table on p. 48 prohibits past 64 with 16 bits a dot, and Y3 480,
         * past the frame buffer's 256 lines. The area is the VDP1 screen's,
         * up to its last dot: EWRR holds the lower-right coordinate (p. 47) */
        _default_env.hdtv = VDP1_ENV_HDTV_ON;
        _default_env.erase_points[1].x =
          (((hreso & TVMD_HRESO_352) != 0) ? EXCLUSIVE_WIDTH_352 : EXCLUSIVE_WIDTH_320) - 1;
        _default_env.erase_points[1].y = EXCLUSIVE_HEIGHT - 1;

        return;
    }

    /* If the system is PAL, or if there is a resolution change, update the
     * resolution */

    const uint16_t width = _state_vdp2()->tv.resolution.x;
    const uint16_t height = _state_vdp2()->tv.resolution.y;

    _default_env.hdtv = VDP1_ENV_HDTV_OFF;
    //? libyaul's area, kept so these modes' registers don't change (#384): Y3 is the display's height, one line
    //? past its last (Table 1.2, p. 14, gives 0 to 223 at 224 lines), where X3 stops at the last dot.
    //? 640 and 704 dots with the default 16 bits a dot give X3 80 and 88 too, which p. 48 prohibits; those
    //? modes take the 8-bit frame buffer (Table 4.2), which the default doesn't set.
    _default_env.erase_points[1].x = width;
    _default_env.erase_points[1].y = height;
}

const vdp1_ioregs_t *
vdp1_env_regs_get(void)
{
    return &_state_vdp1()->shadow_ioregs;
}
