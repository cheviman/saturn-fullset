/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _VDP_INTERNAL_H_
#define _VDP_INTERNAL_H_

#include <gamemath/defs.h>
#include <gamemath/uint16.h>

#include <scu-internal.h>

#include <vdp1/env.h>
#include <vdp1/map.h>
#include <vdp1/vram.h>

#include <vdp2/map.h>
#include <vdp2/scrn.h>
#include <vdp2/tvmd.h>
#include <vdp2/vram.h>

struct state_vdp1 {
    vdp1_ioregs_t shadow_ioregs;
    vdp1_env_t const *current_env;
    vdp1_vram_partitions_t *vram_partitions;
} __aligned(16);

struct state_vdp2 {
    vdp2_ioregs_t shadow_regs;
    vdp2_vram_ctl_t *vram_ctl;

    struct {
        vdp2_vram_t vram;
        const void *buffer;
        size_t len;
    } lncl;

    struct {
        vdp2_vram_t vram;
        const void *buffer;
        size_t len;
    } back;

    struct {
        scu_dma_handle_t *dma_handle;
        scu_dma_xfer_t *xfer_table;
    } commit;

    struct {
        uint16_vec2_t resolution;
    } tv;
} __aligned(16);

static inline struct state_vdp1 * __always_inline
_state_vdp1(void)
{
    extern struct state_vdp1 __state_vdp1;

    return &__state_vdp1;
}

static inline struct state_vdp2 * __always_inline
_state_vdp2(void)
{
    extern struct state_vdp2 __state_vdp2;

    return &__state_vdp2;
}

/* A register's word of the shadow by its offset from the VDP2's register block, 180000H: TVMD's 0x000 to COBB's 0x11E,
 * the offsets vdp2/map.h names (ST-058-R2 16.1, Register Map, p. 296-314), in the
 * shadow's own order (vdp2_regs.c, #581). sdk/tests/sgl_registers/host has its own, for the PC's word order. */
static inline uint16_t * __always_inline
__vdp2_regs_word(uint32_t offset)
{
    return &_state_vdp2()->shadow_regs.buffer[offset >> 1];
}

/* A word the CPU writes to the bus during the call, at the address as given: VDP2 VRAM takes the CPU's writes of a
 * byte, a word or a longword (ST-058-R2 1.2, p. 3) (vdp2_vram_tables.c, #581). sdk/tests/sgl_registers/host has its
 * own, which writes the test's array of VRAM. */
static inline void __always_inline
__vdp2_bus_write16(uint32_t address, uint16_t value)
{
    *(volatile uint16_t *)address = value;
}

/* The rotation tables vdp2_scrn_rotation_tables_set keeps, and in *vram where table A goes: vdp_frame.c's transfer
 * at the V-blank-in copies them (vdp2_vram_tables.c, #804). NULL when there are none. */
extern const vdp2_scrn_rotation_table_t *__vdp2_scrn_rotation_tables_get(vdp2_vram_t *vram);

extern void __vdp_init(void);
/* The frame buffer on the screen stays there, for something that stops the machine and doesn't go back (notice_halt,
 * #1204): no more drawing starts, no V-blank erase, and no more changes but the one that shows the last drawing where
 * the VDP1 changes by itself. This CPU's interrupts masked by the caller. */
extern void __vdp1_sync_still(void);
/* #1211. vdp1_erase.c: the row the covering polygon starts at in the display mode in use */
extern uint16_t __vdp1_erase_cover_top_get(void);

extern void __vdp2_commit(scu_dma_level_t level);
/* #1147. The registers' transfer alone, from a copy of the shadow */
extern void __vdp2_commit_regs(scu_dma_level_t level, const vdp2_ioregs_t *regs);
extern void __vdp2_commit_wait(scu_dma_level_t level);

/* A frame's split screens (vdp2_split.c, #1097): the commit takes the frame's list, and the V-blank-in after it puts the
 * registers and the timer in place for the field. Weak, so a program with no split links none of it. */
extern void __vdp2_split_commit(void) __weak;
extern void __vdp2_split_vblank_in(void) __weak;
/* #1147. vdp2_sync()'s, with VDP1_SYNC_CHANGE_TOGETHER: the frame's list is set apart, for the next frame's splits to be
 * made while the commit waits, and released by the commit that sends those registers */
extern void __vdp2_split_pend(void) __weak;
extern void __vdp2_split_release(void) __weak;
/* libgame2d's, whose FRAME_SYNC_FIELD commits the registers of the frame before */
extern void __vdp2_split_hold(bool fresh) __weak;

extern bool __vdp2_tvmd_vcount_blank(void);
extern uint32_t __vdp2_tvmd_vblank_us(void);
extern uint32_t __vdp2_tvmd_field_us(void);

/* TVMD's mode in the shadow and the display's size, and the clock a horizontal
 * resolution runs on: vdp2_tvmd_display_res_set's and first_state_set's (#676). */
extern void __vdp2_tvmd_mode_set(vdp2_tvmd_interlace_t interlace, vdp2_tvmd_horz_t horizontal,
  vdp2_tvmd_vert_t vertical);
extern void __vdp2_tvmd_clock_set(vdp2_tvmd_horz_t horizontal, bool slave_restart);

#endif /* !_VDP_INTERNAL_H_ */
