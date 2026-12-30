/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <string.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/instructions.h>

#include <scu/dma.h>
#include <watch.h>

#include <sys/callback-list.h>

#include <scu-internal.h>

#define SCU_MASK_MASK   (SCU_IC_MASK_LEVEL_0_DMA_END |                         \
                         SCU_IC_MASK_LEVEL_1_DMA_END |                         \
                         SCU_IC_MASK_LEVEL_2_DMA_END |                         \
                         SCU_IC_MASK_DMA_ILLEGAL)
#define SCU_MASK_UNMASK (SCU_IC_MASK_ALL & ~SCU_MASK_MASK)

#define LEVEL_STATE_IDLING  0x00
#define LEVEL_STATE_WORKING 0x01

static struct level_state {
    volatile uint32_t flags[3];
    /* A transfer started whose end hasn't called the callback yet (#863): _scu_dma_level_end */
    volatile uint32_t armed[3];
    callback_t callbacks[3];
} _level_state __uncached;

/* The text of a refused transfer: the reason, then the addresses and the count in hex */
#define REFUSAL_TEXT_SIZE 160
#define HEX_DIGITS        8

static void _scu_dma_level0_handler(void);
static void _scu_dma_level1_handler(void);
static void _scu_dma_level2_handler(void);

/* What the asserts of a refused transfer say (#1154). No printf: scu_dma.c is in every program. A program built
 * without the asserts' words has none of this (__janus_assert_words) */
__janus_assert_words(
static const char * const _refusal_texts[] = {
    [SCU_DMA_REFUSAL_NONE]              = "",
    [SCU_DMA_REFUSAL_SOURCE]            = "the SCU's DMA doesn't reach the source",
    [SCU_DMA_REFUSAL_DESTINATION]       = "the SCU's DMA doesn't reach the destination",
    [SCU_DMA_REFUSAL_DESTINATION_A_BUS] = "the SCU's DMA may not write the A-bus",
    [SCU_DMA_REFUSAL_SAME_BUS]          = "the SCU's DMA needs the two ends on two buses",
    [SCU_DMA_REFUSAL_LENGTH]            = "the SCU's DMA doesn't take this size",
    [SCU_DMA_REFUSAL_TABLE]             = "the SCU's DMA doesn't reach the indirect table",
    [SCU_DMA_REFUSAL_TABLE_ALIGN]       = "the SCU's DMA wants the indirect table on 32 bytes"
};

static char _refusal_text[REFUSAL_TEXT_SIZE];

static char *
_text_put(char *at, const char *text)
{
    while ((*text != '\0') && (at < &_refusal_text[REFUSAL_TEXT_SIZE - 1])) {
        *at++ = *text++;
    }

    *at = '\0';

    return at;
}

static char *
_hex_put(char *at, const char *name, uint32_t value)
{
    char digits[HEX_DIGITS + 1];

    for (uint32_t i = 0; i < HEX_DIGITS; i++) {
        digits[i] = "0123456789ABCDEF"[(value >> (4 * (HEX_DIGITS - 1 - i))) & 0x0F];
    }

    digits[HEX_DIGITS] = '\0';

    return _text_put(_text_put(at, name), digits);
}
)

scu_dma_refusal_t __noinline
__scu_dma_refusal(uintptr_t dst, uintptr_t src, size_t len, size_t len_max)
{
    return scu_dma_refusal_get(dst, src, len, len_max);
}
#ifndef NDEBUG /* With it nothing calls this, and its reference alone would link the assert (#1149) */
void __noreturn
__scu_dma_refused(const char *func, scu_dma_refusal_t refusal, uintptr_t dst, uintptr_t src, size_t len)
{
    const char *why = "";

    __janus_assert_words(
        char *at = _text_put(_refusal_text, _refusal_texts[refusal]);

        if ((refusal == SCU_DMA_REFUSAL_TABLE) || (refusal == SCU_DMA_REFUSAL_TABLE_ALIGN)) {
            (void)_hex_put(at, ": table 0x", dst);
        } else {
            at = _hex_put(at, ": source 0x", src);
            at = _hex_put(at, ", destination 0x", dst);
            (void)_hex_put(at, ", size 0x", len);
        }

        why = _refusal_text;
    )

    (void)refusal;
    (void)dst;
    (void)src;
    (void)len;

    /* What assert calls, picolibc's name for it (#48) */
    __janus_assert_fail(func, why);
}
#endif /* !NDEBUG */
/* A handle's transfer as the level would run it: in direct mode DxR, DxW and DxC, 0 there being the register's
 * largest; in indirect mode the table at DxW, whose entries are not looked at, since they may be written after. With
 * NDEBUG nothing is checked, as with assert() */
static inline void __always_inline
_handle_check(scu_dma_level_t level __unused, const scu_dma_handle_t *handle __unused)
{
#ifndef NDEBUG
    if ((handle->dnmd & SCU_DMA_DNMD_MOD) != 0) {
        const scu_dma_refusal_t refusal = scu_dma_table_refusal_get(handle->dnw);

        if (refusal != SCU_DMA_REFUSAL_NONE) {
            __scu_dma_refused("scu_dma_config_set", refusal, handle->dnw, 0, 0);
        }

        return;
    }

    const size_t len_max = (level == 0) ? SCU_DMA_DIRECT_LEN_MAX_LEVEL_0 : SCU_DMA_DIRECT_LEN_MAX_LEVEL_1_2;
    const size_t len = (handle->dnc != 0) ? handle->dnc : len_max;

    __scu_dma_check("scu_dma_config_set", handle->dnw, handle->dnr, len, len_max);
#endif /* !NDEBUG */
}

void
__scu_dma_init(void)
{
    scu_dma_stop();

    scu_ic_ihr_set(SCU_IC_INTERRUPT_LEVEL_0_DMA_END, _scu_dma_level0_handler);
    scu_ic_ihr_set(SCU_IC_INTERRUPT_LEVEL_1_DMA_END, _scu_dma_level1_handler);
    scu_ic_ihr_set(SCU_IC_INTERRUPT_LEVEL_2_DMA_END, _scu_dma_level2_handler);

    scu_dma_illegal_clear();

    for (scu_dma_level_t level = 0; level <= 2; level++) {
        _level_state.flags[level] = LEVEL_STATE_IDLING;
        _level_state.armed[level] = 0;

        callback_init(&_level_state.callbacks[level]);
    }

    scu_ic_mask_chg(SCU_MASK_UNMASK, SCU_IC_MASK_NONE);
}

void
scu_dma_level_fast_start(scu_dma_level_t level)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    /* Before the start: its end can't come first. An end request held from the transfer before is taken in between
     * only with SR's mask down, and SR's mask down took it already, so none comes in between (#863) */
    _level_state.armed[level] = 1;

    scu_ioregs->levels[level].dnen = SCU_DMA_DNEN_EN | SCU_DMA_DNEN_GO;
}

void
scu_dma_level_start(scu_dma_level_t level)
{
    if (level == 2) {
        /* To avoid malfunctions, avoid enabling DMA level 2 while DMA level 1
         * is still running. */

        scu_dma_level_wait(1);
    }

    scu_dma_level_wait(level);
    scu_dma_level_fast_start(level);
}

void
scu_dma_level_stop(scu_dma_level_t level)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    scu_ioregs->levels[level].dnen = 0x00000000;

    _level_state.flags[level] = LEVEL_STATE_IDLING;
    _level_state.armed[level] = 0;
}

void
scu_dma_level_wait(scu_dma_level_t level)
{
    assert(level <= 2);

    WATCH_SCOPE("scu_dma_level_wait: a DMA");

    while (true) {
        if (_level_state.flags[level] != LEVEL_STATE_WORKING) {
            return;
        }

        if ((scu_dma_level_busy(level)) == 0x00000000) {
            _level_state.flags[level] = LEVEL_STATE_IDLING;

            return;
        }
    }
}

void
scu_dma_config_buffer(scu_dma_handle_t *handle, const scu_dma_level_cfg_t *cfg)
{
    assert(cfg != NULL);

    assert(handle != NULL);

    /* Clear mode, starting factor and update bits */
    handle->dnmd &= ~(SCU_DMA_DNMD_MOD | SCU_DMA_DNMD_RUP | SCU_DMA_DNMD_WUP | SCU_DMA_DNMD_FT_MASK);

    switch (cfg->mode & 0x01) {
    case SCU_DMA_MODE_DIRECT:
        assert(cfg->xfer.direct.len != 0x00000000);
        assert(cfg->xfer.direct.dst != 0x00000000);
        assert(cfg->xfer.direct.src != 0x00000000);

        /* The absolute address must not be cached */
        handle->dnw = CPU_CACHE_THROUGH | cfg->xfer.direct.dst;
        /* The absolute address must not be cached */
        handle->dnr = CPU_CACHE_THROUGH | cfg->xfer.direct.src;

        /* Level 0 is able to transfer 1MiB
         * Level 1 is able to transfer 4KiB
         * Level 2 is able to transfer 4KiB */
        handle->dnc = cfg->xfer.direct.len;
        break;
    case SCU_DMA_MODE_INDIRECT:
        assert(cfg->xfer.indirect != NULL);

        /* The absolute address must not be cached */
        handle->dnw = CPU_CACHE_THROUGH | (uintptr_t)cfg->xfer.indirect;
        handle->dnr = 0x00000000;
        handle->dnc = 0x00000000;
        handle->dnmd |= SCU_DMA_DNMD_MOD;
        break;
    }

    handle->dnad = cfg->stride & SCU_DMA_DNAD_WA_MASK;

    if (cfg->space != SCU_DMA_SPACE_BUS_A) {
        handle->dnad |= SCU_DMA_DNAD_RA;
    }

    handle->dnmd |= cfg->update & (SCU_DMA_DNMD_RUP | SCU_DMA_DNMD_WUP);
}

/* scu_dma_config_set() without its check, for a caller that has made it */
static inline void __always_inline
_config_set(scu_dma_level_t level, scu_dma_start_factor_t start_factor, const scu_dma_handle_t *handle)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    /* To avoid malfunctions, refrain from enabling DMA level 2 while
     * DMA level 1 is active */
    /* Two waits, each reading DSTA only for a level its flag gives as working (#812): in the frame's step (level 2,
     * level 1 idle) DSTA is read once already, and one read for both levels saves one only when both work. Tried
     * with one mask and one loop: 103 instructions on the frame's DMA path against 114, and more cycles in each of
     * 8 code layouts of intf_f1_6400's frame 689 (266-274 against 220-244): the path fetches its cache lines again
     * every field, 8 to 13 cycles each, and pays for those, not for its instructions. */
    if (level == 2) {
        scu_dma_level_wait(1);
    }

    scu_dma_level_wait(level);
    scu_dma_level_stop(level);

    _level_state.flags[level] = LEVEL_STATE_WORKING;

    scu_ioregs->levels[level].dnr  = handle->dnr;
    scu_ioregs->levels[level].dnw  = handle->dnw;
    scu_ioregs->levels[level].dnc  = handle->dnc;
    scu_ioregs->levels[level].dnad = handle->dnad;
    scu_ioregs->levels[level].dnmd = handle->dnmd | start_factor;

    if (start_factor != SCU_DMA_START_FACTOR_ENABLE) {
        _level_state.armed[level] = 1;

        scu_ioregs->levels[level].dnen = SCU_DMA_DNEN_EN;
    }
}

void
scu_dma_config_set(scu_dma_level_t level, scu_dma_start_factor_t start_factor,
  const scu_dma_handle_t *handle, scu_dma_callback_t callback __unused)
{
    assert(handle != NULL);
    assert(level <= 2);
    assert(start_factor <= 7);

    _handle_check(level, handle);
    _config_set(level, start_factor, handle);
}

/* scu_dma_transfer()'s handle */
static inline scu_dma_handle_t __always_inline
_transfer_handle(void *dst, const void *src, size_t len)
{
    /* The write address add value is the destination's (scu_dma_write_stride_get, as the frame's list since #788):
     * 2 bytes on the B-bus, whose writes are 16 bits with the value added after each, and 4 elsewhere (SCU User's
     * Manual, Table 3.3 and p. 43). Until #795 it was 2 for every destination, so a copy of more than 4 bytes into
     * work RAM-H didn't arrive whole on the console (spec/sgl/system.md, slTransferEntry; the native until #785) */
    return (scu_dma_handle_t){
        .dnr = CPU_CACHE_THROUGH | (uintptr_t)src,
        .dnw = (uintptr_t)dst,
        .dnc = len,
        .dnad = SCU_DMA_DNAD_RA | scu_dma_write_stride_get((uintptr_t)dst),
        .dnmd = SCU_DMA_DNMD_RUP | SCU_DMA_DNMD_WUP
    };
}

/* scu_dma_config_start() without its check */
static inline void __always_inline
_config_start(scu_dma_level_t level, const scu_dma_handle_t *handle, scu_dma_callback_t callback, void *work)
{
    /* First unmasked: a transfer still running on the level, or on level 1 for level 2, may be long (1000H bytes on
     * levels 1 and 2, 100000H on level 0), and the interrupts are taken meanwhile, its end's among them */
    if (level == 2) {
        scu_dma_level_wait(1);
    }

    scu_dma_level_wait(level);

    /* Then masked from the registers to the start (#838). The V-blank-in sets levels 1 and 2 up for its own transfers
     * (the frame's list on level 1, VDP2's registers on level 2: vdp_sync.c), and one that comes between this
     * caller's register writes and its start finds the level idle in DSTA, since nothing is running there yet: it
     * writes its own registers over these and starts them, and this start then starts the V-blank-in's again. This
     * caller's transfer never happens. Measured on the native, 600 fields of 64-byte copies a level, started
     * unmasked: 101 and 600 lost on level 1, 600 on level 2, none on level 0, which the V-blank-in doesn't use; none
     * on any level masked (#828). With each start held over a V-blank-in (sdk/tests/dma_list, dma_race), 600 of 600
     * lost on levels 1 and 2 unmasked, none masked. _config_set waits for the level again, masked: only for a
     * transfer an interrupt started since the wait above, which nothing can start again before this start */
    const uint32_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

    _config_set(level, SCU_DMA_START_FACTOR_ENABLE, handle);
    scu_dma_level_end_set(level, callback, work);
    scu_dma_level_fast_start(level);

    cpu_intc_mask_set(sr_mask);
}

/* For a caller that has had __scu_dma_refusal()'s answer (libsgl's DMA_ScuMemCopy): the check is made once a copy.
 * Made again here it was code enough to push the program's data out of the cache (sgl_dma, #1154) */
void
__scu_dma_transfer_checked(scu_dma_level_t level, void *dst, const void *src, size_t len)
{
    const scu_dma_handle_t dma_handle = _transfer_handle(dst, src, len);

    _config_start(level, &dma_handle, NULL, NULL);
}

void
scu_dma_transfer(scu_dma_level_t level, void *dst, const void *src, size_t len)
{
    const scu_dma_handle_t dma_handle = _transfer_handle(dst, src, len);

    assert(level <= 2);

    /* A count of 0 is the register's largest, so scu_dma_config_set can't tell it from one: refused here (#1154) */
#ifndef NDEBUG
    if (len == 0) {
        __scu_dma_refused("scu_dma_transfer", SCU_DMA_REFUSAL_LENGTH, (uintptr_t)dst, (uintptr_t)src, len);
    }
#endif /* !NDEBUG */

    scu_dma_config_start(level, &dma_handle, NULL, NULL);
}

void
scu_dma_config_start(scu_dma_level_t level, const scu_dma_handle_t *handle, scu_dma_callback_t callback, void *work)
{
    assert(handle != NULL);
    assert(level <= 2);

    _handle_check(level, handle);
    _config_start(level, handle, callback, work);
}

/* The end of a transfer with no callback of its own */
static void
_table_end(void *work __unused)
{
}

/* What scu_dma_config_start does for an indirect table, for the V-blank-in's handler alone: the interrupt mask at 15
 * there, so nothing comes between the waits, the registers and the start, and the level's end can't be taken before
 * the callback's slot is set. In one piece because that handler's cost is the lines it fetches, 8 to 16 cycles each,
 * not its instructions (#1001): vdp_frame's step, which made its tables and a handle every field and went through
 * scu_dma_config_set, scu_dma_level_wait twice, scu_dma_level_end_set and scu_dma_level_fast_start, took 650 cycles of
 * the handler, and with its tables kept and this 324 (sgl_system's intf_f2 disc, frame 900, by --profile).
 *
 * DSTA is read once: with the three levels stopped there is nothing to wait for, whatever their flags say, and with
 * any of them busy it is left to scu_dma_level_wait, level 1 before level 2. The table's end bit and its alignment are
 * the caller's (scu/dma.h, scu_dma_level_cfg_t). */
void
__scu_dma_table_start(scu_dma_level_t level, const scu_dma_xfer_t *table, uint32_t dst_stride)
{
    assert(level <= 2);
    assert(table != NULL);
    assert(cpu_intc_mask_get() >= CPU_INTC_PRIORITY_VBLANK_IN);

    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;
    volatile scu_dma_ioregs_t * const ioregs = &scu_ioregs->levels[level];

    if ((scu_ioregs->dsta & (SCU_DMA_DSTA_LEVEL0_BUSY | SCU_DMA_DSTA_LEVEL1_BUSY | SCU_DMA_DSTA_LEVEL2_BUSY)) != 0) {
        if (level == 2) {
            scu_dma_level_wait(1);
        }

        scu_dma_level_wait(level);
    } else if (level == 2) {
        /* As scu_dma_level_wait leaves a level that has stopped: its end interrupt may never come (libsgl's write of
         * IST after slIntFunction's function drops it), and scu_dma_level_unused_get reads the flag */
        _level_state.flags[1] = LEVEL_STATE_IDLING;
    }

    ioregs->dnen = 0x00000000;
    ioregs->dnr = 0x00000000;
    ioregs->dnw = CPU_CACHE_THROUGH | (uintptr_t)table;
    ioregs->dnc = 0x00000000;
    ioregs->dnad = SCU_DMA_DNAD_RA | dst_stride;
    ioregs->dnmd = SCU_DMA_DNMD_MOD | SCU_DMA_START_FACTOR_ENABLE;

    /* One store and not callback_set's pair: the end is held until the handler returns, and this one takes no work */
    _level_state.callbacks[level].handler = _table_end;

    _level_state.flags[level] = LEVEL_STATE_WORKING;
    _level_state.armed[level] = 1;

    ioregs->dnen = SCU_DMA_DNEN_EN | SCU_DMA_DNEN_GO;
}

void
scu_dma_transfer_wait(scu_dma_level_t level)
{
    assert(level <= 2);

    scu_dma_level_wait(level);
}

void
scu_dma_level_end_set(scu_dma_level_t level, scu_dma_callback_t callback,
    void *work)
{
    assert(level <= 2);
    /* The master's: a level's end interrupt reaches the master alone (SCU User's Manual figure 1.2, p. 3), and the
     * slot is read there without callback_shared_call's lock (#781, #794, vdp_sync.c's slots) */
    assert(cpu_dual_executor_get() == CPU_MASTER);

    /* Stored every time, an unchanged pair too (#812): the test that would skip it costs what the masked store
     * costs. Over 8 code layouts of intf_f1_6400 (frame 688 cold, 689 warm), the test reading the slot, past the
     * cache, took 111-115 cycles cold and 83-112 warm against the store's 90-92 and 53-67; with a cached copy of
     * whether the slot holds NULL, 76-79 and 55-75, a gain smaller than what an unused function added to this file
     * moved the V-blank-in (53-94 cycles later to slIntFunction()'s function, frame 688, 3 layouts). */
    callback_set(&_level_state.callbacks[level], callback, work);
}

scu_dma_level_t
scu_dma_level_unused_get(void)
{
    /* Unused: its flag idle, so nothing this library started on it has yet to end or to be waited for, and DSTA gives
     * it neither operating, standing by nor interrupted, so a transfer written to its registers past this library
     * isn't taken either (#828) */
    for (scu_dma_level_t level = 0; level < SCU_DMA_LEVEL_COUNT; level++) {
        if ((_level_state.flags[level] == LEVEL_STATE_IDLING) && (scu_dma_level_busy(level) == 0x00)) {
            return level;
        }
    }

    return -1;
}

// A level's end, unless DSTA still shows the level busy (#851). The end request of a transfer that ends while the
// master can't take it (SR's mask over the level's priority, or the V-blank-in) waits in the SH-2, which can't be made
// to drop it (#822), and is taken once the mask comes down: after the caller has waited for the level by DSTA
// (scu_dma_level_wait) and started the next transfer there, when it can be that one's. Taken as its end, it set the
// level idle and called the new transfer's callback while it still ran, and scu_dma_level_wait returned before its
// end. DSTA tells which: a level that reads interrupted, on standby or in operation (the flags scu_dma_level_wait
// reads, SCU User's Manual, DSTA, pp. 48-49) has a transfer still to end, whose own end request comes after this one
// is taken. Measured on the native (sdk/tests/dma_list, dma_stale: 200 passes a level, the stale request standing in
// IST in all 600): 0 wrong with the check; with da3bd122's handlers (dma_stale_old) all 600 wrong, the wait back
// before the copy's end and the callback run with the level busy and then again at its end.
// A level reads stopped in DSTA by the time its own end is taken, on the native and on the console: a 2 KB copy alone
// on each level, 20 with SR as it is and 20 with SR 15 until the copy has stopped, its end taken once every time and
// never with the level busy (US Model 2, sdk/tests/dma_list dma_stale 0.4.0's raw probe, 21-12-2026).
// And one end called back once (#863). On the console the stale request is not taken while the next transfer runs:
// both requests are taken after it has stopped, so DSTA can't tell them apart and the callback ran twice, at every
// pass on every level, with these handlers and with da3bd122's alike, IST never showing the held request (dma_stale
// 0.3.0 and 0.4.0, 21-12-2026). A start arms the level and the first end taken with the level stopped disarms it:
// the callback and the idle flag go with that one, and a second end before the next start does nothing.
//? Why the console holds the stale request past the next transfer's end is not known.
//? A level set up with a start factor other than "enable" may read standby between its transfers; if it does, its
//? ends are ignored here too, and its flag and callback no longer follow them. Not measured: no library caller does
//? that, and scu_dma_level_wait already waits on standby.
static inline void __always_inline
_scu_dma_level_end(scu_dma_level_t level, uint32_t busy)
{
    if (busy != 0x00000000) {
        return;
    }

    if (_level_state.armed[level] == 0) {
        return;
    }

    _level_state.armed[level] = 0;
    _level_state.flags[level] = LEVEL_STATE_IDLING;

    callback_call(&_level_state.callbacks[level]);
}

static void
_scu_dma_level0_handler(void)
{
    _scu_dma_level_end(0, scu_dma_level0_busy());
}

static void
_scu_dma_level1_handler(void)
{
    _scu_dma_level_end(1, scu_dma_level1_busy());
}

static void
_scu_dma_level2_handler(void)
{
    _scu_dma_level_end(2, scu_dma_level2_busy());
}
