/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <stdlib.h>

#include <cpu/divu.h>
#include <cpu/dmac.h>
#include <cpu/frt.h>
#include <cpu/intc.h>

#include <smpc/smc.h>

#include <scu/dma.h>
#include <scu/ic.h>

#include <scsp.h>

#include <vdp.h>

#include <sys/dma-queue.h>

#include <dbgio/dbgio-internal.h>

#include <cpu-internal.h>
#include <internal.h>
#include <smpc-internal.h>

/* DSTA's reads a stop waits through, at most, for the SCU's transfers to end: far over what one of a whole work RAM
 * takes. Only a level that never ends (a table that leads nowhere) runs it out. */
#define DMA_END_PASSES 0x400000UL

void
__machine_still(void)
{
    cpu_intc_mask_set(15);

    scu_ic_mask_set(SCU_IC_MASK_ALL);

    /* No level starts again. A transfer in operation or on standby isn't cut by it: it is waited for, so that nothing
     * lands on what is written from here on (#1204) */
    scu_dma_stop();

    scu_dsp_program_stop();

    for (uint32_t pass = 0; (pass < DMA_END_PASSES) &&
      ((scu_dma_level0_busy() | scu_dma_level1_busy() | scu_dma_level2_busy()) != 0); pass++) {
    }

    cpu_dmac_stop();
    cpu_dmac_disable();

    /* Not smpc_smc_sshoff_call(): with this CPU's interrupts masked an INTBACK may never end by itself */
    __smpc_smc_stop_send(SMPC_SMC_SSHOFF);

    /* The locks a slave stopped inside a hold would keep (#793): the crash screen takes them after */
    __cpu_dual_slave_stopped();
}

void
__machine_sound_still(void)
{
    __smpc_smc_stop_send(SMPC_SMC_SNDOFF);

    /* The 68000 off leaves its slots sounding: the master volume at 0 (4 Mbit of sound RAM, 16-bit DAC, as at the
     * start), and every slot keyed off */
    scsp_mvol_set(scsp_mvol_pack(true, false, 0));

    for (uint8_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
        scsp_slot_kyonb_set(slot, false);
    }

    scsp_slot_kyonex_execute();
}

void
__reset(void)
{
    __machine_still();

    /* A looped sound or a stream's last block would ring for as long as the screen is up (#1213). Nothing of the
     * crash's report reads the SCSP, so nothing is lost by stopping it first */
#ifndef RESET_TEST_SOUND_GOES_ON /* sdk/tests/crash_sound's control: __reset() as it was */
    __machine_sound_still();
#endif

    smpc_smc_cdoff_call();

    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
      VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(0, 0x01FFFE),
      RGB1555(1, 0, 7, 0));

    vdp1_env_stop();

    vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);

    // With every screen off, no cycle pattern is kept. Both callers, the assert's and the exception's, start
    // dbgio next. It turns NBG3 on and adds that screen's two reads to VRAM-B1 only (dbgio/devices/vdp2.c).
    // The patterns a program's planes had set stayed, because only __vdp_init cleared them, at the program's
    // start. The VDP2 ignores the reads of a screen that is off (ST-058-R2 p. 49), but with NBG3 back on it
    // makes the ones the planes gave NBG3. If its pattern names were in A1, they were read from A1 and B1, and
    // p. 33 and Figure 3.3 allow one of those two banks (#344, measured on planes_control_zoom_past's
    // registers).
    // The console did lose it (#348, 30-11-2026: its three sgl discs), the rule is measured (docs/decisions.md's
    // #348 entry) and the native has it (Vdp2::_checkCycles, the cpu-timing line): the clear below is what keeps
    // the text.
    //ok, 29-11-2026
    /* Every bank's cycle pattern to no access, so a screen the exception screen or an assert then puts up
     * (dbgio's NBG3 in VRAM-B1) has its reads in a VRAM whose other banks hold nothing else. Measured on
     * the console (#348, 30-11-2026, docs/decisions.md): with the three other banks left at a program's
     * "CPU read/write" timings (libsgl's FEEE EEEE in A0, A1 and B0) and RBG0 off, the console does not
     * display NBG3 at all, text in VRAM or not, while the native does; with those banks at no access it
     * displays it. The screens are all off here, so no read is lost. //ok, 30-11-2026 */
    vdp2_vram_cycp_clear();

    // The program's palettes are off the screen with their screens: dbgio's colours may take their colour RAM now
    // (#355). Without this, an assert raised beside a plane whose palettes reach dbgio's entries would stop again
    // when the assert's text starts dbgio.
    __dbgio_vdp2_cram_claims_clear();

    vdp2_sprite_priority_set(0, 0);
    vdp2_sprite_priority_set(1, 0);
    vdp2_sprite_priority_set(2, 0);
    vdp2_sprite_priority_set(3, 0);
    vdp2_sprite_priority_set(4, 0);
    vdp2_sprite_priority_set(5, 0);
    vdp2_sprite_priority_set(6, 0);
    vdp2_sprite_priority_set(7, 0);

    vdp_sync_vblank_in_clear();
    vdp_sync_vblank_out_clear();

    scu_ic_ihr_clear(SCU_IC_INTERRUPT_VBLANK_IN);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_VBLANK_OUT);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_HBLANK_IN);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_TIMER_0);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_TIMER_1);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_DSP_END);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_SOUND_REQUEST);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_SYSTEM_MANAGER);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_PAD_INTERRUPT);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_LEVEL_2_DMA_END);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_LEVEL_1_DMA_END);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_LEVEL_0_DMA_END);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_DMA_ILLEGAL);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_SPRITE_END);

    cpu_dual_master_clear();
    cpu_dual_slave_clear();

    cpu_divu_ovfi_clear();

    cpu_frt_oca_clear();
    cpu_frt_ocb_clear();
    cpu_frt_ovi_clear();

    vdp2_tvmd_display_set();
}
