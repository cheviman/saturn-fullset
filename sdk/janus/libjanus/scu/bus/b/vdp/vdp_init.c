/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 *
 * Modified:     28-12-2026 (Sebastian Toyos: __vdp_init is weak, #1138)
 */

#include <bios.h>

#include <cpu/cache.h>
#include <cpu/dmac.h>
#include <cpu/intc.h>

#include <vdp.h>

#include <string.h>

#include "vdp-internal.h"

static void _vdp1_init(void);
static void _vdp2_init(void);

static vdp1_vram_partitions_t _vdp1_vram_partitions;

/* The start's step, __vdp_init, is weak (#1138): a program that asks for its message (sys/program.h) has
 * program_message.c's in its place, which calls this one or __vdp_init_kept */
void __vdp_init(void) __attribute__ ((weak, alias("__vdp_init_cleared")));

void
__vdp_init_cleared(void)
{
    /* Should only be internal to vdp_init.c */
    extern void __vdp_sync_init(void);

    /* VDP2 must be initialized first before VDP1 as the VDP1 writes to VDP2
     * registers */
    _vdp2_init();
    _vdp1_init();

    __vdp_sync_init();
}

static void
_vdp1_init(void)
{
    volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

    extern void __vdp1_env_init(void);

    _state_vdp1()->vram_partitions = &_vdp1_vram_partitions;

    __vdp1_env_init();

    vdp1_vram_partitions_set(VDP1_VRAM_DEFAULT_CMDT_COUNT,
                             VDP1_VRAM_DEFAULT_TEXTURE_SIZE,
                             VDP1_VRAM_DEFAULT_GOURAUD_COUNT,
                             VDP1_VRAM_DEFAULT_CLUT_COUNT);

    cpu_dmac_memset(0, (void *)VDP1_VRAM(0x0000), 0x00000000, VDP1_VRAM_SIZE);

    for (uint32_t fb = 0; fb < VDP1_FB_COUNT; fb++) {
        /* Wait until the at the start of VBLANK-IN */
        vdp2_tvmd_vblank_in_next_wait(1);

        /* Change frame buffer */
        vdp1_ioregs->fbcr = 0x0003;

        /* Wait until the change of frame buffer takes effect */
        vdp2_tvmd_vcount_wait(0);

        cpu_dmac_memset(0, (void *)VDP1_FB(0x0000), 0x00000000, VDP1_FB_SIZE);
    }

    /* Force draw end */
    MEMORY_WRITE(16, VDP1_VRAM(0x0000), 0x8000);
}

static void
_vdp2_init(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    extern void __vdp2_cram_init(void);
    extern void __vdp2_vram_init(void);

    vdp2_ioregs->tvmd = 0x0000;

    (void)memset(&_state_vdp2()->shadow_regs, 0x00, sizeof(vdp2_ioregs_t));

    _state_vdp2()->tv.resolution.x = 320;
    _state_vdp2()->tv.resolution.y = 224;

    vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG1, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG2, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG3, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_RBG0, 1);

    vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG0, FIX16(1.0));
    vdp2_scrn_reduction_y_set(VDP2_SCRN_NBG0, FIX16(1.0));

    vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG1, FIX16(1.0));
    vdp2_scrn_reduction_y_set(VDP2_SCRN_NBG1, FIX16(1.0));

    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x0001FFFE), RGB1555(0, 0, 0, 0));

    __vdp2_cram_init();
    __vdp2_vram_init();
}

/* Janus's VDP state and its V-blank handlers, with VDP1 VRAM, the frame buffers, color RAM and VDP2 VRAM left as
 * they are: for a program whose own start keeps what the BIOS left there and writes its own state (libsgl's
 * slInitSystem, #269: SGL keeps the BIOS's bytes, spec/sgl/system.md, "The state slInitSystem and the frames
 * leave"). VDP1's registers are written as __vdp_init writes them; VDP2's go to the shadow only, the chip's first
 * VDP2 register write being the program's own (#568: SGL's first is TVMD with the call's mode and DISP at 0,
 * spec/sgl/system.md, "The first VDP2 write"). _vdp1_kept_init and _vdp2_kept_init are
 * _vdp1_init and _vdp2_init without their clears, their lines again: a clear flag passed down, or the shared
 * lines split into functions of their own, changed __sys_init's code in every Janus program (#269's A.BIN
 * control: 235 of 235 differed, then 2550 bytes of hello). */
static void _vdp1_kept_init(void);
static void _vdp2_kept_init(void);

void
__vdp_init_kept(void)
{
    extern void __vdp_sync_init(void);

    _vdp2_kept_init();
    _vdp1_kept_init();

    __vdp_sync_init();
}

static void
_vdp1_kept_init(void)
{
    extern void __vdp1_env_init(void);

    _state_vdp1()->vram_partitions = &_vdp1_vram_partitions;

    __vdp1_env_init();

    vdp1_vram_partitions_set(VDP1_VRAM_DEFAULT_CMDT_COUNT,
                             VDP1_VRAM_DEFAULT_TEXTURE_SIZE,
                             VDP1_VRAM_DEFAULT_GOURAUD_COUNT,
                             VDP1_VRAM_DEFAULT_CLUT_COUNT);
}

static void
_vdp2_kept_init(void)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    extern void __vdp2_cram_kept_init(void);
    extern void __vdp2_vram_kept_init(void);

    /* No TVMD write here (#568): the program's first state writes TVMD first. The display stays as the BIOS left
     * it until then. */
    (void)vdp2_ioregs;

    (void)memset(&_state_vdp2()->shadow_regs, 0x00, sizeof(vdp2_ioregs_t));

    _state_vdp2()->tv.resolution.x = 320;
    _state_vdp2()->tv.resolution.y = 224;

    vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG1, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG2, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG3, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_RBG0, 1);

    vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG0, FIX16(1.0));
    vdp2_scrn_reduction_y_set(VDP2_SCRN_NBG0, FIX16(1.0));

    vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG1, FIX16(1.0));
    vdp2_scrn_reduction_y_set(VDP2_SCRN_NBG1, FIX16(1.0));

    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x0001FFFE), RGB1555(0, 0, 0, 0));

    __vdp2_cram_kept_init();
    __vdp2_vram_kept_init();
}
