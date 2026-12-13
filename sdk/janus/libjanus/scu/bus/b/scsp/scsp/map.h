/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/**
 *    Name:         map.h
 *    Description:  The SCSP's registers as the SH-2 reaches them (SCSP(0x000)): each slot's twelve words and the
 *                  common control register's twenty-four, by offset and as structures of their fields, and the
 *                  interrupt registers' bits.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    libyaul's public SCSP API (7895ade4, "Improve support for SCSP", Hywel Andrews, MIT), taken into Janus as its
 *    own (#496) with its names, so a program written for it builds. The names and offsets are the manual's
 *    (SCSP User's Manual ST-077-R2): Figure 4.1 (p. 24) the map, Figure 4.2 (p. 25) a slot's words, Figure 4.3 and
 *    Table 4.4 (p. 28-29) the common control register's. //? Those figures are drawings whose bit columns don't
 *    survive our copy's text, as sdk/sound/slot.h says: a field's bits are the ones upstream gives, which are the
 *    ones the native emulator reads and writes (ScspEngine::_decodeSlot in emu/src/scsp/scsp.cpp for a slot's
 *    words; SystemBus's SCSP register writes in emu/src/system_bus/system_bus.cpp for MSLC, CA, MIDI, DMA, the
 *    timers and the interrupt registers), and the ones Janus's sound driver plays with (sdk/sound/slot.h).
 */

#ifndef _JANUS_SCSP_MAP_H_
#define _JANUS_SCSP_MAP_H_

/// @file
/// @brief The SCSP's registers as the SH-2 reaches them: each slot's twelve words, the common control
/// register's
/// twenty-four, by offset and as structures of their fields, and the interrupt registers' bits.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdint.h>

/// @addtogroup MEMORY_MAP
/// @defgroup MEMORY_MAP_SCSP_IO_REGISTERS SCSP I/O
/// @ingroup MEMORY_MAP
/// @{

/* The common control register's words, by byte offset from the SCSP's first register (Figure 4.3, p. 28): the
 * register starts at 400H, after the 32 slots' 400H bytes (Figure 4.1, p. 24). Words 40AH to 410H hold nothing. */

/// @brief MEM4MB, DAC18B, VER and MVOL (p. 28, 88-89).
#define SCSP_MVOL		0x0400UL
/// @brief RBL and RBP, the DSP's ring buffer (p. 28, 103).
#define SCSP_RBL_RBP		0x0402UL
/// @brief MOFULL, MOEMP, MIOVF, MIFULL, MIEMP and MIBUF, the MIDI input (p. 28, 90-91).
#define SCSP_MIBUF		0x0404UL
/// @brief MOBUF, the MIDI output (p. 28, 92).
#define SCSP_MOBUF		0x0406UL
/// @brief MSLC (written) and CA (read), the monitored slot (p. 28, 89).
#define SCSP_MSLC		0x0408UL
/// @brief The same word as SCSP_MSLC, by the field read from it.
#define SCSP_CA			SCSP_MSLC
/// @brief DMEA[15:1], the DMA's sound memory address (p. 28, 102).
#define SCSP_DMEA		0x0412UL
/// @brief The same word as SCSP_DMEA.
#define SCSP_DMEA_LO		SCSP_DMEA
/// @brief DMEA[19:16] and DRGA[11:1], the DMA's register address (p. 28, 102).
#define SCSP_DRGA		0x0414UL
/// @brief DGATE, DDIR, DEXE and DTLG[11:1], the DMA's control and length (p. 28, 101-102).
#define SCSP_DTLG		0x0416UL
/// @brief TACTL and TIMA, timer A (p. 28, 92-94).
#define SCSP_TIMA		0x0418UL
/// @brief TBCTL and TIMB, timer B (p. 28, 92-94).
#define SCSP_TIMB		0x041AUL
/// @brief TCCTL and TIMC, timer C (p. 28, 92-94).
#define SCSP_TIMC		0x041CUL
/// @brief SCIEB, the sound CPU's interrupt enable (p. 28, 96).
#define SCSP_SCIEB		0x041EUL
/// @brief SCIPD, the sound CPU's interrupt requests (p. 28, 96).
#define SCSP_SCIPD		0x0420UL
/// @brief SCIRE, the sound CPU's interrupt reset (p. 28, 96).
#define SCSP_SCIRE		0x0422UL
/// @brief SCILV0, bit 0 of each sound CPU interrupt's level (p. 28, 98-99).
#define SCSP_SCILV0		0x0424UL
/// @brief SCILV1, bit 1 of each sound CPU interrupt's level (p. 28, 98-99).
#define SCSP_SCILV1		0x0426UL
/// @brief SCILV2, bit 2 of each sound CPU interrupt's level (p. 28, 98-99).
#define SCSP_SCILV2		0x0428UL
/// @brief MCIEB, the main CPU's interrupt enable (p. 28, 97).
#define SCSP_MCIEB		0x042AUL
/// @brief MCIPD, the main CPU's interrupt requests (p. 28, 96).
#define SCSP_MCIPD		0x042CUL
/// @brief MCIRE, the main CPU's interrupt reset (p. 28, 97).
#define SCSP_MCIRE		0x042EUL

/* The interrupt registers' bits, the same in SCIEB, SCIPD, SCIRE, MCIEB, MCIPD and MCIRE (p. 97, Figure 4.63;
 * p. 98, Table 4.38); bits 15-11 hold nothing. */

/// @brief External interrupt INT0N (not connected on the Saturn, p. 95).
#define SCSP_INT_EXTERNAL_0	(1U << 0)
/// @brief External interrupt INT1N.
#define SCSP_INT_EXTERNAL_1	(1U << 1)
/// @brief External interrupt INT2N.
#define SCSP_INT_EXTERNAL_2	(1U << 2)
/// @brief The MIDI input FIFO took data while empty.
#define SCSP_INT_MIDI_IN	(1U << 3)
/// @brief The SCSP's DMA transfer ended.
#define SCSP_INT_DMA_END	(1U << 4)
/// @brief A CPU wrote 1 to the bit: SCIPD's and MCIPD's only writable bit (p. 96).
#define SCSP_INT_CPU_MANUAL	(1U << 5)
/// @brief Timer A reached FFH.
#define SCSP_INT_TIMER_A	(1U << 6)
/// @brief Timer B reached FFH.
#define SCSP_INT_TIMER_B	(1U << 7)
/// @brief Timer C reached FFH.
#define SCSP_INT_TIMER_C	(1U << 8)
/// @brief The MIDI output FIFO became empty.
#define SCSP_INT_MIDI_OUT	(1U << 9)
/// @brief One each sample, 1/44.1 kHz.
#define SCSP_INT_SAMPLE		(1U << 10)
/// @brief Every interrupt bit.
#define SCSP_INT_ALL		0x07FFU

/// @brief A slot's registers: twelve words, 0x18 bytes, from the slot's first (Figure 4.2, p. 25). The fields
/// from the high bit down, as GCC lays out a big-endian bitfield.
typedef struct scsp_slot_regs {
	union {
		/// @brief The twelve words.
		uint16_t buffer[12];
		/// @brief The twelve words.
		uint16_t raw[12];

		struct {
			/* 0x00: KYONEX, KYONB, SBCTL, SSCTL, LPCTL, PCM8B, SA[19:16] (p. 35-38) */
			uint16_t :3;
			/// @brief Key on exclusive (KYONEX), 1 bit.
			uint16_t kyonex:1;
			/// @brief Key on (KYONB), 1 bit.
			uint16_t kyonb:1;
			/// @brief Sound box control (SBCTL), 2 bits.
			uint16_t sbctl:2;
			/// @brief Sound source control (SSCTL), 2 bits.
			uint16_t ssctl:2;
			/// @brief Low-pass control (LPCTL), 2 bits.
			uint16_t lpctl:2;
			/// @brief PCM 8-bit select (PCM8B), 1 bit.
			uint16_t pcm8b:1;
			/// @brief SA[19:16], the upper 4 bits of the sound memory address.
			uint16_t sa_high:4;

			/* 0x02: SA[15:0] */
			union {
				/// @brief SA[15:0], the lower 16 bits of the sound memory address.
				uint16_t sa;
				/// @brief Same word as sa, by the field read from it.
				uint16_t sa_low;
			};

			/* 0x04: LSA */
			/// @brief Loop start address (LSA), 16 bits.
			uint16_t lsa;

			/* 0x06: LEA */
			/// @brief Loop end address (LEA), 16 bits.
			uint16_t lea;

			/* 0x08: D2R, D1R, EGHOLD, AR */
			/// @brief Decay rate 2 (D2R), 5 bits.
			uint16_t d2r:5;
			/// @brief Decay rate 1 (D1R), 5 bits.
			uint16_t d1r:5;
			/// @brief Envelope hold (EGHOLD), 1 bit.
			uint16_t eghold:1;
			/// @brief Attack rate (AR), 5 bits.
			uint16_t ar:5;

			/* 0x0A: LPSLNK, KRS, DL, RR */
			uint16_t :1;
			/// @brief Loop sustain link (LPSLNK), 1 bit.
			uint16_t lpslnk:1;
			/// @brief Key code rate shift (KRS), 4 bits.
			uint16_t krs:4;
			/// @brief Decay length (DL), 5 bits.
			uint16_t dl:5;
			/// @brief Release rate (RR), 5 bits.
			uint16_t rr:5;

			/* 0x0C: STWINH, SDIR, TL */
			uint16_t :6;
			/// @brief Sustained tone window inhibit (STWINH), 1 bit.
			uint16_t stwinh:1;
			/// @brief Sound direction (SDIR), 1 bit.
			uint16_t sdir:1;
			/// @brief Total level (TL), 8 bits.
			uint16_t tl:8;

			/* 0x0E: MDL, MDXSL, MDYSL */
			/// @brief Modulation depth linear (MDL), 4 bits.
			uint16_t mdl:4;
			/// @brief Modulation depth X scaling (MDXSL), 6 bits.
			uint16_t mdxsl:6;
			/// @brief Modulation depth Y scaling (MDYSL), 6 bits.
			uint16_t mdysl:6;

			/* 0x10: OCT, FNS */
			uint16_t :1;
			/// @brief Octave (OCT), 4 bits.
			uint16_t oct:4;
			uint16_t :1;
			/// @brief Frequency number (FNS), 10 bits.
			uint16_t fns:10;

			/* 0x12: LFORE, LFOF, PLFOWS, PLFOS, ALFOWS, ALFOS */
			/// @brief LFO ready (LFORE), 1 bit.
			uint16_t lfore:1;
			/// @brief LFO frequency (LFOF), 5 bits.
			uint16_t lfof:5;
			/// @brief PLFOWS, the pitch LFO waveform select (2 bits).
			uint16_t plfows:2;
			/// @brief PLFOS, the pitch LFO output select (3 bits).
			uint16_t plfos:3;
			/// @brief ALFOWS, the amplitude LFO waveform select (2 bits).
			uint16_t alfows:2;
			/// @brief ALFOS, the amplitude LFO output select (3 bits).
			uint16_t alfos:3;

			/* 0x14: ISEL, IMXL */
			uint16_t :9;
			/// @brief ISEL, the effect send select (4 bits).
			uint16_t isel:4;
			/// @brief IMXL, the effect send mix level (3 bits).
			uint16_t imxl:3;

			/* 0x16: DISDL, DIPAN, EFSDL, EFPAN */
			/// @brief DISDL, the direct sound level (3 bits).
			uint16_t disdl:3;
			/// @brief DIPAN, the direct sound pan (5 bits).
			uint16_t dipan:5;
			/// @brief EFSDL, the effect sound level (3 bits).
			uint16_t efsdl:3;
			/// @brief EFPAN, the effect sound pan (5 bits).
			uint16_t efpan:5;
		} __packed;
	};
} __aligned(2) __packed scsp_slot_regs_t;

static_assert(sizeof(scsp_slot_regs_t) == 0x18, "a slot's registers are 12 words (p. 25)");

/// @brief The common control register: twenty-four words, 0x30 bytes, from 400H (Figure 4.3, p. 28).
typedef struct scsp_cmn_regs {
	union {
		/// @brief The twenty-four words.
		uint16_t buffer[24];
		/// @brief The twenty-four words.
		uint16_t raw[24];

		struct {
			/* 0x400 */
			uint16_t :6;
			/// @brief MEM4MB, selects 4 MB sound memory mode (1 bit).
			uint16_t mem4mb:1;
			/// @brief DAC18B, selects 18-bit DAC mode (1 bit).
			uint16_t dac18b:1;
			uint16_t :4;
			/// @brief MVOL, the master volume (4 bits).
			uint16_t mvol:4;

			/* 0x402 */
			uint16_t :7;
			/// @brief RBL, the ring buffer lower limit (2 bits).
			uint16_t rbl:2;
			/// @brief RBP, the ring buffer pointer (7 bits).
			uint16_t rbp:7;

			/* 0x404 */
			uint16_t :3;
			/// @brief MOFULL, the MIDI output FIFO is full (1 bit, read-only).
			uint16_t mofull:1;
			/// @brief MOEMP, the MIDI output FIFO is empty (1 bit, read-only).
			uint16_t moemp:1;
			/// @brief MIOVF, the MIDI output FIFO overflowed (1 bit, read-only).
			uint16_t miovf:1;
			/// @brief MIFULL, the MIDI input FIFO is full (1 bit, read-only).
			uint16_t mifull:1;
			/// @brief MIEMP, the MIDI input FIFO is empty (1 bit, read-only).
			uint16_t miemp:1;
			/// @brief MIBUF, the MIDI input data byte (8 bits).
			uint16_t mibuf:8;

			/* 0x406 */
			uint16_t :8;
			/// @brief MOBUF, the MIDI output data byte (8 bits).
			uint16_t mobuf:8;

			/* 0x408 */
			/// @brief MSLC, the slot number written by the CPU to select a slot (5 bits).
			uint16_t mslc:5;
			/// @brief CA, the channel number read from the selected slot (4 bits).
			uint16_t ca:4;
			uint16_t :7;

			/* 0x40A - 0x410: nothing */
			uint16_t :16;
			uint16_t :16;
			uint16_t :16;
			uint16_t :16;

			/* 0x412 */
			/// @brief DMEA[15:1], the DMA sound memory address low bits (15 bits).
			uint16_t dmea_low:15;
			uint16_t :1;

			/* 0x414 */
			/// @brief DMEA[19:16], the DMA sound memory address high bits (4 bits).
			uint16_t dmea_high:4;
			/// @brief DRGA[11:1], the DMA register address (11 bits).
			uint16_t drga:11;
			uint16_t :1;

			/* 0x416 */
			uint16_t :1;
			/// @brief DGATE, the DMA gate (1 bit).
			uint16_t dgate:1;
			/// @brief DDIR, the DMA direction (1 bit).
			uint16_t ddir:1;
			/// @brief DEXE, the DMA execute (1 bit).
			uint16_t dexe:1;
			/// @brief DMA's control and length: DGATE, DDIR, DEXE and DTLG[11:1] (p. 28, 101-102).
			uint16_t dtlg:11;
			uint16_t :1;

			/* 0x418 */
			uint16_t :5;
			/// @brief TACTL, timer A's control (p. 28, 92-94).
			uint16_t tactl:3;
			/// @brief TIMA, timer A's value (p. 28, 92-94).
			uint16_t tima:8;

			/* 0x41A */
			uint16_t :5;
			/// @brief TBCTL, timer B's control (p. 28, 92-94).
			uint16_t tbctl:3;
			/// @brief TIMB, timer B's value (p. 28, 92-94).
			uint16_t timb:8;

			/* 0x41C */
			uint16_t :5;
			/// @brief TCCTL, timer C's control (p. 28, 92-94).
			uint16_t tcctl:3;
			/// @brief TIMC, timer C's value (p. 28, 92-94).
			uint16_t timc:8;

			/* 0x41E */
			uint16_t :5;
			/// @brief SCIEB, the sound CPU's interrupt enable (p. 28, 96).
			uint16_t scieb:11;

			/* 0x420 */
			uint16_t :5;
			/// @brief SCIPD, the sound CPU's interrupt requests (p. 28, 96).
			uint16_t scipd:11;

			/* 0x422 */
			uint16_t :5;
			/// @brief SCIRE, the sound CPU's interrupt reset (p. 28, 96).
			uint16_t scire:11;

			/* 0x424 */
			uint16_t :8;
			/// @brief SCILV0, bit 0 of each sound CPU interrupt's level (p. 28, 98-99).
			uint16_t scilv0:8;

			/* 0x426 */
			uint16_t :8;
			/// @brief SCILV1, bit 1 of each sound CPU interrupt's level (p. 28, 98-99).
			uint16_t scilv1:8;

			/* 0x428 */
			uint16_t :8;
			/// @brief SCILV2, bit 2 of each sound CPU interrupt's level (p. 28, 98-99).
			uint16_t scilv2:8;

			/* 0x42A */
			uint16_t :5;
			/// @brief MCIEB, the main CPU's interrupt enable (p. 28, 97).
			uint16_t mcieb:11;

			/* 0x42C */
			uint16_t :5;
			/// @brief MCIPD, the main CPU's interrupt requests (p. 28, 96).
			uint16_t mcipd:11;

			/* 0x42E */
			uint16_t :5;
			/// @brief MCIRE, the main CPU's interrupt reset (p. 28, 97).
			uint16_t mcire:11;
		} __packed;
	};
} __aligned(2) __packed scsp_cmn_regs_t;

static_assert(sizeof(scsp_cmn_regs_t) == 0x30, "the common control register is 24 words (p. 24)");

/// @brief The SCSP's registers from 000H: 32 slots of 0x20 bytes, each its twelve words and four that hold
/// nothing, then the common control register (Figure 4.1, p. 24).
typedef union scsp_ioregs {
	/// @brief The words.
	uint16_t buffer[536];

	struct {
		/// @brief The 32 sound slots, each its twelve words and four that hold nothing (Figure 4.1, p. 24).
		struct {
			/// @brief The slot's registers.
			scsp_slot_regs_t regs;
			/// @brief Four words that hold nothing after each slot's twelve.
			uint16_t reserved[4];
		/// @brief The 32 slots, each its registers and four reserved words.
		} slots[32];

		/// @brief The common control register.
		scsp_cmn_regs_t cmn;
	};
} __aligned(2) __packed scsp_ioregs_t;

static_assert(sizeof(scsp_ioregs_t) == 0x430, "32 slots of 0x20 bytes, then the common control register");

/// @}

#endif /* !_JANUS_SCSP_MAP_H_ */
