/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/**
 *    Name:         control.h
 *    Description:  The SCSP's common control register from the SH-2: the master volume and memory size, the DSP's
 *                  ring buffer, MIDI, the monitored slot's CA, the DMA, the three timers and the interrupt
 *                  registers of both CPUs.
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     18-12-2026 (0.1.1: an example for every function, #44);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    libyaul's public SCSP API (7895ade4, "Improve support for SCSP", Hywel Andrews, MIT), which upstream keeps in
 *    scsp.h, taken into Janus as its own (#496) with its names; Janus's scsp.h, which holds the sound driver's API,
 *    includes this. Every register is written as a whole word, never as bytes. A word with fields that can only be
 *    written (ST-077-R2's (W): 400H, 402H, 406H, 408H's MSLC, 412H-416H's addresses and length, the timers,
 *    SCIRE, SCILV0-2, MCIEB, MCIRE) has a pack function and a set function and no get function: reading it back
 *    doesn't give what was written. The values a field takes are the manual's, as numbers.
 */

#ifndef _JANUS_SCSP_CONTROL_H_
#define _JANUS_SCSP_CONTROL_H_

/// @file
/// @brief The SCSP's common control registers from the SH-2: master volume and memory size, the DSP's
/// ring buffer,
/// MIDI, the monitored slot's CA, the DMA, the three timers and the interrupt registers of both CPUs.
/// @details Every register is written as a whole word, never as bytes. A field that can only be written
/// has a pack
/// function and a set function and no get function: reading it back doesn't give what was written.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <scu/map.h>
#include <scsp/map.h>
#include <scsp/slot.h>
#include <scsp/sound.h>

__BEGIN_DECLS

/// @defgroup SCSP SCSP
/// The SCSP's common control register (ST-077-R2 p. 28-29, Figure 4.3 and Table 4.4).

/// @addtogroup SCSP
/// @{

/// @brief Sound memory: 512 KB, 000000H-07FFFFH, with MEM4MB at 1 (p. 89, Table 4.32 and Figure 4.58); the
/// rest of the 1 MB the SCSP addresses holds no memory on the Saturn.
#define SCSP_SOUND_MEMORY_SIZE		SCSP_SOUND_RAM_SIZE

/* 400H (p. 28, 88-89) */
/// @brief Bit 9 set: MEM4MB, the sound memory is 4 Mbit (Saturn: always 1).
#define SCSP_MVOL_MEM4MB		0x0200U	/* MEM4MB: 1, the memory is 4 Mbit (p. 89, Table 4.32) */
/// @brief Bit 8 set: DAC18B, an 18-bit D/A converter (Saturn: 16-bit, so 0).
#define SCSP_MVOL_DAC18B		0x0100U	/* DAC18B: 1, an 18-bit D/A converter; the Saturn's is 16-bit (p. 88) */
/// @brief Bits 3-0: MVOL, the master volume, 0 to 15.
#define SCSP_MVOL_MVOL_MASK		0x000FU	/* MVOL, the master volume */
/* The bits a write may hold: VER (bits 7-4) is read only, and bits 15-10 hold nothing. */
/// @brief Bits a write to 400H may hold: MEM4MB, DAC18B and MVOL; VER is read only.
#define SCSP_MVOL_WRITE_MASK		(SCSP_MVOL_MEM4MB | SCSP_MVOL_DAC18B | SCSP_MVOL_MVOL_MASK)

/* 402H (p. 28, 103, Table 4.41) */
/// @brief Bit position of RBL in 402H.
#define SCSP_RBL_SHIFT			7
/// @brief Maximum RBL value: 3, for 64K words.
#define SCSP_RBL_MAX			3	/* 0: 8K words, 1: 16K, 2: 32K, 3: 64K */
/// @brief Bits 1-0: RBL, the ring buffer length field in 402H.
#define SCSP_RBL_MASK			0x0003U
/// @brief Bit position of RBP in 402H; RBP is RBP[19:13], a 4K-word boundary.
#define SCSP_RBP_SHIFT			13	/* RBP is RBP[19:13]: a 4K-word boundary */
/// @brief Bits 13-7: RBP, the ring buffer pointer field in 402H.
#define SCSP_RBP_MASK			0x007FU
/// @brief Bits 12-0: the bits that must be zero for a 4K-word (8 KB) aligned address.
#define SCSP_RBP_ALIGN_MASK		0x00001FFFUL	/* 4K words, 8 KB */
/// @brief Bits a write to 402H may hold: RBL and RBP.
#define SCSP_RBL_RBP_WRITE_MASK		((SCSP_RBL_MASK << SCSP_RBL_SHIFT) | SCSP_RBP_MASK)
/* The ring buffer's bytes for an RBL: 8K words (16 KB) doubled at each step. */
/// @brief Ring buffer size in bytes for an RBL: 16 KB at 0, doubled at each step.
/// @param rbl The RBL value, 0 to 3.
#define SCSP_RING_BUFFER_BYTES(rbl)	(0x00004000UL << (rbl))

/* 404H and 406H (p. 28, 90-92) */
/// @brief Bit 12 set: MOFULL, the MIDI output FIFO's 4 bytes are full.
#define SCSP_MIDI_MOFULL		0x1000U	/* the output FIFO's 4 bytes are full */
/// @brief Bit 11 set: MOEMP, all the MIDI output was sent.
#define SCSP_MIDI_MOEMP			0x0800U	/* all the output was sent */
/// @brief Bit 10 set: MIOVF, a byte came with the input FIFO full; input stops.
#define SCSP_MIDI_MIOVF			0x0400U	/* a byte came with the input FIFO full: the input stops */
/// @brief Bit 9 set: MIFULL, the MIDI input FIFO's 4 bytes are full.
#define SCSP_MIDI_MIFULL		0x0200U	/* the input FIFO's 4 bytes are full */
/// @brief Bit 8 set: MIEMP, the MIDI input FIFO is empty.
#define SCSP_MIDI_MIEMP			0x0100U	/* the input FIFO is empty */
/// @brief Bits 7-0: MIBUF or MOBUF, the MIDI input or output data byte.
#define SCSP_MIDI_BUF_MASK		0x00FFU	/* MIBUF, MOBUF */

/* 408H (p. 28, 89) */
/// @brief Bit position of MSLC in 408H.
#define SCSP_MSLC_SHIFT			11
/// @brief Bits 4-0: MSLC, the monitored slot number, 0 to 31.
#define SCSP_MSLC_MASK			0x001FU
/// @brief Bit position of CA in 408H.
#define SCSP_CA_SHIFT			7
/// @brief Bits 3-0: CA, how far the slot has played, in units of 4096 samples.
#define SCSP_CA_MASK			0x000FU	/* in units of 4096 samples from SA */

/* 412H-416H (p. 28, 101-102) */
/// @brief Bit 14 set: DGATE, the DMA destination is cleared to 0.
#define SCSP_DMA_DGATE			0x4000U	/* the destination is cleared to 0 */
/// @brief Bit 13 set: DDIR, DMA direction is registers to sound memory.
#define SCSP_DMA_DDIR			0x2000U	/* 1: registers to sound memory; 0: the other way (Table 4.39) */
/// @brief Bit 12 set: DEXE, starts the DMA transfer; reads 0 when it ends.
#define SCSP_DMA_DEXE			0x1000U	/* 1 starts the transfer, and it reads 0 again at its end (Table 4.40) */
/// @brief Bits 15-1: DMEA[15:1], the low part of the DMA sound memory address.
#define SCSP_DMA_DMEA_LOW_MASK		0xFFFEU	/* DMEA[15:1] */
/// @brief Bits 19-16: DMEA[19:16], the high part of the DMA sound memory address.
#define SCSP_DMA_DMEA_HIGH_MASK		0x000F0000UL	/* DMEA[19:16], in 414H's bits 15-12 */
/// @brief Shift to place DMEA[19:16] into 414H's bits 15-12.
#define SCSP_DMA_DMEA_HIGH_SHIFT	4
/// @brief Bits 11-1: the word address field of DRGA or DTLG in the DMA registers.
#define SCSP_DMA_WORD_MASK		0x0FFEU	/* DRGA[11:1], DTLG[11:1] */
/* The registers a DMA may reach: 100000H-100EE3H (p. 101, Figure 4.66), and never the DMA's own (p. 101). */
/// @brief Highest register byte address a DMA transfer may reach: 0EE4H.
#define SCSP_DMA_REGISTERS_END		0x0EE4U

/* 418H-41CH (p. 28, 92-94, Tables 4.33-4.37) */
/// @brief Shift of the CTL (prescaler) field within a timer word (418H-41CH).
#define SCSP_TIMER_CTL_SHIFT		8
/// @brief Mask of the CTL (prescaler) field: the count steps every 2^CTL samples (0-7).
#define SCSP_TIMER_CTL_MASK		0x0007U	/* the count goes up every 2^CTL samples: 0 every sample, 7 every 128 */
/// @brief Mask of the count field: an up counter that requests its interrupt at 0xFF.
#define SCSP_TIMER_COUNT_MASK		0x00FFU	/* an up counter that requests its interrupt at FFH */
/// @brief Mask of the writable bits of a timer word: CTL shifted into place, plus the count.
#define SCSP_TIMER_WRITE_MASK		((SCSP_TIMER_CTL_MASK << SCSP_TIMER_CTL_SHIFT) | SCSP_TIMER_COUNT_MASK)

/* 424H-428H (p. 98-99, Figures 4.64 and 4.65): eight bits, one level bit for each interrupt of bits 0-7; bit 7's
 * stands for timers B and C, MIDI output and the sample interrupt too. */
/// @brief Mask of the eight level bits (bits 0-7) of the SCILV registers (424H-428H).
#define SCSP_SCILV_MASK			0x00FFU

/// @brief Packs 400H: MEM4MB, DAC18B, MVOL (p. 88-89).
/// @param mem4mb 1 for the Saturn's 4 Mbit of sound memory: set before anything goes into it (p. 5).
/// @param dac18b 0 for the Saturn's 16-bit D/A converter (p. 88).
/// @param mvol   The master volume, 0 to 15. Lowering it doesn't remove clipping (p. 88).
/// @return The packed word for 400H with MEM4MB, DAC18B and MVOL set as given.
///
/// ### Example
/// @code{.c}
/// uint16_t word = scsp_mvol_pack(true, false, 12);
/// scsp_mvol_set(word);
/// @endcode
static inline __always_inline uint16_t
scsp_mvol_pack(bool mem4mb, bool dac18b, uint8_t mvol)
{
	return (uint16_t)((mem4mb ? SCSP_MVOL_MEM4MB : 0) | (dac18b ? SCSP_MVOL_DAC18B : 0) |
	    (mvol & SCSP_MVOL_MVOL_MASK));
}

/// @brief Writes 400H, as scsp_mvol_pack() gives it.
/// @param mvol The packed word from scsp_mvol_pack(); only writable bits are written.
///
/// ### Example
/// @code{.c}
/// uint16_t word = scsp_mvol_pack(true, false, 15);
/// scsp_mvol_set(word);
/// @endcode
static inline __always_inline void
scsp_mvol_set(uint16_t mvol)
{
	assert((mvol & (uint16_t)~SCSP_MVOL_WRITE_MASK) == 0);

	SCSP_IOREGS->buffer[SCSP_MVOL / 2] = mvol;
}

/// @brief Packs 402H: the DSP's ring buffer (p. 103).
/// @param rbl Its length, 0 to 3: 8K, 16K, 32K or 64K words (Table 4.41).
/// @param rbp Its first byte in sound memory, on a 4K-word boundary; the whole buffer inside sound memory.
/// @return The packed word for 402H with RBL and RBP set as given.
///
/// ### Example
/// @code{.c}
/// uint16_t word = scsp_rbl_rbp_pack(SCSP_RBL_MAX, 0);
/// scsp_rbl_rbp_set(word);
/// @endcode
static inline __always_inline uint16_t
scsp_rbl_rbp_pack(uint8_t rbl, uint32_t rbp)
{
	assert((rbp & SCSP_RBP_ALIGN_MASK) == 0);
	assert(rbl <= SCSP_RBL_MAX);
	/* //? What the DSP does past the end of sound memory isn't said: the buffer stays inside it */
	assert(rbp < SCSP_SOUND_MEMORY_SIZE);
	assert(SCSP_RING_BUFFER_BYTES(rbl) <= (SCSP_SOUND_MEMORY_SIZE - rbp));

	return (uint16_t)(((rbl & SCSP_RBL_MASK) << SCSP_RBL_SHIFT) | ((rbp >> SCSP_RBP_SHIFT) & SCSP_RBP_MASK));
}

/// @brief Writes 402H, as scsp_rbl_rbp_pack() gives it.
/// @param rbl_rbp The packed word from scsp_rbl_rbp_pack(); only writable bits are written.
///
/// ### Example
/// @code{.c}
/// uint32_t rbp = SCSP_SOUND_MEMORY_SIZE - SCSP_RING_BUFFER_BYTES(SCSP_RBL_MAX);
/// uint16_t word = scsp_rbl_rbp_pack(SCSP_RBL_MAX, rbp);
/// scsp_rbl_rbp_set(word);
/// @endcode
static inline __always_inline void
scsp_rbl_rbp_set(uint16_t rbl_rbp)
{
	assert((rbl_rbp & (uint16_t)~SCSP_RBL_RBP_WRITE_MASK) == 0);
	assert(((uint32_t)(rbl_rbp & SCSP_RBP_MASK) << SCSP_RBP_SHIFT) < SCSP_SOUND_MEMORY_SIZE);
	assert(SCSP_RING_BUFFER_BYTES((rbl_rbp >> SCSP_RBL_SHIFT) & SCSP_RBL_MASK) <=
	    (SCSP_SOUND_MEMORY_SIZE - ((uint32_t)(rbl_rbp & SCSP_RBP_MASK) << SCSP_RBP_SHIFT)));

	SCSP_IOREGS->buffer[SCSP_RBL_RBP / 2] = rbl_rbp;
}

/* MIDI (p. 90-92). The Saturn has no MIDI circuit or connector (p. 89): what these read is the SCSP's FIFOs. */

/// @brief MIBUF: the MIDI input's next byte (p. 90).
/// @return The next MIDI input byte, bits 0-7 of the MIBUF register.
///
/// ### Example
/// @code{.c}
/// uint8_t byte = scsp_mibuf_get();
/// @endcode
static inline __always_inline uint8_t
scsp_mibuf_get(void)
{
	return (uint8_t)(SCSP_IOREGS->buffer[SCSP_MIBUF / 2] & SCSP_MIDI_BUF_MASK);
}

/// @brief MIOVF: a byte came while the input FIFO was full, and the input stopped (p. 90).
/// @return true when a byte arrived while the input FIFO was full and input stopped.
///
/// ### Example
/// @code{.c}
/// if (scsp_miovf_get()) {
/// 	// the input FIFO overflowed and the input stopped
/// }
/// @endcode
static inline __always_inline bool
scsp_miovf_get(void)
{
	return (SCSP_IOREGS->buffer[SCSP_MIBUF / 2] & SCSP_MIDI_MIOVF) != 0;
}

/// @brief MIFULL: the input FIFO's 4 bytes all hold data (p. 90).
/// @return true when all four bytes of the input FIFO hold data.
///
/// ### Example
/// @code{.c}
/// if (scsp_mifull_get()) {
/// 	// the input FIFO holds its 4 bytes: read them before more come
/// }
/// @endcode
static inline __always_inline bool
scsp_mifull_get(void)
{
	return (SCSP_IOREGS->buffer[SCSP_MIBUF / 2] & SCSP_MIDI_MIFULL) != 0;
}

/// @brief MIEMP: the input FIFO is empty (p. 90).
/// @return true when the input FIFO is empty.
///
/// ### Example
/// @code{.c}
/// bool empty = scsp_miemp_get();
/// if (empty) {
/// 	// no input waiting
/// }
/// @endcode
static inline __always_inline bool
scsp_miemp_get(void)
{
	return (SCSP_IOREGS->buffer[SCSP_MIBUF / 2] & SCSP_MIDI_MIEMP) != 0;
}

/// @brief MOFULL: the output FIFO's 4 bytes all hold data (p. 91).
/// @return true when all four bytes of the output FIFO hold data.
///
/// ### Example
/// @code{.c}
/// bool full = scsp_mofull_get();
/// if (full) {
/// 	// output FIFO is full, wait before writing more
/// }
/// @endcode
static inline __always_inline bool
scsp_mofull_get(void)
{
	return (SCSP_IOREGS->buffer[SCSP_MIBUF / 2] & SCSP_MIDI_MOFULL) != 0;
}

/// @brief MOEMP: all the output was sent (p. 91).
/// @return true when all output has been sent.
///
/// ### Example
/// @code{.c}
/// bool done = scsp_moemp_get();
/// if (done) {
/// 	// all output has been sent
/// }
/// @endcode
static inline __always_inline bool
scsp_moemp_get(void)
{
	return (SCSP_IOREGS->buffer[SCSP_MIBUF / 2] & SCSP_MIDI_MOEMP) != 0;
}

/// @brief Writes MOBUF, a byte for the MIDI output (p. 92); the word's other bits as 0.
/// @param mobuf The MIDI output byte to write; the word's other bits are 0.
///
/// ### Example
/// @code{.c}
/// while (scsp_mofull_get()) {
/// }
/// scsp_mobuf_set(0x90);
/// @endcode
static inline __always_inline void
scsp_mobuf_set(uint8_t mobuf)
{
	SCSP_IOREGS->buffer[SCSP_MOBUF / 2] = mobuf;
}

/// @brief Sets MSLC, the slot whose position CA reads, 0 to 31 (p. 89); CA's bits, read only, as 0.
/// @param slot The slot number, 0 to 31, whose position CA reads.
///
/// ### Example
/// @code{.c}
/// scsp_mslc_set(3);
/// uint8_t pos = scsp_ca_get();
/// @endcode
static inline __always_inline void
scsp_mslc_set(uint8_t slot)
{
	SCSP_IOREGS->buffer[SCSP_MSLC / 2] = (uint16_t)((slot & SCSP_MSLC_MASK) << SCSP_MSLC_SHIFT);
}

/// @brief CA: how far the slot MSLC names has played from its SA, in units of 4096 samples (p. 89).
/// @return The CA value of the slot MSLC names, in units of 4096 samples from SA.
///
/// ### Example
/// @code{.c}
/// scsp_mslc_set(3);
/// uint8_t ca = scsp_ca_get();
/// @endcode
static inline __always_inline uint8_t
scsp_ca_get(void)
{
	return (uint8_t)((SCSP_IOREGS->buffer[SCSP_CA / 2] >> SCSP_CA_SHIFT) & SCSP_CA_MASK);
}

/// @brief Starts a DMA between sound memory and the SCSP's registers, a word at a time, the addresses going up
/// (p. 101-102). It writes DMEA, then DRGA, then DTLG with DEXE set, which starts it; DEXE reads 0 again at its end.
/// @param dmea  The sound memory byte address, even; the transfer stays inside sound memory.
/// @param drga  The register byte address, even, under 1000H.
/// @param dtlg  The bytes, even, at most EE4H; the registers it reaches stay in 000H-EE3H and off 412H-417H.
/// @param ddir  false: sound memory to registers; true: registers to sound memory (Table 4.39).
/// @param dgate true: the destination is cleared to 0 instead (p. 101).
///
/// ### Example
/// @code{.c}
/// // the 32 slots' registers, 000H up to MVOL, from a copy the program keeps at the top of sound memory
/// const uint32_t copy = SCSP_SOUND_MEMORY_SIZE - SCSP_MVOL;
/// scsp_dma_start(copy, 0, SCSP_MVOL, false, false);
/// @endcode
static inline __always_inline void
scsp_dma_start(uint32_t dmea, uint16_t drga, uint16_t dtlg, bool ddir, bool dgate)
{
	assert((dmea & 1) == 0);
	assert(dmea < SCSP_SOUND_MEMORY_SIZE);
	assert(dtlg <= (SCSP_SOUND_MEMORY_SIZE - dmea));
	assert((drga & (uint16_t)~SCSP_DMA_WORD_MASK) == 0);
	assert((dtlg & 1) == 0);
	assert(dtlg <= SCSP_DMA_REGISTERS_END);
	assert((uint32_t)drga + dtlg <= SCSP_DMA_REGISTERS_END);
	/* The DMA controller's control register must never be written to via a DMA transfer (p. 101) */
	assert(((uint32_t)drga + dtlg <= SCSP_DMEA) || (drga >= (SCSP_DTLG + 2)));

	volatile uint16_t * const words = SCSP_IOREGS->buffer;

	words[SCSP_DMEA / 2] = (uint16_t)(dmea & SCSP_DMA_DMEA_LOW_MASK);
	words[SCSP_DRGA / 2] = (uint16_t)(((dmea & SCSP_DMA_DMEA_HIGH_MASK) >> SCSP_DMA_DMEA_HIGH_SHIFT) |
	    (drga & SCSP_DMA_WORD_MASK));
	words[SCSP_DTLG / 2] = (uint16_t)((dgate ? SCSP_DMA_DGATE : 0) | (ddir ? SCSP_DMA_DDIR : 0) | SCSP_DMA_DEXE |
	    (dtlg & SCSP_DMA_WORD_MASK));
}

/// @brief Whether a DMA is in progress: DEXE reads 1 until it ends (p. 102, Table 4.40).
/// @return true while a DMA transfer is in progress (DEXE reads 1).
///
/// ### Example
/// @code{.c}
/// const uint32_t copy = SCSP_SOUND_MEMORY_SIZE - SCSP_MVOL;
/// scsp_dma_start(copy, 0, SCSP_MVOL, false, false);
/// while (scsp_dma_is_busy()) {
/// }
/// @endcode
static inline __always_inline bool
scsp_dma_is_busy(void)
{
	return (SCSP_IOREGS->buffer[SCSP_DTLG / 2] & SCSP_DMA_DEXE) != 0;
}

/* The timers (p. 92-94). A timer counts up from the value written, every 2^CTL samples, and requests its interrupt at
 * FFH; it starts counting as soon as its word is written (p. 94). */

/// @brief Packs timer A's word, 418H: TACTL, the prescaler (0 to 7), and TIMA, the count.
/// @param tactl The prescaler, 0 to 7.
/// @param tima The initial count value.
/// @return The packed word for 418H with TACTL and TIMA set as given.
///
/// ### Example
/// @code{.c}
/// uint16_t word = scsp_tima_pack(4, 0x00);
/// scsp_tima_set(word);
/// @endcode
static inline __always_inline uint16_t
scsp_tima_pack(uint8_t tactl, uint8_t tima)
{
	return (uint16_t)(((tactl & SCSP_TIMER_CTL_MASK) << SCSP_TIMER_CTL_SHIFT) | tima);
}

/// @brief Writes timer A's word, as scsp_tima_pack() gives it.
/// @param tima The packed word from scsp_tima_pack(); only writable bits are written.
///
/// ### Example
/// @code{.c}
/// scsp_tima_set(scsp_tima_pack(4, 0x00));
/// @endcode
static inline __always_inline void
scsp_tima_set(uint16_t tima)
{
	SCSP_IOREGS->buffer[SCSP_TIMA / 2] = (uint16_t)(tima & SCSP_TIMER_WRITE_MASK);
}

/// @brief Packs timer B's word, 41AH: TBCTL and TIMB.
/// @param tbctl The prescaler, 0 to 7.
/// @param timb The initial count value.
/// @return The packed word for 41AH with TBCTL and TIMB set as given.
///
/// ### Example
/// @code{.c}
/// uint16_t word = scsp_timb_pack(2, 0xFF);
/// scsp_timb_set(word);
/// @endcode
static inline __always_inline uint16_t
scsp_timb_pack(uint8_t tbctl, uint8_t timb)
{
	return (uint16_t)(((tbctl & SCSP_TIMER_CTL_MASK) << SCSP_TIMER_CTL_SHIFT) | timb);
}

/// @brief Writes timer B's word, as scsp_timb_pack() gives it.
/// @param timb The packed word from scsp_timb_pack(); only writable bits are written.
///
/// ### Example
/// @code{.c}
/// uint16_t timb = scsp_timb_pack(2, 0x00);
/// scsp_timb_set(timb);
/// @endcode
static inline __always_inline void
scsp_timb_set(uint16_t timb)
{
	SCSP_IOREGS->buffer[SCSP_TIMB / 2] = (uint16_t)(timb & SCSP_TIMER_WRITE_MASK);
}

/// @brief Packs timer C's word, 41CH: TCCTL and TIMC.
/// @param tcctl The prescaler, 0 to 7.
/// @param timc The initial count value.
/// @return The packed word for 41CH with TCCTL and TIMC set as given.
///
/// ### Example
/// @code{.c}
/// uint16_t timc = scsp_timc_pack(3, 0x00);
/// @endcode
static inline __always_inline uint16_t
scsp_timc_pack(uint8_t tcctl, uint8_t timc)
{
	return (uint16_t)(((tcctl & SCSP_TIMER_CTL_MASK) << SCSP_TIMER_CTL_SHIFT) | timc);
}

/// @brief Writes timer C's word, as scsp_timc_pack() gives it.
/// @param timc The packed word from scsp_timc_pack(); only writable bits are written.
///
/// ### Example
/// @code{.c}
/// uint16_t timc = scsp_timc_pack(3, 0x00);
/// scsp_timc_set(timc);
/// @endcode
static inline __always_inline void
scsp_timc_set(uint16_t timc)
{
	SCSP_IOREGS->buffer[SCSP_TIMC / 2] = (uint16_t)(timc & SCSP_TIMER_WRITE_MASK);
}

/* The interrupt registers (p. 96-99): their bits are map.h's SCSP_INT_*. */

/// @brief SCIEB: the interrupts enabled for the sound CPU (p. 96).
/// @return The enabled interrupts for the sound CPU, bits from SCSP_INT_*.
///
/// ### Example
/// @code{.c}
/// uint16_t enabled = scsp_scieb_get();
/// @endcode
static inline __always_inline uint16_t
scsp_scieb_get(void)
{
	return (uint16_t)(SCSP_IOREGS->buffer[SCSP_SCIEB / 2] & SCSP_INT_ALL);
}

/// @brief Writes SCIEB: a 1 enables that interrupt for the sound CPU (p. 96). //? The text also says "Setting to
/// "0B" is invalid"; Figure 4.63 (p. 97) marks every bit RW, and a 0 is how an interrupt stays disabled, so 0 is
/// written as upstream writes it. Not measured on the console.
/// @param scieb The interrupts to enable, bits from SCSP_INT_*; others are cleared.
///
/// ### Example
/// @code{.c}
/// scsp_scieb_set(SCSP_INT_ALL);
/// @endcode
static inline __always_inline void
scsp_scieb_set(uint16_t scieb)
{
	SCSP_IOREGS->buffer[SCSP_SCIEB / 2] = (uint16_t)(scieb & SCSP_INT_ALL);
}

/// @brief SCIPD: the sound CPU's requests, enabled or not; each stays until SCIRE resets it (p. 96).
/// @return The sound CPU's pending interrupt requests, bits from SCSP_INT_*.
///
/// ### Example
/// @code{.c}
/// uint16_t pending = scsp_scipd_get();
/// @endcode
static inline __always_inline uint16_t
scsp_scipd_get(void)
{
	return (uint16_t)(SCSP_IOREGS->buffer[SCSP_SCIPD / 2] & SCSP_INT_ALL);
}

/// @brief Requests the CPU manual interrupt of the sound CPU: SCIPD's bit 5, its only writable bit, written 1
/// (writing 0 is invalid, p. 96).
///
/// ### Example
/// @code{.c}
/// scsp_scipd_cpu_manual_interrupt();
/// @endcode
static inline __always_inline void
scsp_scipd_cpu_manual_interrupt(void)
{
	SCSP_IOREGS->buffer[SCSP_SCIPD / 2] = SCSP_INT_CPU_MANUAL;
}

/// @brief Writes SCIRE: a 1 resets that SCIPD bit (p. 96).
/// @param scire The SCIPD bits to reset, bits from SCSP_INT_*.
///
/// ### Example
/// @code{.c}
/// scsp_scire_set(SCSP_INT_CPU_MANUAL);
/// @endcode
static inline __always_inline void
scsp_scire_set(uint16_t scire)
{
	SCSP_IOREGS->buffer[SCSP_SCIRE / 2] = (uint16_t)(scire & SCSP_INT_ALL);
}

/// @brief Writes SCILV0: bit 0 of the level of each of the sound CPU's interrupts 0-7 (p. 98-99). The level is
/// three bits, one in each of SCILV0, SCILV1 and SCILV2; level 0 is no interrupt.
/// @param scilv0 Bit 0 of the level for each of the sound CPU's interrupts 0-7.
///
/// ### Example
/// @code{.c}
/// // Interrupt 0 gets level 1: bit 0 in SCILV0, bits 1-2 zero in SCILV1 and SCILV2
/// scsp_scilv0_set(0x01);
/// scsp_scilv1_set(0x00);
/// scsp_scilv2_set(0x00);
/// @endcode
static inline __always_inline void
scsp_scilv0_set(uint8_t scilv0)
{
	SCSP_IOREGS->buffer[SCSP_SCILV0 / 2] = scilv0;
}

/// @brief Writes SCILV1: bit 1 of the levels (p. 98-99).
/// @param scilv1 Bit 1 of the interrupt level for each of the sound CPU's interrupts 0-7.
///
/// ### Example
/// @code{.c}
/// scsp_scilv1_set(0x00);
/// @endcode
static inline __always_inline void
scsp_scilv1_set(uint8_t scilv1)
{
	SCSP_IOREGS->buffer[SCSP_SCILV1 / 2] = scilv1;
}

/// @brief Writes SCILV2: bit 2 of the levels (p. 98-99).
/// @param scilv2 Bit 2 of the interrupt level for each of the sound CPU's interrupts 0-7.
///
/// ### Example
/// @code{.c}
/// scsp_scilv2_set(0x00);
/// @endcode
static inline __always_inline void
scsp_scilv2_set(uint8_t scilv2)
{
	SCSP_IOREGS->buffer[SCSP_SCILV2 / 2] = scilv2;
}

/// @brief Writes MCIEB: a 1 enables that interrupt for the main CPU (p. 97; written only, Figure 4.63).
/// @param mcieb A 1 enables that interrupt for the main CPU; the value is masked to SCSP_INT_ALL.
///
/// ### Example
/// @code{.c}
/// scsp_mcieb_set(SCSP_INT_CPU_MANUAL);
/// @endcode
static inline __always_inline void
scsp_mcieb_set(uint16_t mcieb)
{
	SCSP_IOREGS->buffer[SCSP_MCIEB / 2] = (uint16_t)(mcieb & SCSP_INT_ALL);
}

/// @brief MCIPD: the main CPU's requests, enabled or not; each stays until MCIRE resets it (p. 96).
/// @return The main CPU's pending interrupt requests, masked to SCSP_INT_ALL.
///
/// ### Example
/// @code{.c}
/// uint16_t pending = scsp_mcipd_get();
/// if ((pending & SCSP_INT_CPU_MANUAL) != 0)
/// 	scsp_mcire_set(SCSP_INT_CPU_MANUAL);
/// @endcode
static inline __always_inline uint16_t
scsp_mcipd_get(void)
{
	return (uint16_t)(SCSP_IOREGS->buffer[SCSP_MCIPD / 2] & SCSP_INT_ALL);
}

/// @brief Requests the CPU manual interrupt of the main CPU: MCIPD's bit 5 written 1 (p. 96).
///
/// ### Example
/// @code{.c}
/// scsp_mcieb_set(SCSP_INT_CPU_MANUAL);
/// scsp_mcipd_cpu_manual_interrupt();
/// @endcode
static inline __always_inline void
scsp_mcipd_cpu_manual_interrupt(void)
{
	SCSP_IOREGS->buffer[SCSP_MCIPD / 2] = SCSP_INT_CPU_MANUAL;
}

/// @brief Writes MCIRE: a 1 resets that MCIPD bit (p. 97).
/// @param mcire A 1 resets that MCIPD bit; the value is masked to SCSP_INT_ALL.
///
/// ### Example
/// @code{.c}
/// uint16_t pending = scsp_mcipd_get();
/// if (pending & SCSP_INT_CPU_MANUAL) {
/// 	// handle the manual interrupt
/// 	scsp_mcire_set(SCSP_INT_CPU_MANUAL);
/// }
/// @endcode
static inline __always_inline void
scsp_mcire_set(uint16_t mcire)
{
	SCSP_IOREGS->buffer[SCSP_MCIRE / 2] = (uint16_t)(mcire & SCSP_INT_ALL);
}

/// @}

__END_DECLS

#endif /* !_JANUS_SCSP_CONTROL_H_ */
