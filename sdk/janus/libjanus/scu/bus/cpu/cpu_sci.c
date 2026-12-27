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

/* stdout's line (#48) and the log's (#26): 9600 bit/s, 8 data bits, no parity, one stop bit. n = 0, and N by the
 * CPU's clock, B = clock / (128 x 4^n x (N + 1)) (SH7604 manual, 13.2.8, p. 349), which each horizontal resolution's
 * family sets (#1079):
 *
 *             NTSC                          PAL
 *   320 dots  26.8741 MHz  9,543  -0.59%    26.6874 MHz  9,477  -1.28%   N = 21
 *   352 dots  28.6364 MHz  9,727  +1.32%    28.4375 MHz  9,660  +0.62%   N = 22
 *
 * One N for both would be up to 4.9% off, past the 2.82% that leaves the 20% margin the manual asks for (p. 382).
 * The faster rates, 19200 and 38400, are 2.7% off at 320 dots, which leaves a receiver little room for its own error */
#define STDIO_SCI_CLOCK_DIV     CPU_SCI_CLOCK_DIV_4
#define STDIO_SCI_BRR_320       21
#define STDIO_SCI_BRR_352       22

/* A bit is 128 x 4^n x (N + 1) cycles (13.2.8, p. 349): 2,944 at most here. The manual's initialization
 * waits at least one bit time between setting BRR and setting TE (13.3.2, figure 13.4, step 4); a pass of the
 * wait's loop is a few instructions, at least two cycles */
#define STDIO_SCI_BIT_CYCLES    (128 * (STDIO_SCI_BRR_352 + 1))
#define STDIO_SCI_WAIT_PASSES   (STDIO_SCI_BIT_CYCLES / 2)

/* The character in TSR and the one in TDR, 10 bits each */
#define STDIO_SCI_SENT_PASSES   (2 * 10 * STDIO_SCI_BIT_CYCLES)

/* SCR's TIE and TE (13.2.6, pp. 339-340) */
#define SCR_TIE                 0x80
#define SCR_TE                  0x20
/* SSR's TEND (13.2.7, p. 344): the transmission ended */
#define SSR_TEND                0x04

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

static uint8_t
_stdio_brr_get(void)
{
    return (bios_clock_speed_get() == CPU_CLOCK_SPEED_28MHZ) ? STDIO_SCI_BRR_352 : STDIO_SCI_BRR_320;
}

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
        .baudrate    = _stdio_brr_get()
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

/* The two characters in the SCI leave at the rate they started at: a clock change in the middle of one spoils it. What
 * is still in the FIFO (cpu_sci_tx.c) waits, with TIE off, for __cpu_sci_stdio_clock_after. With TIE on
 * and lines left in the FIFO the master never came back from the boot ROM's routine (saturn-chevoz with BIOS 1.01a,
 * 27-12-2026). //? The TXI that comes meanwhile is the likely cause: it wasn't followed into the ROM
 *
 * Only for stdout's line as __cpu_sci_stdio_init set it: an SCI the program or the PC link set up is theirs, and its
 * rate too, so this returns 0 and nothing is touched. With TE off by the program (a silenced stdout) as well */
uint8_t
__cpu_sci_stdio_clock_before(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(15);

    const uint8_t scr = cpu_ioregs->scr;
    const bool stdio = ((scr & ~SCR_TIE) == SCR_TE) && (cpu_ioregs->smr == STDIO_SCI_CLOCK_DIV) &&
      (cpu_ioregs->brr == _stdio_brr_get());

    if (stdio) {
        cpu_ioregs->scr = SCR_TE;

        /* A pass is more than a cycle, so the wait is never cut short */
        for (uint32_t i = STDIO_SCI_SENT_PASSES; (i > 0) && ((cpu_ioregs->ssr & SSR_TEND) == 0); i--) {
        }
    }

    cpu_intc_mask_set(mask);

    return stdio ? scr : 0;
}

/* After the change, with what the one before gave. A handler that logged meanwhile has put TIE on again: its lines are in
 * the FIFO and a character of theirs may have gone out while the clock changed.
 *
 * //? What the line does while the boot ROM changes the clock isn't known: a receiver may see noise there */
void
__cpu_sci_stdio_clock_after(uint8_t scr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    if (scr == 0) {
        return;
    }

    const uint8_t mask = cpu_intc_mask_get();

    cpu_intc_mask_set(15);

    const uint8_t tie = (scr | cpu_ioregs->scr) & SCR_TIE;

    __cpu_sci_stdio_init();
    /* TDRE is 1 with TE just on, so TXI goes on with the FIFO */
    cpu_ioregs->scr = cpu_ioregs->scr | tie;

    cpu_intc_mask_set(mask);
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
