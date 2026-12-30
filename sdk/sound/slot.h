/**
 *    Name:         slot.h
 *    Description:  The SCSP registers Janus's 68000 sound driver writes, as the 68000 addresses them: the
 *                  slots' words and bits it uses, and the common control register.
 *    Version:      0.5.1
 *    Created:      23-11-2026
 *    Modified:     30-12-2026 (0.5.1: SCSP_PITCH_ONE, #1221); 25-12-2026 (0.5.0: ISEL and IMXL, #1019); 23-12-2026 (0.4.1: SCSP_INT_SAMPLE, #990)
 *    Author:       Sebastian Toyos
 *
 *    The names are the manual's (SCSP User's Manual ST-077-R2). Its Figure 4.2 (p. 25), the slot registers'
 *    drawing, is a picture whose columns don't survive its text, so the bit positions are the ones the
 *    native emulator's ScspEngine::_decodeSlot reads (emu/src/scsp/scsp.cpp, ported from htmlsaturn's
 *    scsp.js, which plays the commercial games), as sdk/samples/pcm/main.c takes them (docs/decisions.md,
 *    #84). Every one the driver uses is also checked by sdk/tests/sound_pcm.py against the sound that comes out.
 */

#ifndef SOUND_SLOT_H
#define SOUND_SLOT_H

/* The SCSP's registers start at 0x100000 on the 68000's side (ST-077-R2 p. 4, Figure 1.3; the 68000's map in
 * emu/src/m68k/m68k.cpp). */
#define SCSP_REG_BASE			0x100000
#define SCSP_REG(off)			(*(volatile uint16_t *)(SCSP_REG_BASE + (off)))

/* 32 slots of 0x20 bytes (ST-077-R2 p. 25, Figure 4.2). */
#define SCSP_SLOT_COUNT			32
#define SCSP_SLOT_SIZE			0x20
#define SCSP_SLOT_REG(n, off)		SCSP_REG(SCSP_SLOT_SIZE * (n) + (off))

/* A slot's words, by offset in its 0x20 bytes (ST-077-R2 p. 25). */
#define SCSP_SLOT_CONTROL		0x00	/* KYONEX, KYONB, SBCTL, SSCTL, LPCTL, PCM8B, SA[19:16] */
#define SCSP_SLOT_SA_LO			0x02	/* SA[15:0] */
#define SCSP_SLOT_LSA			0x04	/* LSA */
#define SCSP_SLOT_LEA			0x06	/* LEA */
#define SCSP_SLOT_EG_ATTACK		0x08	/* D2R, D1R, EGHOLD, AR */
#define SCSP_SLOT_EG_RELEASE		0x0A	/* LPSLNK, KRS, DL, RR */
#define SCSP_SLOT_LEVEL			0x0C	/* STWINH, SDIR, TL */
#define SCSP_SLOT_MOD			0x0E	/* MDL, MDXSL, MDYSL */
#define SCSP_SLOT_PITCH			0x10	/* OCT, FNS */
#define SCSP_SLOT_LFO			0x12	/* LFORE, LFOF, PLFOWS, PLFOS, ALFOWS, ALFOS */
#define SCSP_SLOT_DSP_SEND		0x14	/* ISEL, IMXL */
#define SCSP_SLOT_DIRECT		0x16	/* DISDL, DIPAN, EFSDL, EFPAN */

/* $00 (ST-077-R2 p. 35-38). */
#define SCSP_KYONEX			(1 << 12)	/* write 1: every slot keys on or off by its KYONB (p. 35) */
#define SCSP_KYONB			(1 << 11)	/* 1: key on, 0: key off (p. 35, Table 4.10) */
#define SCSP_LPCTL_SHIFT		5		/* bits 6-5: 0 loop off, 1 normal loop (p. 38, Table 4.14) */
#define SCSP_LPCTL_OFF			0
#define SCSP_LPCTL_NORMAL		1
#define SCSP_PCM8B			(1 << 4)	/* 1: 8-bit samples, 0: 16-bit (p. 37, Table 4.13) */
#define SCSP_SA_HI_MASK			0x000F		/* bits 3-0: SA[19:16] */

/* $08 and $0A (ST-077-R2 p. 40-41): AR 0x1F is the fastest attack, RR 0x1F the fastest release; D1R and D2R
 * at 0 keep the level the attack reached, so a sample sounds at its TL until it is keyed off or ends. */
#define SCSP_AR_MASK			0x001F		/* $08 bits 4-0 */
#define SCSP_RR_MASK			0x001F		/* $0A bits 4-0 */
#define SCSP_EG_FASTEST			0x1F

/* $0C (ST-077-R2 p. 72, Table 4.18): TL, the attenuation, 0 to 255; SDIR and STWINH at 0. */
#define SCSP_TL_MASK			0x00FF

/* $10 (ST-077-R2 p. 73): OCT, a 4-bit two's complement, and FNS; the ratio to the source's rate is
 * 2^OCT * (1024 + FNS) / 1024. */
#define SCSP_OCT_SHIFT			11
#define SCSP_OCT_MASK			0x000F
#define SCSP_FNS_MASK			0x03FF
#define SCSP_PITCH_ONE			1024		/* what FNS is added to */

/* $14 (ST-077-R2 p. 85): ISEL, which of the DSP's 16 inputs (MIXS) the slot goes to, and IMXL, how loud, 7 at 0 dB and 0
 * nothing. */
#define SCSP_ISEL_SHIFT			3
#define SCSP_ISEL_MASK			0x000F
#define SCSP_IMXL_MASK			0x0007

/* $16 (ST-077-R2 p. 86, Tables 4.27 and 4.28): DISDL 7 sends the slot to the DAC at 0 dB, DIPAN places it
 * (0x00 the centre; 0x01-0x0F take the left down 3 dB a step to nothing, 0x11-0x1F the right); EFSDL and EFPAN
 * at 0, nothing through the DSP. */
#define SCSP_DISDL_SHIFT		13
#define SCSP_DISDL_FULL			7
#define SCSP_DIPAN_SHIFT		8
#define SCSP_DIPAN_MASK			0x001F
/* The same word's low byte (ST-077-R2 p. 86-87, Tables 4.29 and 4.30): EFSDL, the level of the slot's EFREG or
 * external input to the DAC (7 at 0 dB, 0 nothing), and EFPAN, where it goes (as DIPAN). Its high byte,
 * DISDL and DIPAN, is the slot's own (#108). */
#define SCSP_DIRECT_SLOT_MASK		0xFF00
#define SCSP_DIRECT_EFFECT_MASK		0x00FF
#define SCSP_EFSDL_SHIFT		5
#define SCSP_EFSDL_MASK			0x0007
#define SCSP_EFPAN_MASK			0x001F

/* The monitor at $408 (ST-077-R2 p. 88): MSLC (written), the slot whose position CA reads, and CA (read), that
 * slot's read address in samples from SA, in units of 4096 samples. //? Figure 4.3 (p. 28-29), which places them in
 * the word, is a drawing whose bit columns don't survive our copy's text ("MSLC[4:0] CA[3:0]" on the word at $408);
 * MSLC in bits 15-11 and CA in bits 10-7 are the positions the native emulator's SystemBus::_scspRefreshCa reads and
 * writes (emu/src/system_bus/system_bus.cpp, from htmlsaturn). The stream (#175) checks them: a CA read from the
 * wrong bits leaves the ring's blocks unfilled and the sound wrong. */
#define SCSP_MONITOR			0x408
#define SCSP_MSLC_SHIFT			11
#define SCSP_CA_SHIFT			7
#define SCSP_CA_MASK			0x000F

/* Timer A at $418 (ST-077-R2 p. 92-94, Tables 4.33 and 4.36-4.37): TACTL in bits 10-8, the prescaler (0: the count
 * goes up every sample), and TIMA in bits 7-0, the count, an 8-bit up counter that requests its interrupt each time it
 * reaches FFH. //? The bit positions: the register map (p. 28-29, Figure 4.3) is a drawing whose columns our copy lost
 * ("TACTL[2:0] TIMA[7:0]" on the word at $418); TACTL in the high byte's low bits and TIMA in the low byte are the
 * native emulator's (SystemBus::scspTick, from htmlsaturn). The song (#107) checks them: a timer that ticks at
 * another rate moves every note. */
#define SCSP_TIMER_A			0x418
#define SCSP_TACTL_SHIFT		8

/* The sound CPU's interrupt requests (ST-077-R2 p. 96-97, Figure 4.63 and Table 4.38): SCIPD at $420 shows them
 * whether SCIEB enables them or not, and writing a 1 to a bit of SCIRE at $422 clears it. The driver enables no
 * interrupt (the 68000 keeps the mask its reset set) and polls SCIPD. */
#define SCSP_SCIPD			0x420
#define SCSP_SCIRE			0x422
#define SCSP_INT_TIMER_A		(1 << 6)	/* Table 4.38: bit 6, timer A */
#define SCSP_INT_SAMPLE			(1 << 10)	/* Table 4.38: bit 10, one request each sample */

/* The common control register at $400 (ST-077-R2 p. 28-29, Figure 4.3): MEM4MB and MVOL. The SH-2 API writes
 * it before it loads the driver (MEM4MB must be 1 before anything goes into sound memory, p. 5). */
#define SCSP_COMMON_CONTROL		0x400

#endif /* !SOUND_SLOT_H */
