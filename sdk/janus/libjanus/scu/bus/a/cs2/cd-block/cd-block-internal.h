/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Theo Beraku
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#ifndef _CD_BLOCK_INTERNAL_H_
#define _CD_BLOCK_INTERNAL_H_

#include <scu-internal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cd-block/cmd.h>

#define CMOK (0x0001) /* Command dispatch possible */
#define DRDY (0x0002) /* Data transfer preparations complete */
#define CSCT (0x0004) /* Finished reading 1 sector */
#define BFUL (0x0008) /* CD buffer full */
#define PEND (0x0010) /* CD playback completed */
#define DCHG (0x0020) /* Disc change or tray open */
#define ESEL (0x0040) /* Selector settings processing complete */
#define EHST (0x0080) /* Host I/O processing complete */
#define ECPY (0x0100) /* Duplication/move processing complete */
#define EFLS (0x0200) /* File system processing complete */
#define SCDQ (0x0400) /* Subcode Q update completed */
#define MPED (0x0800) /* MPEG-related processing complete */
#define MPCM (0x1000) /* MPEG action uncertain */
#define MPST (0x2000) /* MPEG interrupt status report */

typedef struct cd_block_regs {
    uint16_t dtr;
    uint16_t hirq;
    uint16_t hirq_mask;
    uint16_t cr1;
    uint16_t cr2;
    uint16_t cr3;
    uint16_t cr4;
} cd_block_regs_t;

/* CD-block */
#define DTR       0x0000UL
#define HIRQ      0x0008UL
#define HIRQ_MASK 0x000CUL
#define CR1       0x0018UL
#define CR2       0x001CUL
#define CR3       0x0020UL
#define CR4       0x0024UL

extern int cd_block_cmd_execute(struct cd_block_regs *, struct cd_block_regs *);

/* cd_block_cmd_execute() in two calls (#951, cd-block_execute.c): post sends the command and returns, -1 while the
 * block is busy or a posted command wasn't collected; collect waits for its answer and returns as execute does. */
extern int cd_block_cmd_post(struct cd_block_regs *);
extern int cd_block_cmd_collect(struct cd_block_regs *);
/* The posted Get Then Delete Sector Data's transfer is over: cd_block_cmd_post() opened it, and until this call the
 * data commands of others are refused (CD_BLOCK_ERROR_POSTED). */
extern void __cd_block_transfer_close(void);

/* Clears flags in HIRQ: writing 0 clears a bit and 1 leaves it. One write, with no read before: a flag that goes up
 * between a read and the write of what was read would be written 0, and lost unseen (#956). */
static inline void __always_inline
cd_block_hirq_clear(uint16_t flags)
{
    MEMORY_WRITE(16, CD_BLOCK(HIRQ), (uint16_t)~flags);
}

/* The status byte's code, under its flags (cd-block/cmd.h). */
#define CD_BLOCK_STATUS_CODE_MASK (0x0F)

/* Whether a drive with this status byte has stopped: it reads no more by itself. */
static inline bool __always_inline
__cd_block_status_stopped(uint8_t status)
{
    switch (status & CD_BLOCK_STATUS_CODE_MASK) {
    case CD_STATUS_BUSY:
    case CD_STATUS_PLAY:
    case CD_STATUS_SEEK:
    case CD_STATUS_SCAN:
    case CD_STATUS_RETRY:
        return false;
    default:
        return true;
    }
}

/* The looks at the drive while it stops (codec/stream.c's HALT_TRIES, about 80 ms on the native). //? How long the
 * console's drive takes to stop isn't measured. */
#define CD_BLOCK_HALT_TRIES (200)

/* Pauses the drive and looks at it until it says it stopped, a bounded number of times, so that no sector still on its
 * way comes after (cd-block_cdda.c). */
extern void __cd_block_drive_halt(void);

/* Returned by __cd_block_sectors_take() with goes_on: the drive stopped before the sectors came. */
#define CD_BLOCK_ERROR_STOPPED (-0x1FF)

/* The sectors of a Play under way, count of them from partition 0, into buffer as cd_block_bytes_read() gives them
 * (cd-block_init.c). ready is how many the partition is known to hold, kept from a call to the next. goes_on: the Play is
 * of a call before, so a stopped drive with none to give is told with CD_BLOCK_ERROR_STOPPED. */
extern int __cd_block_sectors_take(uint32_t offset, uint8_t *buffer, uint32_t length, uint32_t count, uint8_t *sector,
  uint32_t *ready, bool goes_on);

/* What sees each command before it goes, while a read has the drive ahead of the program (cd-block_ahead.c, #1023), or
 * NULL: called with the command, which may be another's and find that read's sectors; or with NULL, to end it. A pointer,
 * so a program that never reads ahead has none of that code. */
extern void (*__cd_block_ahead_watch)(const struct cd_block_regs *);

static inline void __always_inline
__cd_block_ahead_end(void)
{
    if (__cd_block_ahead_watch != NULL) {
        __cd_block_ahead_watch(NULL);
    }
}

/* cd-block_read.c's: the disc's end read from the TOC while the program loads, for cd_read_start() not to wait for it
 * in a frame (#1179). Weak, so a program with no background read sends no command for it. */
extern void __cd_read_disc_end_ask(void) __attribute__((weak));

/* What marks the disc in the drive, for a caller that keeps something it read from it (cdfs_path.c, #942): the same
 * number while the disc can't have changed, and 0 when nothing says so and nothing may be kept. */
extern uint32_t __cd_block_disc_mark_get(void);

/* The same whether there is a read hook or not: for what a program asked to be kept, saying by it that the sectors are
 * the disc's with its hook too (cdfs_index_make(), #1115). */
extern uint32_t __cd_block_disc_mark_any_get(void);

/* What a turn of cd_block_words_read's loop takes, in words */
#define CD_BLOCK_WORDS_TURN 8

/* Reads count words out of the data port, 16 bits a read: 8 a turn while there are, since a turn's own instructions
 * are not the bus's time (#942). */
static inline void __always_inline
cd_block_words_read(uint16_t *words, uint32_t count)
{
    for (; count >= CD_BLOCK_WORDS_TURN; count -= CD_BLOCK_WORDS_TURN) {
        words[0] = MEMORY_READ(16, CD_BLOCK(DTR));
        words[1] = MEMORY_READ(16, CD_BLOCK(DTR));
        words[2] = MEMORY_READ(16, CD_BLOCK(DTR));
        words[3] = MEMORY_READ(16, CD_BLOCK(DTR));
        words[4] = MEMORY_READ(16, CD_BLOCK(DTR));
        words[5] = MEMORY_READ(16, CD_BLOCK(DTR));
        words[6] = MEMORY_READ(16, CD_BLOCK(DTR));
        words[7] = MEMORY_READ(16, CD_BLOCK(DTR));
        words += CD_BLOCK_WORDS_TURN;
    }

    for (; count > 0; count--) {
        *words++ = MEMORY_READ(16, CD_BLOCK(DTR));
    }
}

#endif /* !_CD_BLOCK_INTERNAL_H_ */
