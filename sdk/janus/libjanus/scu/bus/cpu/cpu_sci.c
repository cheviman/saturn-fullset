/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Nikita Sokolov <hitomi2500@mail.ru>
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <bios.h>

#include <cpu/instructions.h>
#include <cpu/intc.h>
#include <cpu/sci.h>

#include <scu/ic.h>

#include <sys/callback-list.h>

#include "cpu-internal.h"

static void _eri_ihr_handler(void);
static void _rxi_ihr_handler(void);
static void _txi_ihr_handler(void);
static void _tei_ihr_handler(void);

#define IHR_INDEX_ERI 0
#define IHR_INDEX_RXI 1
#define IHR_INDEX_TXI 2
#define IHR_INDEX_TEI 3

/* stdout's line (#48) and the log's (#26): 9600 bit/s, 8 data bits, no parity, one stop bit. n = 0 and N = 22
 * are table 13.3's pair for a 28.7 MHz operating frequency, error 1.55% (SH7604 manual, p. 348), the rate the emulator's SCI
 * test measured (#149). The column's faster rates, 19200 and 38400, are 2.68% off, which leaves a receiver
 * little room for its own error */
#define STDIO_SCI_CLOCK_DIV     CPU_SCI_CLOCK_DIV_4
#define STDIO_SCI_BRR           22

/* A bit is 128 x 4^n x (N + 1) cycles: 2,944 at 9600 bit/s (sdk/tests/sci). The manual's initialization
 * waits at least one bit time between setting BRR and setting TE (13.3.2, figure 13.4, step 4); a pass of the
 * wait's loop is a few instructions, at least two cycles */
#define STDIO_SCI_BIT_CYCLES    (128 * (STDIO_SCI_BRR + 1))
#define STDIO_SCI_WAIT_PASSES   (STDIO_SCI_BIT_CYCLES / 2)

/* SCR's TIE and TE (13.2.6, pp. 339-340) */
#define SCR_TIE                 0x80
#define SCR_TE                  0x20

/* Weak: only a program that sends something links cpu_sci_tx.c */
extern bool __cpu_sci_tx_interrupt(void) __weak;

static callback_t _master_ihr_callbacks[4];
static callback_t _slave_ihr_callbacks[4];

static callback_t * const _ihr_callbacks[] = {
    _master_ihr_callbacks,
    _slave_ihr_callbacks
};

static callback_t *_ihr_callbacks_get(void);

static void _master_claim(void);

void
__cpu_sci_init(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    /* The master's only as the start's description says (sys_start.intc, #583) */
    if (__cpu_intc_start_writes()) {
        cpu_ioregs->vcra = (CPU_INTC_INTERRUPT_SCI_ERI << 8) | CPU_INTC_INTERRUPT_SCI_RXI;
        cpu_ioregs->vcrb = (CPU_INTC_INTERRUPT_SCI_TXI << 8) | CPU_INTC_INTERRUPT_SCI_TEI;

        cpu_sci_interrupt_priority_set(0);
    }

    const cpu_which_t which_cpu = cpu_dual_executor_get();

    /* The master's own four are set when a handler is given (_master_claim) or the log's FIFO starts
     * (__cpu_sci_txi_claim), not here (__cpu_intc_master_claim, #504) */
    if (which_cpu == CPU_MASTER) {
        cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_ERI + CPU_INTC_INTERRUPT_SLAVE_BASE,
          _eri_ihr_handler);
        cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_RXI + CPU_INTC_INTERRUPT_SLAVE_BASE,
          _rxi_ihr_handler);
        cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_TXI + CPU_INTC_INTERRUPT_SLAVE_BASE,
          _txi_ihr_handler);
        cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_TEI + CPU_INTC_INTERRUPT_SLAVE_BASE,
          _tei_ihr_handler);
    }

    for (uint32_t i = 0; i < 4; i++) {
        callback_init(&_master_ihr_callbacks[i]);
        callback_init(&_slave_ihr_callbacks[i]);
    }
}

/* stdout and stderr (libc/stdio/stdio.c, #48), the log and a crash's text (#26) go out through the SCI of the
 * CPU that writes them (cpu_sci_tx.c); this sets that CPU's SCI up for them, run by each CPU at its start: the
 * manual's initialization (13.3.2, figure 13.4), TE and RE off, the format and the rate, the clock source, one
 * bit time, and TE alone: stdin has no source, so the receiver stays off.
 *
 * //? The rate and the framing the cable takes are #1's and #2's: until they say, they are stdout's
 * //? Which of the two SH-2s' TxD pins reach a connector on the Saturn's board isn't known here: the
 * emulator's --sci-out shows both */
void
__cpu_sci_stdio_init(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const cpu_sci_cfg_t cfg = {
        .mode        = CPU_SCI_MODE_ASYNC,
        .length      = CPU_SCI_LENGTH_8_BITS,
        .parity      = CPU_SCI_PARITY_OFF,
        .parity_mode = CPU_SCI_PARITY_EVEN,
        .stop_bit    = CPU_SCI_1_STOP_BIT,
        .mp          = CPU_SCI_MP_OFF,
        .clock_div   = STDIO_SCI_CLOCK_DIV,
        .sck_config  = CPU_SCI_SCK_DONTCARE,
        .baudrate    = STDIO_SCI_BRR
    };

    /* TE and RE off first, then steps 1 and 2: SMR and BRR */
    cpu_sci_config_set(&cfg);

    /* Step 3: the clock source, the internal clock with SCK unused (CKE1 and CKE0 at 0), with RIE, TIE,
     * TEIE, MPIE, TE and RE at 0: cpu_sci_config_set clears TE and RE alone, and whatever else the BIOS left
     * in SCR would stay */
    cpu_ioregs->scr = 0x00;

    /* Step 4: one bit time, then TE */
    for (volatile uint32_t i = 0; i < STDIO_SCI_WAIT_PASSES; i++) {
    }

    cpu_ioregs->scr = SCR_TE;
}

void
cpu_sci_config_set(const cpu_sci_cfg_t *cfg)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint32_t reg_smr = ((cfg->mode & 0x01) << 7) |
      ((cfg->length & 0x01) << 6) |
      ((cfg->parity & 0x01) << 5) |
      ((cfg->parity_mode & 0x01) << 4) |
      ((cfg->stop_bit & 0x01) << 3) |
      ((cfg->mp & 0x01) << 2) |
      ((cfg->clock_div & 0x03) << 0);

    callback_t * const ihr_callbacks = _ihr_callbacks_get();
    callback_t * ihr_callback;

    if (cfg->ihr_eri != NULL) {
        /* Set interrupt handling routine */
        ihr_callback = &ihr_callbacks[IHR_INDEX_ERI];
        callback_set(ihr_callback, cfg->ihr_eri, NULL);
    }

    if (cfg->ihr_rxi != NULL) {
        /* Set interrupt handling routine */
        ihr_callback = &ihr_callbacks[IHR_INDEX_RXI];
        callback_set(ihr_callback, cfg->ihr_rxi, NULL);
    }

    if (cfg->ihr_txi != NULL) {
        /* Set interrupt handling routine */
        ihr_callback = &ihr_callbacks[IHR_INDEX_TXI];
        callback_set(ihr_callback, cfg->ihr_txi, NULL);
    }

    if (cfg->ihr_tei != NULL) {
        /* Set interrupt handling routine */
        ihr_callback = &ihr_callbacks[IHR_INDEX_TEI];
        callback_set(ihr_callback, cfg->ihr_tei, NULL);
    }

    if ((cfg->ihr_eri != NULL) || (cfg->ihr_rxi != NULL) || (cfg->ihr_txi != NULL) || (cfg->ihr_tei != NULL)) {
        _master_claim();
    }

    cpu_sci_disable();

    cpu_ioregs->smr = reg_smr;
    cpu_ioregs->brr = cfg->baudrate;
}

void
cpu_sci_with_dmac_enable(const cpu_sci_cfg_t *cfg)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    bool ihrs_used;
    ihrs_used = false;

    uint32_t reg_scr;
    reg_scr = ((cfg->sck_config & 0x03) << 0);

    if (cfg->ihr_rxi != NULL) {
        reg_scr |= 0x40;
        ihrs_used = true;
    }

    if (cfg->ihr_txi != NULL) {
        reg_scr |= 0x80;
        ihrs_used = true;
    }

    if (((cfg->mp & 0x01) == 0x01) && ihrs_used) {
        /* If interrupts are used in multiprocessor mode, enable the
         * corresponding bit */
        reg_scr |= 0x08;
    }

    if (ihrs_used) {
        _master_claim();
    }

    reg_scr |= 0x30; /* Enable RX & TX */

    cpu_ioregs->scr = reg_scr & 0xCF;
    /* TODO: Correctly wait for 1 SCI clock period here */
    cpu_instr_nop();
    cpu_instr_nop();
    cpu_instr_nop();
    cpu_ioregs->scr = reg_scr;
}

/* The master's four vectors, when the program asks for any of the SCI's interrupts: RIE turns RXI and ERI on
 * together (SH7604 hardware manual, SCR, 13.2.6, pp. 339-341), and a source without a handler of the program's goes
 * to Janus's, which clears its flag, as when Janus's start set all four (__cpu_intc_master_claim, #504) */
static void
_master_claim(void)
{
    __cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_ERI, _eri_ihr_handler);
    __cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_RXI, _rxi_ihr_handler);
    __cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_TXI, _txi_ihr_handler);
    __cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_TEI, _tei_ihr_handler);
}

void
__cpu_sci_txi_claim(void)
{
    __cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_TXI, _txi_ihr_handler);
}

static void __interrupt_handler
_eri_ihr_handler(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    callback_t * const ihr_callbacks = _ihr_callbacks_get();
    callback_t * const ihr_callback = &ihr_callbacks[IHR_INDEX_ERI];

    callback_call(ihr_callback);

    cpu_ioregs->ssr &= ~0x38;
}

static void __interrupt_handler
_rxi_ihr_handler(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    callback_t * const ihr_callbacks = _ihr_callbacks_get();
    callback_t * const ihr_callback = &ihr_callbacks[IHR_INDEX_RXI];

    callback_call(ihr_callback);

    cpu_ioregs->ssr &= ~0x40;
}

static void __interrupt_handler
_txi_ihr_handler(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    /* TIE cleared after the CPU took the request: there is nothing to send, and clearing TDRE below would send
     * the last character again */
    if ((cpu_ioregs->scr & SCR_TIE) == 0) {
        return;
    }

    /* The log's lines (#26), which clear TDRE or TIE themselves */
    if ((__cpu_sci_tx_interrupt != NULL) && __cpu_sci_tx_interrupt()) {
        return;
    }

    callback_t * const ihr_callbacks = _ihr_callbacks_get();
    callback_t * const ihr_callback = &ihr_callbacks[IHR_INDEX_TXI];

    callback_call(ihr_callback);

    cpu_ioregs->ssr &= ~0x80;
}

static void __interrupt_handler
_tei_ihr_handler(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    callback_t * const ihr_callbacks = _ihr_callbacks_get();
    callback_t * const ihr_callback = &ihr_callbacks[IHR_INDEX_TEI];

    callback_call(ihr_callback);

    cpu_ioregs->ssr &= ~0x04;
}

static callback_t *
_ihr_callbacks_get(void)
{
    const uint8_t which_cpu = cpu_dual_executor_get();

    return _ihr_callbacks[which_cpu];
}
