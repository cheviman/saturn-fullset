/**
 *    Name:         main.c
 *    Description:  The pcm sample (#84): two WAVs converted by satasset, copied into sound RAM and played on
 *                  SCSP slots 0 and 1 by the SH-2; pcm_sample.py checks sound RAM and the slots in
 *                  htmlsaturn's headless.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include "tone16.h"
#include "tone8.h"

// The back screen, which shows through everything: pcm_sample.py checks the frame is this colour, so a
// frame that is it means the program ran.
#define BACK_COLOR RGB1555(1, 0, 0, 16)

//? Sound RAM has no Janus macro yet (the SH-2 API is #106's); this is a workaround until then.
// SCU User's Manual, Figure 1.5 ("Sound Region"): sound RAM is cache-through at 0x25A00000.
#define SOUND_RAM(x) (0x25A00000UL + (x))

// Where each WAV's samples go in sound RAM, byte addresses clear of the BIOS's own use of low RAM.
#define TONE16_ADDR 0x10000
#define TONE8_ADDR 0x20000

// ST-077-R2 p. 25, Figure 4.2: 32 slots, 0x20 bytes each.
#define SCSP_SLOT_SIZE 0x20
// A slot's registers start at SCSP_SLOT_SIZE * n; ST-077-R2 p. 4, Figure 1.3 puts the SCSP's registers at
// sound address 0x100000, which is Janus's SCSP().
#define SCSP_SLOT(n, off) SCSP(SCSP_SLOT_SIZE * (n) + (off))

// The slot's register words, by offset in its 0x20 bytes (ST-077-R2 p. 25, Figure 4.2): $00 key, loop, format
// and SA[19:16]; $02 SA[15:0]; $04 LSA; $06 LEA; $08 D2R, D1R, EGHOLD, AR; $0A LPSLNK, KRS, DL, RR; $0C STWINH,
// SDIR, TL; $0E MDL, MDXSL, MDYSL; $10 OCT, FNS; $12 the LFO; $14 ISEL, IMXL; $16 DISDL, DIPAN, EFSDL, EFPAN.
#define SCSP_SLOT_CONTROL 0x00
#define SCSP_SLOT_SA_LO 0x02
#define SCSP_SLOT_LSA 0x04
#define SCSP_SLOT_LEA 0x06
#define SCSP_SLOT_EG_ATTACK 0x08
#define SCSP_SLOT_EG_RELEASE 0x0A
#define SCSP_SLOT_LEVEL 0x0C
#define SCSP_SLOT_MOD 0x0E
#define SCSP_SLOT_PITCH 0x10
#define SCSP_SLOT_LFO 0x12
#define SCSP_SLOT_DSP_SEND 0x14
#define SCSP_SLOT_DIRECT 0x16
// The common control register: MEM4MB, DAC18B, VER, MVOL (ST-077-R2 p. 28, Figure 4.3; p. 5, Table 1.1).
#define SCSP_COMMON_CONTROL 0x400
// SA's low 16 bits go in $02, its top 4 in $00 (ST-077-R2 p. 25).
#define SCSP_SA_LO_MASK 0xFFFF

// TONE8_SAMPLES is even, so the copy into sound RAM can go in words.
#if TONE8_SAMPLES % 2
#error "TONE8_SAMPLES must be even: the copy into sound RAM goes in words"
#endif

//? ST-077-R2's Figure 4.2 is a drawing whose columns didn't survive its text, so the bit positions below
//   are taken from htmlsaturn's scsp.js _decodeSlot, which plays the commercial games.
// Slot register $00 (ST-077-R2 p. 25, Tables 4.1-4.2).
#define SCSP_KYONEX (1 << 12)      // Execute KEY_ON for every slot at once, by its KYONB (p. 25).
#define SCSP_KYONB (1 << 11)       // Key on (1) or off (0) this slot.
#define SCSP_LPCTL_NORMAL (1 << 5) // Bits 6-5: 1 is the normal loop (p. 38, Table 4.14).
#define SCSP_PCM8B (1 << 4)        // 1: 8-bit samples, 0: 16-bit (p. 37, Table 4.13).
#define SCSP_SA_HI_SHIFT 16        // SA[19:16] in bits 3-0 (SA is a byte address, p. 37).
#define SCSP_SA_HI_MASK 0x000F
// Slot register $08 (ST-077-R2 p. 40-41).
#define SCSP_AR_FASTEST 0x1F // AR: the fastest attack.
// Slot register $0A (ST-077-R2 p. 40-41).
#define SCSP_RR_FASTEST 0x1F // RR: the fastest release.
// Slot register $10 (ST-077-R2 p. 73-74): OCT in bits 14-11, FNS in bits 9-0.
#define SCSP_OCT_SHIFT 11
#define SCSP_OCT_MASK (0xF << SCSP_OCT_SHIFT)
#define SCSP_FNS_MASK 0x3FF
// Slot register $16 (ST-077-R2 p. 25).
#define SCSP_DISDL_FULL (7 << 13) // DISDL 7: the direct output at full level.
// Common control register (ST-077-R2 p. 5 and p. 28, Figure 4.3).
#define SCSP_MEM4MB (1 << 9)   // 1: sound RAM is 4 Mbit (p. 5).
#define SCSP_MVOL_MAX 0xF      // MVOL: the loudest.

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACK_COLOR);
	vdp2_tvmd_display_set();
}

#ifndef PCM_CONTROL
// The control (PCM_CONTROL) plays nothing, so it has no slot_play.
static void
slot_play(uint32_t slot, uint32_t addr, bool pcm8b, uint32_t samples, uint32_t oct, uint32_t fns)
{
	// $02: SA[15:0], a byte address; for 16-bit samples its bit 0 must be 0 (ST-077-R2 p. 37).
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_SA_LO) = addr & SCSP_SA_LO_MASK;
	// $04: LSA, the loop start in samples from SA (ST-077-R2 p. 37).
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_LSA) = 0;
	// $06: LEA, the loop end in samples from SA (ST-077-R2 p. 37).
	//? The manual doesn't say in words whether the sample at LEA plays; htmlsaturn's engine plays it (it
	//   loops when the counter passes LEA), so LEA is the last sample.
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_LEA) = samples - 1;
	// $08: AR 0x1F is the fastest attack (ST-077-R2 p. 40-41); D1R and D2R stay 0, so the envelope holds
	// its level after the attack and the tone keeps sounding.
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_EG_ATTACK) = SCSP_AR_FASTEST;
	// $0A: RR 0x1F; KRS, DL and LPSLNK 0.
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_EG_RELEASE) = SCSP_RR_FASTEST;
	// $0C: TL 0, no attenuation; STWINH and SDIR 0.
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_LEVEL) = 0;
	// $0E: MDL/MDXSL/MDYSL 0: no modulation.
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_MOD) = 0;
	// $10: OCT and FNS, which play the WAV at its own rate (ST-077-R2 p. 73-74).
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_PITCH) =
	    ((oct << SCSP_OCT_SHIFT) & SCSP_OCT_MASK) | (fns & SCSP_FNS_MASK);
	// $12: LFO off. $14: nothing sent to the DSP.
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_LFO) = 0;
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_DSP_SEND) = 0;
	// $16: DISDL 7 is the direct output at full level, DIPAN 0 is centre, EFSDL/EFPAN 0.
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_DIRECT) = SCSP_DISDL_FULL;
	// $00 last: KYONB set keys the slot on, KYONEX clear leaves the key-on to the write after both slots.
	*(volatile uint16_t *)SCSP_SLOT(slot, SCSP_SLOT_CONTROL) = SCSP_KYONB | SCSP_LPCTL_NORMAL |
	    (pcm8b ? SCSP_PCM8B : 0) | ((addr >> SCSP_SA_HI_SHIFT) & SCSP_SA_HI_MASK);
}
#endif

void
main(void)
{
#ifndef PCM_CONTROL
	// The BIOS leaves the 68000 running its own sound driver, which writes the slots' registers too: in
	// htmlsaturn it rewrote slot 0's OCT/FNS after this program had set them (probe of 21-11-2026). SMPC's
	// SNDOFF stops it, as sdk/tests/m68k does before loading its program, so the SH-2 alone drives the SCSP.
	smpc_smc_sndoff_call();

	// ST-077-R2 p. 5: MEM4MB must be 1 and DAC18B 0 before anything is loaded into sound memory, and MVOL
	// 0xF is the loudest.
	*(volatile uint16_t *)SCSP(SCSP_COMMON_CONTROL) = SCSP_MEM4MB | SCSP_MVOL_MAX;

	// tone16's samples are 16-bit words already, the order the SCSP reads them.
	volatile uint16_t *dst16 = (volatile uint16_t *)SOUND_RAM(TONE16_ADDR);
	for (uint32_t i = 0; i < TONE16_SAMPLES; i++) {
		dst16[i] = tone16[i];
	}

	// tone8's samples go two to a word, the first in the high byte: the SCSP reads 8-bit PCM at byte
	// addresses, and on the big-endian bus the even address is a word's high byte.
	volatile uint16_t *dst8 = (volatile uint16_t *)SOUND_RAM(TONE8_ADDR);
	for (uint32_t i = 0; i < TONE8_SAMPLES / 2; i++) {
		dst8[i] = (uint16_t)(tone8[2 * i] << 8 | tone8[2 * i + 1]);
	}

	slot_play(0, TONE16_ADDR, false, TONE16_SAMPLES, TONE16_OCT, TONE16_FNS);
	slot_play(1, TONE8_ADDR, true, TONE8_SAMPLES, TONE8_OCT, TONE8_FNS);

	// KYONEX keys on (or off) every slot by its KYONB at once (htmlsaturn scsp.js; ST-077-R2 p. 25, Table
	// 4.1 "Execute KEY_ON"), so slot 0's $00 word is written once more to start both slots.
	*(volatile uint16_t *)SCSP_SLOT(0, SCSP_SLOT_CONTROL) = SCSP_KYONEX | SCSP_KYONB | SCSP_LPCTL_NORMAL |
	    ((TONE16_ADDR >> SCSP_SA_HI_SHIFT) & SCSP_SA_HI_MASK);
#endif

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
