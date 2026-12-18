/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/**
 *    Name:         slot.h
 *    Description:  A slot's registers from the SH-2, a word at a time: its twelve words by index, its start, loop
 *                  start and loop end addresses, KYONB, and KYONEX, which keys every slot on or off.
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     18-12-2026 (0.1.1: an example for every function, #44);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    libyaul's public SCSP API (7895ade4, "Improve support for SCSP", Hywel Andrews, MIT), taken into Janus as its
 *    own (#496) with its names. The SCSP's registers are written as whole words, never as bytes, as upstream's
 *    API does. A program that keys slots on through this API and also plays through Janus's sound driver
 *    (scsp_sound_init()) has two writers on the same registers: the driver keeps a shadow of each slot's word 0
 *    (sdk/sound/driver.c) that these calls don't update.
 */

#ifndef _JANUS_SCSP_SLOT_H_
#define _JANUS_SCSP_SLOT_H_

/// @file
/// @brief Slot registers of the SCSP, written as whole words from the SH-2: each slot's twelve words,
/// its start,
/// loop start and loop end addresses, and KYONB and KYONEX, which key every slot on or off.
/// @details A program that keys slots here and also plays through scsp_sound_init() has two writers on
/// the same
/// registers: the sound driver keeps a shadow of each slot's word 0 that these calls don't update.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <scu/map.h>
#include <scsp/map.h>

__BEGIN_DECLS

/// @defgroup SCSP_SLOT SCSP Slot
/// @ingroup SCSP
/// A slot's registers (ST-077-R2 p. 25, Figure 4.2), as whole words.

/// @addtogroup SCSP_SLOT
/// @{

/// @brief The slots (p. 25: SLOT0 to SLOT31).
#define SCSP_SLOT_COUNT		32
/// @brief A slot's register words (p. 25, Figure 4.2: 00H to 16H).
#define SCSP_SLOT_WORD_COUNT	12

/* A slot's words by index, each named by its first field (Figure 4.2, p. 25). */

/// @brief Word 0: KYONEX, KYONB, SBCTL, SSCTL, LPCTL, PCM8B, SA[19:16] (p. 35-38).
#define SCSP_SLOT_WORD_KYONEX	0
/// @brief Word 1: SA[15:0] (p. 37).
#define SCSP_SLOT_WORD_SA	1
/// @brief Word 2: LSA (p. 37-38).
#define SCSP_SLOT_WORD_LSA	2
/// @brief Word 3: LEA (p. 37-38).
#define SCSP_SLOT_WORD_LEA	3
/// @brief Word 4: D2R, D1R, EGHOLD, AR (p. 40-41).
#define SCSP_SLOT_WORD_D2R	4
/// @brief Word 5: LPSLNK, KRS, DL, RR (p. 40-41).
#define SCSP_SLOT_WORD_LPSLNK	5
/// @brief Word 6: STWINH, SDIR, TL (p. 72).
#define SCSP_SLOT_WORD_STWINH	6
/// @brief Word 7: MDL, MDXSL, MDYSL.
#define SCSP_SLOT_WORD_MDL	7
/// @brief Word 8: OCT, FNS (p. 73).
#define SCSP_SLOT_WORD_OCT	8
/// @brief Word 9: LFORE, LFOF, PLFOWS, PLFOS, ALFOWS, ALFOS.
#define SCSP_SLOT_WORD_LFORE	9
/// @brief Word 10: ISEL, IMXL.
#define SCSP_SLOT_WORD_ISEL	10
/// @brief Word 11: DISDL, DIPAN, EFSDL, EFPAN (p. 86-87).
#define SCSP_SLOT_WORD_DISDL	11

/* The same words by other fields of theirs, as upstream names them. */
/// @brief Alias for SCSP_SLOT_WORD_KYONEX, which holds SA[19:16].
#define SCSP_SLOT_WORD_SA_HI	SCSP_SLOT_WORD_KYONEX
/// @brief Alias for SCSP_SLOT_WORD_SA, which holds SA[15:0].
#define SCSP_SLOT_WORD_SA_LO	SCSP_SLOT_WORD_SA
/// @brief Alias for SCSP_SLOT_WORD_D2R, the first EG word.
#define SCSP_SLOT_WORD_EG1	SCSP_SLOT_WORD_D2R
/// @brief Alias for SCSP_SLOT_WORD_LPSLNK, which holds RR.
#define SCSP_SLOT_WORD_RR	SCSP_SLOT_WORD_LPSLNK
/// @brief Alias for SCSP_SLOT_WORD_LPSLNK, the second EG word.
#define SCSP_SLOT_WORD_EG2	SCSP_SLOT_WORD_LPSLNK
/// @brief Alias for SCSP_SLOT_WORD_STWINH, which holds TL.
#define SCSP_SLOT_WORD_TL	SCSP_SLOT_WORD_STWINH
/// @brief Alias for SCSP_SLOT_WORD_OCT, which holds OCT and FNS.
#define SCSP_SLOT_WORD_OCT_FNS	SCSP_SLOT_WORD_OCT
/// @brief Alias for SCSP_SLOT_WORD_OCT, which holds FNS.
#define SCSP_SLOT_WORD_FNS	SCSP_SLOT_WORD_OCT
/// @brief Alias for SCSP_SLOT_WORD_LFORE, the LFO word.
#define SCSP_SLOT_WORD_LFO	SCSP_SLOT_WORD_LFORE
/// @brief Alias for SCSP_SLOT_WORD_ISEL, which holds IMXL.
#define SCSP_SLOT_WORD_IMXL	SCSP_SLOT_WORD_ISEL
/// @brief Alias for SCSP_SLOT_WORD_DISDL, which holds the pan fields.
#define SCSP_SLOT_WORD_PAN	SCSP_SLOT_WORD_DISDL

/* Word 0's fields this API writes by itself (p. 35-37; their bits: map.h's scsp_slot_regs_t). */

/// @brief KYONEX, written 1 to key every slot on or off by its own KYONB; it needs no 0 after (p. 35).
#define SCSP_SLOT_KYONEX		0x1000U
/// @brief KYONB, the slot's key: 1 on, 0 off (p. 35, Table 4.10).
#define SCSP_SLOT_KYONB			0x0800U
/// @brief Word 0's bits above KYONB: KYONEX and three that hold nothing, written as 0 by every call but
/// scsp_slot_kyonex_execute(), so none of them keys the slots.
#define SCSP_SLOT_WORD0_EXECUTE_MASK	0xF000U
/// @brief SA[19:16] in word 0 (p. 37: SA is 20 bits).
#define SCSP_SLOT_SA_HIGH_MASK		0x000FU
/// @brief Left-shift count (16) that places SA[19:16] above SA[15:0].
#define SCSP_SLOT_SA_HIGH_SHIFT		16
/// @brief SA[15:0] in word 1.
#define SCSP_SLOT_SA_LOW_MASK		0xFFFFU

/// @brief The SCSP's registers from the SH-2 (scu/map.h's SCSP(): 25B00000H, SCU User's Manual Figure 1.5).
#define SCSP_IOREGS			((volatile scsp_ioregs_t *)SCSP(0x00000000))

/// @brief A word of slot @p slot.
/// @param slot The slot, 0 to 31.
/// @param word The word, 0 to 11 (SCSP_SLOT_WORD_*).
/// @return The 16-bit value of the requested word.
///
/// ### Example
/// @code{.c}
/// uint16_t word = scsp_slot_word_get(0, SCSP_SLOT_WORD_KYONEX);
/// @endcode
static inline __always_inline uint16_t
scsp_slot_word_get(uint8_t slot, uint8_t word)
{
	assert(slot < SCSP_SLOT_COUNT);
	assert(word < SCSP_SLOT_WORD_COUNT);

	return SCSP_IOREGS->slots[slot].regs.buffer[word];
}

/// @brief Writes a word of slot @p slot.
/// @param slot  The slot, 0 to 31.
/// @param word  The word, 0 to 11 (SCSP_SLOT_WORD_*).
/// @param value What to write. In word 0 its bits 15-12 are written as 0: KYONEX keys every slot, and only
/// scsp_slot_kyonex_execute() writes it.
///
/// ### Example
/// @code{.c}
/// scsp_slot_word_set(0, SCSP_SLOT_WORD_LSA, 0x0080);
/// @endcode
static inline __always_inline void
scsp_slot_word_set(uint8_t slot, uint8_t word, uint16_t value)
{
	assert(slot < SCSP_SLOT_COUNT);
	assert(word < SCSP_SLOT_WORD_COUNT);

	if (word == SCSP_SLOT_WORD_KYONEX) {
		value &= (uint16_t)~SCSP_SLOT_WORD0_EXECUTE_MASK;
	}

	SCSP_IOREGS->slots[slot].regs.buffer[word] = value;
}

/// @brief Slot @p slot's start address, SA[19:0]: word 0's low four bits and word 1 (p. 37).
/// @param slot The slot, 0 to 31.
/// @return The 20-bit start address SA[19:0].
///
/// ### Example
/// @code{.c}
/// uint32_t sa = scsp_slot_sa_get(0);
/// @endcode
static inline __always_inline uint32_t
scsp_slot_sa_get(uint8_t slot)
{
	assert(slot < SCSP_SLOT_COUNT);

	const uint16_t sa_high = SCSP_IOREGS->slots[slot].regs.buffer[SCSP_SLOT_WORD_KYONEX];
	const uint16_t sa_low = SCSP_IOREGS->slots[slot].regs.buffer[SCSP_SLOT_WORD_SA];

	return ((uint32_t)(sa_high & SCSP_SLOT_SA_HIGH_MASK) << SCSP_SLOT_SA_HIGH_SHIFT) | sa_low;
}

/// @brief Sets slot @p slot's start address, SA[19:0] (p. 37). Word 0 keeps bits 11-4 (KYONB, SBCTL, SSCTL,
/// LPCTL, PCM8B) and gets bits 15-12 as 0.
/// @param slot The slot, 0 to 31.
/// @param sa The 20-bit start address SA[19:0] to write.
///
/// ### Example
/// @code{.c}
/// extern const uint32_t voice; // the sample's place in sound RAM, from 0, 20 bits
/// scsp_slot_sa_set(0, voice);
/// @endcode
static inline __always_inline void
scsp_slot_sa_set(uint8_t slot, uint32_t sa)
{
	assert(slot < SCSP_SLOT_COUNT);

	volatile uint16_t * const words = SCSP_IOREGS->slots[slot].regs.buffer;

	const uint16_t keep = (uint16_t)~(SCSP_SLOT_WORD0_EXECUTE_MASK | SCSP_SLOT_SA_HIGH_MASK);

	words[SCSP_SLOT_WORD_KYONEX] = (uint16_t)((words[SCSP_SLOT_WORD_KYONEX] & keep) |
	    ((sa >> SCSP_SLOT_SA_HIGH_SHIFT) & SCSP_SLOT_SA_HIGH_MASK));
	words[SCSP_SLOT_WORD_SA] = (uint16_t)(sa & SCSP_SLOT_SA_LOW_MASK);
}

/// @brief Slot @p slot's loop start, LSA, in samples from SA (p. 37-38).
/// @param slot The slot, 0 to 31.
/// @return The loop start LSA in samples from SA.
///
/// ### Example
/// @code{.c}
/// uint16_t lsa = scsp_slot_lsa_get(0);
/// @endcode
static inline __always_inline uint16_t
scsp_slot_lsa_get(uint8_t slot)
{
	assert(slot < SCSP_SLOT_COUNT);

	return SCSP_IOREGS->slots[slot].regs.buffer[SCSP_SLOT_WORD_LSA];
}

/// @brief Sets slot @p slot's loop start, LSA, in samples from SA (p. 37-38).
/// @param slot The slot, 0 to 31.
/// @param lsa The loop start in samples from SA to write.
///
/// ### Example
/// @code{.c}
/// scsp_slot_lsa_set(0, 0x0080);
/// @endcode
static inline __always_inline void
scsp_slot_lsa_set(uint8_t slot, uint16_t lsa)
{
	assert(slot < SCSP_SLOT_COUNT);

	SCSP_IOREGS->slots[slot].regs.buffer[SCSP_SLOT_WORD_LSA] = lsa;
}

/// @brief Slot @p slot's loop end, LEA, in samples from SA (p. 37-38).
/// @param slot The slot, 0 to 31.
/// @return The loop end LEA in samples from SA.
///
/// ### Example
/// @code{.c}
/// uint16_t lea = scsp_slot_lea_get(0);
/// @endcode
static inline __always_inline uint16_t
scsp_slot_lea_get(uint8_t slot)
{
	assert(slot < SCSP_SLOT_COUNT);

	return SCSP_IOREGS->slots[slot].regs.buffer[SCSP_SLOT_WORD_LEA];
}

/// @brief Sets slot @p slot's loop end, LEA, in samples from SA (p. 37-38).
/// @param slot The slot, 0 to 31.
/// @param lea The loop end in samples from SA to write.
///
/// ### Example
/// @code{.c}
/// scsp_slot_lea_set(0, 0x4000);
/// @endcode
static inline __always_inline void
scsp_slot_lea_set(uint8_t slot, uint16_t lea)
{
	assert(slot < SCSP_SLOT_COUNT);

	SCSP_IOREGS->slots[slot].regs.buffer[SCSP_SLOT_WORD_LEA] = lea;
}

/// @brief Keys every slot on or off, each by its own KYONB (p. 35): KYONEX is one bit for all the slots, written
/// in slot 0's word 0, and needs no 0 written after it. Slot 0's word 0 is read and written back with KYONEX set,
/// so its own fields and KYONB stay as they were.
///
/// ### Example
/// @code{.c}
/// scsp_slot_kyonex_execute();
/// @endcode
static inline __always_inline void
scsp_slot_kyonex_execute(void)
{
	volatile uint16_t * const word0 = &SCSP_IOREGS->slots[0].regs.buffer[SCSP_SLOT_WORD_KYONEX];

	*word0 = (uint16_t)((*word0 & (uint16_t)~SCSP_SLOT_WORD0_EXECUTE_MASK) | SCSP_SLOT_KYONEX);
}

/// @brief Slot @p slot's KYONB: whether the next KYONEX keys it on (p. 35, Table 4.10).
/// @param slot The slot, 0 to 31.
/// @return true if KYONB is set, false otherwise.
///
/// ### Example
/// @code{.c}
/// bool on = scsp_slot_kyonb_get(0);
/// @endcode
static inline __always_inline bool
scsp_slot_kyonb_get(uint8_t slot)
{
	assert(slot < SCSP_SLOT_COUNT);

	return (SCSP_IOREGS->slots[slot].regs.buffer[SCSP_SLOT_WORD_KYONEX] & SCSP_SLOT_KYONB) != 0;
}

/// @brief Sets slot @p slot's KYONB (p. 35, Table 4.10): true keys it on at the next KYONEX, false off. Word 0
/// keeps bits 10-0 and gets bits 15-12 as 0, so nothing is keyed here.
/// @param slot The slot, 0 to 31.
/// @param kyonb true to key on at the next KYONEX, false to key off.
///
/// ### Example
/// @code{.c}
/// scsp_slot_kyonb_set(0, true);
/// scsp_slot_kyonex_execute();
/// @endcode
static inline __always_inline void
scsp_slot_kyonb_set(uint8_t slot, bool kyonb)
{
	assert(slot < SCSP_SLOT_COUNT);

	volatile uint16_t * const word0 = &SCSP_IOREGS->slots[slot].regs.buffer[SCSP_SLOT_WORD_KYONEX];

	const uint16_t keep = (uint16_t)~(SCSP_SLOT_WORD0_EXECUTE_MASK | SCSP_SLOT_KYONB);

	*word0 = (uint16_t)((*word0 & keep) | (kyonb ? SCSP_SLOT_KYONB : 0));
}

/// @}

__END_DECLS

#endif /* !_JANUS_SCSP_SLOT_H_ */
