/*
 * Copyright (c) 2012 Theo Berkau
 * See LICENSE for details.
 *
 * Theo Beraku
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#include <cd-block.h>
#include <cpu/intc.h>

#include <stdbool.h>

#include "cd-block-internal.h"
#include "cd-block/cmd.h"

/* The commands' codes, CR1's high byte, that move data through the data port or take sectors out of a partition
 * (cd-block_cmds.c's): TOC (0x02), End Data Transfer (0x06), the subcode (0x20), Get Sector Data (0x61), Delete (0x62),
 * Get Then Delete (0x63), Put Sector Data (0x64) and Get File Info (0x73). */
#define CODE_TOC                0x02
#define CODE_DATA_END           0x06
#define CODE_SUBCODE            0x20
#define CODE_DATA_GET           0x61
#define CODE_DATA_GET_DELETE    0x63
#define CODE_DATA_PUT           0x64
#define CODE_FILE_INFO          0x73

/* The command sent by cd_block_cmd_post() and not collected (#951, Sebastian Toyos, 22-12-2026). Its answer stays in
 * CR1-CR4 until they are read; a command sent meanwhile reads it first, into status, for cd_block_cmd_collect().
 * transfer: the posted Get Then Delete Sector Data's data transfer isn't ended (cd_block_transfer_data_post()). Read
 * and written with every interrupt masked, by the master. */
static struct {
    volatile bool sent;
    volatile bool answered;
    volatile bool transfer;
    cd_block_regs_t status;
} _posted;

bool
cd_block_busy(void) {
    /* Is the CD-block busy? */
    return ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & CMOK) == 0x0000);
}

/* Waits for CMOK: false if it doesn't come. */
static bool
_answer_wait(void)
{
    for (uint32_t w = 0; w < 0x00240000; w++) {
        /* Check if we can continue */
        if (!cd_block_busy()) {
            break;
        }
    }

    return !cd_block_busy();
}

static void
_answer_read(cd_block_regs_t *status)
{
    status->cr1 = MEMORY_READ(16, CD_BLOCK(CR1));
    status->cr2 = MEMORY_READ(16, CD_BLOCK(CR2));
    status->cr3 = MEMORY_READ(16, CD_BLOCK(CR3));
    status->cr4 = MEMORY_READ(16, CD_BLOCK(CR4));
}

/* The answer of the posted command, kept for its collect. */
static void
_posted_answer(void)
{
    if (_posted.sent && !_posted.answered && _answer_wait()) {
        _answer_read(&_posted.status);
        _posted.answered = true;
    }
}

static void
_command_write(const cd_block_regs_t *regs)
{
    cd_block_hirq_clear(CMOK | regs->hirq_mask);

    MEMORY_WRITE(16, CD_BLOCK(CR1), regs->cr1);
    MEMORY_WRITE(16, CD_BLOCK(CR2), regs->cr2);
    MEMORY_WRITE(16, CD_BLOCK(CR3), regs->cr3);
    MEMORY_WRITE(16, CD_BLOCK(CR4), regs->cr4);
}

static int
_answer_check(const cd_block_regs_t *status)
{
    const uint16_t cd_status = status->cr1 >> 8;

    /* Checking if waiting or if command was rejected */
    if ((cd_status == CD_STATUS_REJECT) || ((cd_status & CD_STATUS_WAIT) != 0)) {
        return cd_status;
    }

    return 0;
}

static bool
_moves_data(uint16_t cr1)
{
    const uint8_t code = cr1 >> 8;

    return (code == CODE_TOC) || (code == CODE_DATA_END) || (code == CODE_SUBCODE) || (code == CODE_FILE_INFO) ||
        ((code >= CODE_DATA_GET) && (code <= CODE_DATA_PUT));
}

int
cd_block_cmd_execute(struct cd_block_regs *regs, struct cd_block_regs *status)
{
    int error;

    /* Disable interrupts */
    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(15);
    error = -1;

    /* A posted command's answer is read before this one overwrites it (#951) */
    _posted_answer();

    /* A data command would cross the posted transfer's words: refused (#951) */
    if (_posted.transfer && _moves_data(regs->cr1)) {
        error = CD_BLOCK_ERROR_POSTED;
        goto busy;
    }

    /* Check if we can continue */
    if (cd_block_busy()) {
        goto busy;
    }

    _command_write(regs);

    /* Wait */
    if (!_answer_wait()) {
        goto busy;
    }

    /* Read status */
    _answer_read(status);

    /* Verify if the command executed was successful */
    error = _answer_check(status);

busy:
    cpu_intc_mask_set(sr_mask);

    /* Command executed was successful */
    return error;
}

int
cd_block_cmd_post(struct cd_block_regs *regs)
{
    const uint8_t sr_mask = cpu_intc_mask_get();
    int error = -1;

    cpu_intc_mask_set(15);

    if (!_posted.sent && !cd_block_busy()) {
        _command_write(regs);
        _posted.sent = true;
        _posted.answered = false;
        /* Open with the interrupts still masked: a handler's data command right after the send is refused too */
        if ((regs->cr1 >> 8) == CODE_DATA_GET_DELETE) {
            _posted.transfer = true;
        }
        error = 0;
    }

    cpu_intc_mask_set(sr_mask);

    return error;
}

int
cd_block_cmd_collect(struct cd_block_regs *status)
{
    const uint8_t sr_mask = cpu_intc_mask_get();
    int error = -1;

    cpu_intc_mask_set(15);

    if (_posted.sent) {
        _posted_answer();
        _posted.sent = false;

        if (_posted.answered) {
            *status = _posted.status;
            error = _answer_check(status);
        }
    }

    cpu_intc_mask_set(sr_mask);

    return error;
}

bool
cd_block_cmd_answered(void)
{
    return !_posted.sent || _posted.answered || !cd_block_busy();
}

void
__cd_block_transfer_close(void)
{
    _posted.transfer = false;
}
