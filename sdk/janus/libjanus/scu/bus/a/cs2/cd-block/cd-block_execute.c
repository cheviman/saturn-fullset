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
/* Get Status, and the commands a SAROO carries out and doesn't answer (_unanswered()): Set CD Device Connection, Set
 * Filter Range, Subheader Conditions, Mode and Connection, Reset Selector, Calculate Actual Size, Set Sector Length and
 * Abort File. */
#define CODE_STATUS             0x00
#define CODE_CONNECT            0x30
#define CODE_FILTER_RANGE       0x40
#define CODE_FILTER_SUBHEADER   0x42
#define CODE_FILTER_MODE        0x44
#define CODE_FILTER_CONNECTION  0x46
#define CODE_SELECTOR_RESET     0x48
#define CODE_SIZE_CALCULATE     0x52
#define CODE_SECTOR_LENGTH      0x60
#define CODE_FILE_ABORT         0x75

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

/* cd-block-internal.h (#1023) */
void (*__cd_block_ahead_watch)(const cd_block_regs_t *) = NULL;

bool
cd_block_busy(void) {
    /* Is the CD-block busy? */
    return ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & CMOK) == 0x0000);
}

/* CR1 alone: reading it takes nothing from a command's answer, which CR4's read marks read, so it is safe beside a
 * posted command and a read in the background. */
int
cd_block_status_last_get(bool *answer)
{
    const uint8_t status = MEMORY_READ(16, CD_BLOCK(CR1)) >> 8;

    /* A refusal's byte, FFH, is no status, and a held block reads it too. */
    if (status == CD_STATUS_REJECT) {
        return CD_BLOCK_STATUS_NONE;
    }

    if (answer != NULL) {
        *answer = (status & CD_STATUS_PERI) == 0;
    }

    return status & CD_BLOCK_STATUS_CODE_MASK;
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

/* A SAROO (its firmware's saturn_cdc.c, 12-02-2026) sets CMOK for these with CR1-CR4 as the command before left them. If
 * that one was answered WAIT or REJECT, these look refused too, and so did every read that came after, since each begins
 * with Set Sector Length: a US Model 2 with a SAROO failed two files' opens in a row after a transfer of an empty
 * partition (sdk/tests/audio_stream's disc two, 23-12-2026, #991, Sebastian Toyos). */
static bool
_unanswered(uint16_t cr1)
{
    switch (cr1 >> 8) {
    case CODE_CONNECT:
    case CODE_FILTER_RANGE:
    case CODE_FILTER_SUBHEADER:
    case CODE_FILTER_MODE:
    case CODE_FILTER_CONNECTION:
    case CODE_SELECTOR_RESET:
    case CODE_SIZE_CALCULATE:
    case CODE_SECTOR_LENGTH:
    case CODE_FILE_ABORT:
        return true;
    default:
        return false;
    }
}

/* Sends a command and waits for its answer: false if the block doesn't give it. */
static bool
_command_run(const cd_block_regs_t *regs, cd_block_regs_t *status)
{
    _command_write(regs);

    if (!_answer_wait()) {
        return false;
    }

    _answer_read(status);

    return true;
}

int
cd_block_cmd_execute(struct cd_block_regs *regs, struct cd_block_regs *status)
{
    int error;

    /* What was read ahead is let go before a command that would meet it (#1023) */
    if (__cd_block_ahead_watch != NULL) {
        __cd_block_ahead_watch(regs);
    }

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

    if (!_command_run(regs, status)) {
        goto busy;
    }

    /* Verify if the command executed was successful */
    error = _answer_check(status);

    /* A refusal that may be the command before's (_unanswered()): Get Status, which every block answers, puts the drive's
     * own status in its place, and the command goes again, once. Each of these leaves the block the same however many
     * times it's sent, so a block that did refuse it is only asked twice. */
    if ((error != 0) && _unanswered(regs->cr1)) {
        const cd_block_regs_t refresh = { .hirq_mask = 0, .cr1 = CODE_STATUS << 8 };

        error = -1;
        if (_command_run(&refresh, status) && _command_run(regs, status)) {
            error = _answer_check(status);
        }
    }

busy:
    cpu_intc_mask_set(sr_mask);

    /* Command executed was successful */
    return error;
}

int
cd_block_cmd_post(struct cd_block_regs *regs)
{
    /* As cd_block_cmd_execute() (#1023) */
    if (__cd_block_ahead_watch != NULL) {
        __cd_block_ahead_watch(regs);
    }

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
