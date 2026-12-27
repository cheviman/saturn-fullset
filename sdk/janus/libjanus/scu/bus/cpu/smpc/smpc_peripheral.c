/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <sys/queue.h>

#include <bios.h>

#include <cpu/cache.h>
#include <cpu/frt.h>
#include <cpu/intc.h>

#include <scu/ic.h>

#include <smpc/peripheral.h>
#include <smpc/rtc.h>
#include <smpc/smc.h>

#include <vdp2/tvmd.h>
#include <vdp-internal.h>

#include "smpc-internal.h"

/* IREG1 bit layout: P2MD1 P2MD0 P1MD1 P1MD0 PEN 0 OPE 0. A port mode of 00 is 15-byte, 01 is
 * 255-byte, 11 is 0-byte. PEN 1 returns peripheral data. OPE 1 means acquisition time NOT optimized
 * (ST-169 figure 3.8). */
#define IREG1_PEN         0x08
#define IREG1_OPE_OFF     0x02
#define IREG1_P1_15BYTE   0x00
#define IREG1_P1_255BYTE  0x10
#define IREG1_P2_15BYTE   0x00
#define IREG1_P2_255BYTE  0x40
#define IREG1_P1_0BYTE    0x30 /* the port is not accessed and left out of the result (figure 3.11) */
#define IREG1_P2_0BYTE    0xC0

/* IREG0 bit 0 asks for the SMPC status too (time, cartridge and area codes), and IREG2 is always F0H
 * for INTBACK (ST-169 figure 3.9). */
#define IREG0_STATUS      0x01
#define IREG2_INTBACK     0xF0

/* SR */
#define NPE               0x20 /* Remaining Peripheral Existence */
#define PDL               0x40 /* Peripheral Data Location */
#define SR_PERIPHERAL_DATA 0x80 /* The batch is peripheral data, not the SMPC's status */

/* IREG0 for INTBACK: the continue request (ST-169-R1 p.50) */
#define CONT              0x80

//ok, 03-12-2026
/* The fields an INTBACK has for its answer, counted at each VBLANK-IN from the one that issued it (#443). The INTBACK
 * that acquires peripheral data ends when the data gathering was not finished by V-BLANK-IN, meaning time ran out
 * (ST-169-R1 p.50, termination condition 2): its collection starts at V-BLANK-OUT (p.17), so an INTBACK the
 * VBLANK-IN handler issued is over, complete or not, by the next VBLANK-IN. One still pending then lost its answer
 * (an SMPC interrupt masked, or held by a handler past the time, as #437's was) and no more is coming.
 * The command table's maximum execution time, 320 msec (p.35), is the longer one the manual gives; it is not the
 * limit taken because p.50 is the condition of this use of the command, and p.17 has the status alone end ~300 us
 * after the issue. The drop also waits for SF ready (section 2.2): an INTBACK the SMPC still runs is never dropped,
 * whatever the count says. */
#define INTBACK_TIME_OVER_FIELDS 1

//ok, 16-12-2026
/* The window of the INTBACK sent after the VBLANK-IN callbacks (smpc_peripheral_intback_t's after_callbacks, #835):
 * with the acquisition time optimized, after 300 us from V-BLANK-IN, ending before V-BLANK-OUT (ST-169-R1
 * p.56; p.17 holds every command for those 300 us). */
#define INTBACK_VBLANK_IN_HOLD_US 300UL
/* The send itself, from the window's check to COMREG's write, with room. On the native the handler reads FRC some
 * 200 master cycles after V-BLANK-IN, and the write comes some 1000 cycles (37 us) after the callbacks' end (#835):
 * callbacks that end nearer V-BLANK-OUT than this send none. */
#define INTBACK_SEND_US 50UL
/* The V-BLANK-OUT's interrupt comes in the blank's last line (#899), and the VBLANK-IN's handler has it masked: a send
 * that lasts into it loses the interrupt (#486). NTSC's 63.5 us and PAL's 64, rounded up. */
#define INTBACK_LAST_LINE_US 64UL
#define US_PER_MS 1000UL

#define OREG_GET(x)     (_oreg_buf[_oreg_read][(x)])
/* SMEM1 in INTBACK's status (ST-169-R1 p.41) */
#define OREG_SMEM1      12
/* The status's OREGs: OREG0 to OREG15, SMEM4 the last (ST-169-R1 p.38 to 41) */
#define OREG_STATUS_COUNT 16
#define OREG_OFFSET(x)  (&_oreg_buf[_oreg_read][(x)])

/* 1st data byte of a peripheral's: its SATURN peripheral ID, the type and the data size */
#define PC_GET_TYPE(id)         (((id) >> 4) & 0x0F)
#define PC_GET_SIZE(id)         ((id) & 0x0F)

smpc_time_t __smpc_time;

/* SMEM as the last INTBACK read it, beside the time (smpc/smem.h's getters, #38) */
uint8_t __smpc_smem[SMPC_SMEM_SIZE];
bool __smpc_smem_read = false;

smpc_peripheral_port_t __smpc_peripheral_ports[2];

/* The forces' turn on the ports, and the collections the program has taken (smpc-internal.h, #1071) */
void (*volatile __smpc_port_turn)(void) = NULL;
volatile uint8_t __smpc_peripheral_takes = 0;

static volatile bool _collection_complete = false;
static volatile bool _intback_pending = false;
/* VBLANK-INs since the pending INTBACK was issued (INTBACK_TIME_OVER_FIELDS) */
static uint32_t _intback_fields = 0;
/* The next byte the SMPC's handler writes in _oreg_fill: 0 at an INTBACK's start, and again when one is dropped */
static volatile uint32_t _oreg_fill_offset = 0;
/* Counts the INTBACKs issued. The VBLANK-IN handler (level 15) can drop and issue one while it has preempted the
 * SMPC's (level 8, SCU User's Manual Table 2.1, p.27): the SMPC's handler that sees it changed leaves the new one's
 * offset and IREG0 alone (#443) */
static volatile uint8_t _intback_issue = 0;
static volatile uint8_t _continue_toggle = 0;

/* What every VBLANK-IN reads first, together in one line of the cache (16 bytes, as cpu/cache.h has it):
 * that handler's cost is the lines it fetches, 8 to 16 cycles each on the native, and these were in six (#1001).
 * - initialized: smpc_peripheral_init has started the collection;
 * - steady: below, "The steady way";
 * - guns_found: ports whose status said Stunner, which the next VBLANK-IN switches to SH-2 direct mode, or, where the
 *   program does it (smpc_peripheral_guns_auto_set, #948), looks at;
 * - iosel: the ports in direct mode with a gun; IOSEL is write-only (ST-169 p.7), so its bits are kept;
 * - intback_on, intback_deferred, intback_after: the INTBACK's stop and its place (smpc_peripheral_intback_enable and
 *   _set, #486, #835);
 * - vblank_in_frc and vblank_ins: the VBLANK-INs seen, and FRC at the last one that left its INTBACK to the
 *   callbacks' end (#835);
 * - due: the program's due callback, NULL for none (smpc_peripheral_intback_t, #948);
 * - intback_here: this VBLANK-IN has its INTBACK, by the due callback's answer (#948). A PC's pointer is wider. */
#define VBLANK_IN_LINE_BYTES 16

typedef struct smpc_blank {
        bool initialized;
        volatile bool steady;
        volatile uint8_t guns_found;
        uint8_t iosel;
        volatile bool intback_on;
        volatile bool intback_deferred;
        volatile bool intback_after;
        volatile bool intback_here;
        uint16_t vblank_in_frc;
        volatile uint16_t vblank_ins;
        bool (*volatile due)(void);
} __aligned(VBLANK_IN_LINE_BYTES) smpc_blank_t;

static smpc_blank_t _blank = { .intback_on = true, .intback_here = true };
_Static_assert((sizeof(void *) != 4) || (sizeof(smpc_blank_t) == VBLANK_IN_LINE_BYTES), "what every VBLANK-IN reads is in one line");

/* The OREG buffers: an INTBACK's status (time, cartridge code, area code, etc.) and then the peripheral data.
 *
 * Two of them (#423). The collection starts at VBLANK-OUT (ST-169, without acquisition time optimization), so its
 * result comes in during the display, and a program that runs at 60 frames a second processes it after the next
 * VBLANK-IN's handler has run. With one buffer that handler couldn't issue the INTBACK while the result was
 * unprocessed, and the pads were read every other field (measured on the native: Pong's presses showed 2 or 3
 * fields late by the field's parity). The handler fills _oreg_fill, the other one than the last complete
 * (_oreg_ready); smpc_peripheral_process() reads _oreg_read, the complete one it took. A collection that completes
 * before the program processed the one before replaces it: the newest pads win. */
static uint8_t *_oreg_buf[2];
/* Each one's bytes, and the data bytes kept of a peripheral (#919): the config's, taken by smpc_peripheral_init() */
static uint16_t _oreg_size = 0;
static uint8_t _data_size = 0;
static volatile uint8_t _oreg_fill = 0;
static volatile uint8_t _oreg_ready = 0;
static uint8_t _oreg_read = 0;

//ok, 23-12-2026
/* The steady way (smpc_peripheral_steady_set, #998): the program gets the collection that was whole at the last
 * VBLANK-IN, _oreg_whole, wherever in the field it asks. The INTBACK's collection is whole a third of a millisecond
 * after VBLANK-OUT (318 to 383 us with one pad, on the native), about where a loop that waits for the VDP1 reads, so
 * the newest one is this field's or the one before's by what the loop did first: measured, the same press showed in
 * one field or in the next, and 51 of 180 frames had no reading.
 * Two buffers are enough: the INTBACK of a VBLANK-IN fills the other one than the newest complete, which is the one
 * that VBLANK-IN takes here. */
static volatile bool _whole_new = false;
static volatile uint8_t _oreg_whole = 0;

static void _collection_hold(void);
static void _connectors_empty(uint32_t port_idx, uint32_t first);
static void _intback_vblank(void);
static smpc_peripheral_t *_peripheral_at(uint8_t **block);
static bool _port_0byte(uint8_t ireg1, uint32_t port_idx);
static uint32_t _port_peripherals(uint8_t status);
static const uint8_t *_peripheral_update(smpc_peripheral_port_t *per_port_parent,
    smpc_peripheral_t *peripheral, uint8_t port, const uint8_t *report, const uint8_t *end);

static void _system_manager_handler(void);

/* The Stunner (Virtua Gun), read in SH-2 direct mode as its bulletin says (#36): "Initialization", "Reading
 * Coordinates", "Reading Buttons", the ID section for SH2 direct mode and "2 Player Mode". */
#define PORT_LINES          0x7F /* PDR and DDR bits 6-0 (ST-169 p.7) */
#define PORT_PINS_INPUT     0x00 /* DDR: every pin an input */
#define PORT_PINS_LOW       0x00 /* PDR back to its value in SMPC control mode (smpc_peripheral_init) */
#define GUN_LINE_START      0x20 /* PDR bit 5 */
#define GUN_LINE_TRIGGER    0x10 /* PDR bit 4 */
#define MD_ID_TH            0x40 /* the ID check drives bit 6 (TH) as an output */
#define MD_ID_TH_LOW        0x00
#define MD_ID_BITS_32       0x0C /* ID3 and ID1 are bit 3 or bit 2 */
#define MD_ID_BITS_10       0x03 /* ID2 and ID0 are bit 1 or bit 0 */
#define MD_ID_3             0x08
#define MD_ID_2             0x04
#define MD_ID_1             0x02
#define MD_ID_0             0x01
#define MD_ID_STUNNER       0x0A
#define GUN_PORTS_BOTH      ((1 << MAX_PORTS) - 1)

/* The guns as the last V-blank read them; IOSEL and EXLE are write-only (ST-169 p.7), so their bits are kept,
 * the program's own beside them (smpc_port.c, #932); IOSEL's are in _blank. */
static smpc_peripheral_gun_t _guns[MAX_PORTS];
static uint8_t _exle = 0;
/* The port whose EXLE is on this frame (one at a time with a gun on each port) */
static uint8_t _gun_turn = 0;
/* The INTBACK's parameters and its stop (smpc_peripheral_intback_set and _enable, #486): Janus's own by default. */
static uint8_t _ireg0 = IREG0_STATUS;
static uint8_t _ireg1_base = IREG1_PEN | IREG1_OPE_OFF;
static bool _ports_15byte = false;
static void (*_intback_missed)(void) = NULL;
static void (*_intback_complete)(void) = NULL;
static void (*_intback_status_ready)(const uint8_t *oregs) = NULL;
/* Every INTBACK asks for the status (smpc_peripheral_intback_status_every_set(), #948) */
static volatile bool _status_every = false;
/* Whether a port that shows a Stunner is switched here, or by the program (smpc_peripheral_guns_auto_set(), #948) */
static volatile bool _guns_auto = true;
/* The next INTBACK asks for the status whatever _ireg0 says (smpc_peripheral_intback_status_request(), #932) */
static volatile bool _status_wanted = false;
/* OREG0 to OREG15 of the last processed INTBACK with the status (smpc_peripheral_status_get(), #932) */
static uint8_t _status_oregs[OREG_STATUS_COUNT];
static bool _status_read = false;
/* Whether each buffer's collection holds the SMPC's status (IREG0's bit 0 when it was issued): without it the
 * peripheral data's first batch is written from SMPC_OREGS on, where it goes after the status, and the status's
 * place keeps nothing to read. */
static volatile bool _oreg_status[2] = { true, true };
/* IREG1 of the INTBACK each buffer's collection answers: a port in 0-byte mode has no data in its result. One for each
 * (21-12-2026): with one for both, a result the program processed after the next VBLANK-IN had switched a Stunner's
 * port to 0-byte mode was read as if that port weren't in it, and port 2 took port 1's status. */
static volatile uint8_t _oreg_ireg1[2] = { 0, 0 };

static void _guns_vblank_in(void);
static void _gun_leave(uint32_t port_idx);

/* The driver's storage for the most the two ports can take: a multitap of MAX_PERIPHERALS on each, with
 * peripherals of 255 bytes, and each port's own entry, 14 peripherals in all. SMPC_PERIPHERAL_NO_MULTITAP()
 * (smpc/peripheral.h) gives the program's own config instead of this weak one, and the linker drops these (#919) */
typedef struct {
        smpc_peripheral_t peripheral;
        uint8_t previous_data[MAX_PERIPHERAL_DATA_SIZE + 1];
} peripheral_block_t;

/* Named as the buffers before #919 began, so that a program that places .bss._oreg_buf* and .bss._peripherals_memb*
 * elsewhere still does */
static uint8_t _oreg_buf_full[2][(MAX_PERIPHERALS * (MAX_PERIPHERAL_DATA_SIZE + 1)) + SMPC_OREGS];
static peripheral_block_t _peripherals_memb_full[MAX_PORTS * (MAX_PERIPHERALS + 1)];
static smpc_peripheral_t *_full_connectors[MAX_PORTS * MAX_PERIPHERALS];

const __weak struct __smpc_peripheral_config __smpc_peripheral_config = {
        &_oreg_buf_full[0][0], (uint8_t *)_peripherals_memb_full, _full_connectors, sizeof(_oreg_buf_full[0]), sizeof(peripheral_block_t),
        offsetof(peripheral_block_t, previous_data), MAX_PERIPHERAL_DATA_SIZE, false
};

//ok, 08-12-2026
/* The peripheral of each connector of a port's multitap, port 1's MAX_PERIPHERALS first (NULL with no multitap, the
 * config's), the same one INTBACK after INTBACK, so its previous bytes
 * are its own (#467). A multitap's port status gives its connectors, and each one's SATURN peripheral ID and data
 * follow in connector order, an empty connector's ID FFH with no data (ST-169-R1 figure 3.14 and table 3.7, pp.67-68;
 * figures 3.19 and 3.20, p.73; table 3.17, p.82): a connector is the place a pad's bytes belong to. Before, the
 * peripherals behind a multitap were freed and allocated again at every INTBACK, and a pad took as its previous bytes
 * those of whatever connector had last used its pool block (connector 4's on connector 1, measured by smpc_test).
 * Allocated once by smpc_peripheral_init(); the port's list holds the connected ones, in connector order. */
static smpc_peripheral_t **_connectors = NULL;

void
smpc_peripheral_init(void)
{
        const struct __smpc_peripheral_config * const config = &__smpc_peripheral_config;

        _oreg_buf[0] = config->oregs;
        _oreg_buf[1] = config->oregs + config->oregs_size;
        _oreg_size = config->oregs_size;
        _data_size = config->data_size;
        _connectors = config->connectors;

        if (config->ports_15byte) {
                _ports_15byte = true;
        }

        uint8_t *block = config->blocks;

        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                __smpc_peripheral_ports[port_idx].peripheral = _peripheral_at(&block);
                TAILQ_INIT(&__smpc_peripheral_ports[port_idx].peripherals);
                __smpc_peripheral_ports[port_idx].status = PORT_STATUS_NOTHING;
        }

        if (_connectors != NULL) {
                for (uint32_t connector = 0; connector < (MAX_PORTS * MAX_PERIPHERALS); connector++) {
                        _connectors[connector] = _peripheral_at(&block);
                }
        }

        /* Set both ports to "SMPC" control mode */
        __smpc_port_init();
        MEMORY_WRITE(8, SMPC(DDR1), 0x00);
        MEMORY_WRITE(8, SMPC(PDR1), 0x00);

        scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_SYSTEM_MANAGER);
        scu_ic_ihr_set(SCU_IC_INTERRUPT_SYSTEM_MANAGER, &_system_manager_handler);
        scu_ic_mask_chg(~SCU_IC_MASK_SYSTEM_MANAGER, SCU_IC_MASK_NONE);

        _blank.initialized = true;
}

void
smpc_peripheral_intback_set(const smpc_peripheral_intback_t *intback)
{
        assert(intback != NULL);

        /* Read by the VBLANK-IN's handler: changed with it held off, so one INTBACK has all of them */
        const uint8_t level = cpu_intc_mask_get();

        cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

        _ireg0 = intback->status ? IREG0_STATUS : 0x00;
        _ireg1_base = IREG1_PEN | (intback->optimized ? 0x00 : IREG1_OPE_OFF);
        _ports_15byte = intback->ports_15byte;
        _blank.intback_deferred = intback->deferred;
        _blank.intback_after = intback->after_callbacks;
        _intback_missed = intback->missed;
        _intback_complete = intback->complete;
        _blank.due = intback->due;
        _intback_status_ready = intback->status_ready;
        _blank.intback_here = true;

        cpu_intc_mask_set(level);
}

void
smpc_peripheral_intback_enable(bool on)
{
        _blank.intback_on = on;
}

void
smpc_peripheral_steady_set(bool on)
{
        const uint8_t level = cpu_intc_mask_get();

        cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

        /* Off: one held and not processed is a collection to process still, or the newer one that came after it */
        if (!on && _whole_new) {
                _whole_new = false;
                _collection_complete = true;
        }
        _blank.steady = on;

        cpu_intc_mask_set(level);
}

bool
smpc_peripheral_intback_enabled(void)
{
        return _blank.intback_on;
}

void
smpc_peripheral_intback_status_request(void)
{
        _status_wanted = true;
}

void
smpc_peripheral_intback_status_every_set(bool every)
{
        _status_every = every;
}

void
smpc_peripheral_guns_auto_set(bool janus)
{
        const uint8_t level = cpu_intc_mask_get();

        cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);
        /* A gun Janus had switched goes back to the SMPC: the next collection shows it to the program */
        for (uint32_t port_idx = 0; !janus && (port_idx < MAX_PORTS); port_idx++) {
                if ((_blank.iosel & (1 << port_idx)) != 0) {
                        _gun_leave(port_idx);
                }
        }
        _blank.guns_found = 0;
        _guns_auto = janus;
        cpu_intc_mask_set(level);
}

bool
smpc_peripheral_status_get(smpc_peripheral_status_t *status)
{
        assert(status != NULL);

        if (!_status_read) {
                return false;
        }

        (void)memcpy(status->oregs, _status_oregs, sizeof(status->oregs));

        return true;
}

/* The fields with more to do than a count and an INTBACK: a queued command, the steady way, a gun, no INTBACK. Apart
 * from the common one, which doesn't fetch it (#1001). What it returns is __smpc_peripheral_vblank_in's. */
static uint32_t __noinline
_vblank_in_whole(uint16_t vblank_in_frc)
{
        /* A queued command goes at the handler's end, 300 us from here, and this field's INTBACK after it (#932) */
        const bool queued = __smpc_smc_queued();

        if (queued) {
                _blank.vblank_in_frc = vblank_in_frc;
        }

        /* Before the program's callbacks, and whether or not this field has an INTBACK */
        _collection_hold();

        /* Stopped (smpc_peripheral_intback_enable): no INTBACK, and a pending one is left to its own end, or to
         * _intback_vblank's drop once the INTBACK is on again. Deferred: the program issues it
         * (smpc_peripheral_intback_issue). Not due: the program's frame goes on (smpc_peripheral_intback_t's due). */
        const bool goes = _blank.intback_on && !_blank.intback_deferred;

        _blank.intback_here = !goes || (_blank.due == NULL) || _blank.due();

        /* The guns: their latch and buttons belong to the frame that just ended. After the due callback, which sees the
         * guns as the VBLANK-IN before left them, as it does the INTBACK's peripherals */
        _guns_vblank_in();

        if (queued) {
                return _blank.vblank_ins;
        }

        if (!goes || !_blank.intback_here) {
                return 0;
        }

        if (_blank.intback_after) {
                return _blank.vblank_ins;
        }

        _intback_vblank();
        return 0;
}

/* The INTBACK of this VBLANK-IN, or, where it goes after the callbacks (smpc_peripheral_intback_t's after_callbacks),
 * the number to give __smpc_peripheral_vblank_in_after() once they end; 0 for none to give. */
uint32_t
__smpc_peripheral_vblank_in(uint16_t vblank_in_frc)
{
        // Without acquisition time optimization the INTBACK must go out between 300 us before
        // VBLANK-IN and VBLANK-OUT (ST-169); the VBLANK-IN handler is inside that window.
        if (!_blank.initialized) {
                return 0;
        }

        /* The window after the callbacks is counted from the handler's start (#835), where the handler reads FRC: the
         * VDP1's change goes before this step (#977). Kept only then, or with a queued command (_vblank_in_whole):
         * nothing else wants it */
        if (_blank.intback_after) {
                _blank.vblank_in_frc = vblank_in_frc;
        }

        /* 0 is "none to give": skipped when the count wraps */
        if (++_blank.vblank_ins == 0) {
                _blank.vblank_ins = 1;
        }

        if (__smpc_smc_queued() || _blank.steady || ((_blank.guns_found | _blank.iosel) != 0) ||
            !_blank.intback_on || _blank.intback_deferred) {
                return _vblank_in_whole(vblank_in_frc);
        }

        /* Not due: see _vblank_in_whole */
        if (_blank.due != NULL) {
                const bool here = _blank.due();

                _blank.intback_here = here;
                if (!here) {
                        return 0;
                }
        }

        if (_blank.intback_after) {
                return _blank.vblank_ins;
        }

        _intback_vblank();
        return 0;
}

/* Until 300 us from the VBLANK-IN, before which no command goes out but an INTBACK without the acquisition time
 * optimized (ST-169-R1 p.17). FRC counts from _blank.vblank_in_frc. */
static void
_vblank_in_hold(uint32_t count_1ms)
{
        /* Rounded up: the hold is a minimum */
        const uint32_t hold = ((INTBACK_VBLANK_IN_HOLD_US * count_1ms) + US_PER_MS - 1) / US_PER_MS;

        while ((uint16_t)(cpu_frt_count_get() - _blank.vblank_in_frc) < hold) {
        }
}

/* The INTBACK of the VBLANK-IN numbered field, at the end of its callbacks: sent in the window, or missed; before it,
 * a queued command (smpc_smc_queue, #932). */
void
__smpc_peripheral_vblank_in_after(uint32_t field)
{
        /* A VBLANK-IN that came inside the callbacks had its own handler for its field */
        if (field != _blank.vblank_ins) {
                return;
        }

        /* 0 with the FRT on an external clock: then TVSTAT alone says where the V blank ends, and no 300 us are
         * waited. */
        const uint32_t count_1ms = cpu_frt_count_1ms_get();

        /* Without a queued command at the VBLANK-IN, one a callback queued goes only where this field's INTBACK does,
         * as FRC wasn't read at the VBLANK-IN otherwise: _blank.vblank_in_frc is this field's in both cases (#932). */
        if (__smpc_smc_queued()) {
                _vblank_in_hold(count_1ms);

                const uint8_t queue_level = cpu_intc_mask_get();

                cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);
                __smpc_smc_queue_send();
                cpu_intc_mask_set(queue_level);
        }

        if (!_blank.intback_on || _blank.intback_deferred || !_blank.intback_here) {
                return;
        }

        const uint16_t elapsed = (uint16_t)(cpu_frt_count_get() - _blank.vblank_in_frc);
        /* With DISP 0 TVSTAT's VBLANK reads 1 all the time (ST-058-R2, TVSTAT, p.21): the V counter says it */
        const bool blank = vdp2_tvmd_display() ? vdp2_tvmd_vblank_in() : __vdp2_tvmd_vcount_blank();

        /* 0 in the exclusive monitor modes: then TVSTAT alone too. The FRT wraps every 19.5 ms: callbacks that long
         * are past their field, and TVSTAT still keeps a send inside a V blank. */
        const uint32_t vblank_us = __vdp2_tvmd_vblank_us();

        if (!blank || ((count_1ms != 0) && (vblank_us != 0) &&
                       (elapsed >= (((vblank_us - INTBACK_LAST_LINE_US - INTBACK_SEND_US) * count_1ms) / US_PER_MS)))) {
                if (_intback_missed != NULL) {
                        _intback_missed();
                }
                return;
        }

        if ((_ireg1_base & IREG1_OPE_OFF) == 0) {
                _vblank_in_hold(count_1ms);
        }

        const uint8_t level = cpu_intc_mask_get();

        cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);
        _intback_vblank();
        cpu_intc_mask_set(level);
}

void
smpc_peripheral_intback_issue(void)
{
        /* Neither deferred nor after the callbacks: the VBLANK-IN's handler issues it, and a second one would find
         * the first pending. */
        if (!_blank.initialized || !_blank.intback_on || (!_blank.intback_deferred && !_blank.intback_after)) {
                return;
        }

        /* At the VBLANK-IN handler's level, as _intback_vblank runs from it: the SMPC's handler (level 8) doesn't
         * come in between its writes. */
        const uint8_t level = cpu_intc_mask_get();

        cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);
        _intback_vblank();
        cpu_intc_mask_set(level);
}

/* The steady way's collection of the field that starts, at the VBLANK-IN's level (#998) */
static void
_collection_hold(void)
{
        if (_blank.steady && _collection_complete) {
                _oreg_whole = _oreg_ready;
                _collection_complete = false;
                _whole_new = true;
        }
}

/* The INTBACK of a frame: a pending one counted and dropped once its time is over, then the new one issued. From
 * the VBLANK-IN's handler, at its start or its end, or from smpc_peripheral_intback_issue at its level. */
static void
_intback_vblank(void)
{
        if (_intback_pending) {
                _intback_fields++;

                if (_intback_fields < INTBACK_TIME_OVER_FIELDS) {
                        return;
                }
        }
        // SF taken here, before anything is changed: a command of the slave's or one the program started holds the
        // SMPC, and this field's INTBACK is skipped. The claim makes one try at the other CPU's lock (smpc_smc.c, #745),
        // as this handler can't wait for the other CPU.
        if (!smpc_smc_claim(false)) {
                return;
        }
        if (_intback_pending) {
                /* Its time is over and the SMPC is ready: the answer is lost (#443). Before, nothing cleared
                 * _intback_pending and no INTBACK went out again for the rest of the program.
                 * A request of the lost INTBACK's the SH-2 hasn't taken (masked, or behind a handler) is reset with a
                 * 0 in IST (SCU User's Manual Table 3.8, p.59), so that the handler never reads the new INTBACK's
                 * OREGs as the rest of the old one. This field's level F handler runs over the SMPC's level 8.
                 * //? If the lost INTBACK's last batch (NPE 0) came just before this VBLANK-IN and waits behind it,
                 * that complete answer is dropped too: the manual doesn't say what SR reads after a time over, so it
                 * can't be told apart from a collection cut short. One field's pads, not measured on the console.
                 * //? The SCU bulletin's item 07 warns that writing IST can keep another bit from rising; which and
                 * when is not stated. */
                scu_ic_status_chg(~SCU_IC_IST_SYSTEM_MANAGER, SCU_IC_IST_NONE);
                _oreg_fill_offset = 0;
                _intback_pending = false;
        }

        uint8_t ireg1 = _ireg1_base;
        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                if (((_blank.iosel | __smpc_port_direct()) & (1 << port_idx)) != 0) {
                        /* A port in SH-2 direct mode goes in 0-byte mode (ST-169 figure 3.8's note) */
                        ireg1 |= (port_idx == 0) ? IREG1_P1_0BYTE : IREG1_P2_0BYTE;
                } else if (!_ports_15byte &&
                    (PORT_STATUS_MULTITAP_ID(__smpc_peripheral_ports[port_idx].status) != MULTITAP_ID_6P)) {
                        if (port_idx == 0) {
                                ireg1 |= IREG1_P1_255BYTE;
                        } else {
                                ireg1 |= IREG1_P2_255BYTE;
                        }
                }
        }

        // SF (taken above), then the parameters, then the command (ST-169 section 2.2, as smpc_smc_send does).
        const uint8_t ireg0 = _ireg0 | ((_status_wanted || _status_every) ? IREG0_STATUS : 0);

        _status_wanted = false;
        MEMORY_WRITE(8, IREG(0), ireg0);
        MEMORY_WRITE(8, IREG(1), ireg1);
        MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);
        MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

        _continue_toggle = CONT;
        // One that got whole since the VBLANK-IN (an INTBACK after the callbacks, or the program's own) is held now: the
        // buffer filled next is the other one than _oreg_ready, and may not be the one held (#998).
        _collection_hold();
        // The result goes to the buffer the program isn't reading: a complete one it hasn't processed stays whole.
        //? A program still in smpc_peripheral_process() at the VBLANK-IN after next could have its buffer filled
        // under it, but the SMPC's data comes after VBLANK-OUT, a whole blank later than the process at VBLANK-IN.
        _oreg_fill = _oreg_ready ^ 1;
        _oreg_status[_oreg_fill] = ((ireg0 & IREG0_STATUS) != 0);
        _oreg_ireg1[_oreg_fill] = ireg1;
        _oreg_fill_offset = _oreg_status[_oreg_fill] ? 0 : SMPC_OREGS;
        _intback_fields = 0;
        _intback_issue++;
        _intback_pending = true;
}

bool
smpc_peripheral_process(void)
{
        const uint8_t level = cpu_intc_mask_get();

        cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

        if (!(_blank.steady ? _whole_new : _collection_complete)) {
                cpu_intc_mask_set(level);
                return false;
        }

        if (_blank.steady) {
                _oreg_read = _oreg_whole;
                _whole_new = false;
        } else {
                _oreg_read = _oreg_ready;
                _collection_complete = false;
        }
        __smpc_peripheral_takes++;

        /* Taken here: a VBLANK-IN from now on may issue the INTBACK that fills the buffer held in the steady way */
        const bool status_read = _oreg_status[_oreg_read];
        const uint8_t ireg1 = _oreg_ireg1[_oreg_read];

        /* That INTBACK's bytes are copied by the SMPC's handler, held off until these are parsed (#998). The newest
         * collection's buffer isn't filled before the VBLANK-IN after next. */
        cpu_intc_mask_set((_blank.steady && (level < CPU_INTC_PRIORITY_SYSTEM_MANAGER)) ?
            CPU_INTC_PRIORITY_SYSTEM_MANAGER : level);

        /* Without the SMPC's status (smpc_peripheral_intback_t's status, #486) the time and SMEM stay as they were */
        if (status_read) {
                (void)memcpy(_status_oregs, OREG_OFFSET(0), sizeof(_status_oregs));
                _status_read = true;

                __smpc_time.year = (OREG_GET(1) << 8) | OREG_GET(2);
                __smpc_time.week_day = OREG_GET(3) >> 4;
                __smpc_time.month = OREG_GET(3) & 0x0F;
                __smpc_time.day = OREG_GET(4);
                __smpc_time.hours = OREG_GET(5);
                __smpc_time.minutes = OREG_GET(6);
                __smpc_time.seconds = OREG_GET(7);

                /* OREG12-15 are SMEM1-4 (ST-169-R1 p.41): kept for smpc_smem_get (#38) */
                for (uint32_t i = 0; i < SMPC_SMEM_SIZE; i++) {
                        __smpc_smem[i] = OREG_GET(OREG_SMEM1 + i);
                }
                __smpc_smem_read = true;
        }

        /* Peripheral data starts at offset 32 (OREG0) in the OREG buffer. Walked with a pointer of this function's own:
         * an index in a static, volatile until 21-12-2026, was read back and scaled at every byte. */
        const uint8_t *report = &OREG_GET(SMPC_OREGS);
        /* Past it a port reads as nothing connected: only a buffer sized for no multitap (#919) can be too short */
        const uint8_t * const end = &_oreg_buf[_oreg_read][_oreg_size];

        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                smpc_peripheral_port_t * const per_port =
                    &__smpc_peripheral_ports[port_idx];

                if (_port_0byte(ireg1, port_idx)) {
                        /* Left out of the result (ST-169 figure 3.11): its Stunner is read at VBLANK-IN */
                        per_port->peripheral->connected = 0;
                        per_port->peripheral->capacity = 0;
                        _connectors_empty(port_idx, 0);
                        continue;
                }

                const uint8_t status = (report < end) ? *report++ : PORT_STATUS_NOTHING;

                per_port->status = status;

                if (status == PORT_STATUS_STUNNER) {
                        _blank.guns_found |= 1 << port_idx;
                }

                uint32_t peripherals = _port_peripherals(status);

                if ((peripherals > 1) && (_connectors == NULL)) {
                        /* A multitap with no room for its connectors (#919): their data is stepped over, and the port
                         * reads as nothing connected */
                        for (; peripherals > 0; peripherals--) {
                                report = _peripheral_update(/* parent = */ NULL, per_port->peripheral, port_idx + 1,
                                    report, end);
                        }
                }

                if (peripherals <= 1) {
                        if (peripherals == 1) {
                                /* Update peripheral connected directly to the port */
                                report = _peripheral_update(/* parent = */ NULL, per_port->peripheral, port_idx + 1,
                                    report, end);
                        } else {
                                per_port->peripheral->connected = 0;
                        }
                        per_port->peripheral->capacity = 0;
                        _connectors_empty(port_idx, 0);
                        continue;
                }

                per_port->peripheral->capacity = peripherals;
                per_port->peripheral->port = port_idx + 1;
                per_port->peripheral->type = PORT_STATUS_MULTITAP_ID(status);
                per_port->peripheral->size = 0x00;
                per_port->peripheral->parent = NULL;

                /* The list is built again; each connector's peripheral still holds last INTBACK's bytes and
                 * whether it had any, which _peripheral_update() takes as its previous ones (#467). */
                TAILQ_INIT(&per_port->peripherals);

                per_port->peripheral->connected = 0;
                for (uint32_t sub_port = 1; sub_port <= peripherals; sub_port++) {
                        smpc_peripheral_t * const peripheral =
                            _connectors[(port_idx * MAX_PERIPHERALS) + sub_port - 1];

                        report = _peripheral_update(/* parent = */ per_port, peripheral, sub_port, report, end);

                        if (peripheral->connected == 0) {
                                /* Empty, or a device the SMPC doesn't know: no bytes of its own this time */
                                continue;
                        }

                        /* Add peripheral */
                        TAILQ_INSERT_TAIL(&per_port->peripherals, peripheral, peripherals);

                        per_port->peripheral->connected++;
                }

                /* A multitap with fewer connectors than the one before (a SEGA Tap after a 6P) */
                _connectors_empty(port_idx, peripherals);
        }

        cpu_intc_mask_set(level);

        return true;
}

/* The connectors of the port's multitap from the `first`th (0-based) on had nothing this INTBACK, so a peripheral
 * there next time has no previous bytes; with `first` 0 the port has no multitap and its list is emptied. */
static void
_connectors_empty(uint32_t port_idx, uint32_t first)
{
        assert(port_idx < MAX_PORTS);

        if (first == 0) {
                /* The port had no multitap the INTBACK before either, or one with nothing on it: the list holds every
                 * connector whose `connected` is set, so there is none to clear. */
                if (TAILQ_EMPTY(&__smpc_peripheral_ports[port_idx].peripherals)) {
                        return;
                }
                TAILQ_INIT(&__smpc_peripheral_ports[port_idx].peripherals);
        }

        for (uint32_t connector = first; connector < MAX_PERIPHERALS; connector++) {
                _connectors[(port_idx * MAX_PERIPHERALS) + connector]->connected = 0;
        }
}

/* The peripheral of the next block of the config's, cleared */
static smpc_peripheral_t *
_peripheral_at(uint8_t **block)
{
        smpc_peripheral_t * const peripheral = (smpc_peripheral_t *)*block;

        (void)memset(*block, 0, __smpc_peripheral_config.block_size);

        peripheral->previous_data = *block + __smpc_peripheral_config.previous_offset;

        *block += __smpc_peripheral_config.block_size;

        return peripheral;
}

/* Whether an INTBACK issued with this IREG1 has the port in 0-byte mode: not accessed, and left out of the result
 * (ST-169 figure 3.11). */
static bool
_port_0byte(uint8_t ireg1, uint32_t port_idx)
{
        const uint8_t port_0byte = (port_idx == 0) ? IREG1_P1_0BYTE : IREG1_P2_0BYTE;

        return ((ireg1 & port_0byte) == port_0byte);
}

/* How many peripherals' IDs follow a port's status byte: the multitap ID in its high nibble, the number of connectors
 * in the low one (ST-169 figure 3.14, tables 3.5 to 3.7). 0 for a port whose data can't be told, which nothing
 * follows. */
static uint32_t
_port_peripherals(uint8_t status)
{
        const uint32_t connectors = PORT_STATUS_CONNECTORS(status);

        if (PORT_STATUS_MULTITAP_ID(status) == MULTITAP_ID_NONE) {
                /* Nothing connected, or a peripheral that follows directly */
                return (connectors == 1) ? 1 : 0;
        }

        /* A device the SMPC does not recognize puts its Mega Drive peripheral ID where the multitap ID goes, with no
         * connectors (ST-169 figure 3.14), such as the Stunner's PORT_STATUS_STUNNER. A multitap has 2 to 6 (ST-169
         * table 3.7). */
        return ((connectors >= 2) && (connectors <= MAX_PERIPHERALS)) ? connectors : 0;
}

/* A connector with nothing on it, or a device the SMPC doesn't know (ST-169 figure 3.20): its ID has no data after. */
static bool
_id_has_data(uint8_t id)
{
        return (id != ID_UNCONNECTED) && (PC_GET_TYPE(id) != TYPE_UNKNOWN);
}

/* Takes a peripheral's ID and data from the report, and gives where the next one's are. `connected` says whether it
 * had any. */
static const uint8_t *
_peripheral_update(smpc_peripheral_port_t *per_port_parent,
    smpc_peripheral_t *peripheral, uint8_t port, const uint8_t *report, const uint8_t *end)
{
        if (report >= end) {
                peripheral->connected = 0;
                return end;
        }

        const uint8_t id = *report++;

        if (!_id_has_data(id)) {
                peripheral->connected = 0;
                return report;
        }

        uint32_t size = PC_GET_SIZE(id);

        if (size == 0) {
                /* A size nibble of 0 means an extension size byte follows (ST-169 section 3.3). */
                size = (report < end) ? *report++ : 0;
        }

        /* Data the buffer's end cuts short reads as nothing connected */
        if (size > (uint32_t)(end - report)) {
                peripheral->connected = 0;
                return end;
        }

        const uint32_t kept = (size < _data_size) ? size : _data_size;

        //ok, 08-12-2026
        /* Whether the peripheral had bytes of its own the INTBACK before, on this port or this connector of its
         * multitap: still the last INTBACK's connected and capacity, which are set below. Nothing there, a device the
         * SMPC didn't know, or a multitap's own entry (capacity 2 to 6) had none. */
        const bool had_data = (peripheral->connected != 0) && (peripheral->capacity <= 1);

        /* Copy the data bytes as they are: a pad button is 0 when pressed, a mouse button or a
         * keyboard flag 1 when set, and an axis is an unsigned value (ST-169 section 3.3). The
         * *_get functions in the header turn the buttons around; libyaul inverted every byte here,
         * axes included (#36).
         * With no bytes the INTBACK before, nothing was pressed then: the button bytes, which held and released are
         * read from, go in released, and the other bytes, with no earlier reading, as this INTBACK's (#467). Before,
         * they were the bytes of the last peripheral there, so a pad plugged in again held what it held when it was
         * pulled out.
         * The same for a byte past the size the peripheral had the INTBACK before (peripheral->size, still that
         * one's here): it had no reading then (#557). A 3D pad going from digital mode to analog grows from 2 bytes
         * to 6, and its axes' previous bytes were the ones of the last time it was in analog mode. */
        const uint32_t previous_size = had_data ? peripheral->size : 0;

        for (uint32_t i = 0; i < kept; i++) {
                const uint8_t byte = *report++;

                if (i < previous_size) {
                        peripheral->previous_data[i] = peripheral->data[i];
                } else {
                        peripheral->previous_data[i] = (i < SMPC_PAD_BUTTON_BYTES) ?
                            SMPC_PAD_BUTTON_BYTE_RELEASED : byte;
                }
                peripheral->data[i] = byte;
        }

        peripheral->connected = 1;
        peripheral->capacity = 0;
        peripheral->port = port;
        peripheral->type = id;
        peripheral->size = (uint8_t)kept;
        peripheral->parent = per_port_parent;

        return report + (size - kept);
}

//ok, 21-12-2026
/* The status batch: OREG0 to OREG15, the ones smpc_peripheral_status_get() gives (#932). Each is a byte read of its own
 * over the bus the SMPC is on: the 32 were 825 cycles, at each of the two interrupts of an INTBACK (native, 21-12-2026,
 * #931). The SMPC has written the registers when it asks for the interrupt, and only IREG0's CONTINUE makes it write
 * them again (ST-169-R1 table 3.2 and figures 3.3 and 3.4, pp.50-52): it doesn't wait for any to be read. */
static void
_oregs_status_read(uint8_t *to)
{
        for (uint32_t oreg = 0; oreg < OREG_STATUS_COUNT; oreg++) {
                to[oreg] = MEMORY_READ(8, OREG(oreg));
        }
}

/* One register to its place in the buffer. Past the last one, which only data that breaks the format can ask for,
 * nothing is read: a 0, a port with nothing on it or a peripheral with no data. */
static inline uint8_t __always_inline
_oreg_buffer(uint8_t *to, uint32_t oreg)
{
        if (oreg >= SMPC_OREGS) {
                return 0x00;
        }

        const uint8_t byte = MEMORY_READ(8, OREG(oreg));

        to[oreg] = byte;

        return byte;
}

/* Peripheral data that fits in one batch: only the registers the two ports' data takes, 5 with one pad, found by
 * walking it as smpc_peripheral_process() does. */
static void
_oregs_peripherals_read(uint8_t *to, uint8_t ireg1)
{
        uint32_t oreg = 0;

        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                if (_port_0byte(ireg1, port_idx)) {
                        continue;
                }

                for (uint32_t left = _port_peripherals(_oreg_buffer(to, oreg++)); left != 0; left--) {
                        const uint8_t id = _oreg_buffer(to, oreg++);

                        if (!_id_has_data(id)) {
                                continue;
                        }

                        uint32_t size = PC_GET_SIZE(id);

                        if (size == 0) {
                                size = _oreg_buffer(to, oreg++);
                        }

                        for (; size != 0; size--) {
                                (void)_oreg_buffer(to, oreg++);
                        }
                }
        }
}

static void
_system_manager_handler(void)
{
        const uint8_t issue = _intback_issue;
        uint32_t offset = _oreg_fill_offset;

        /* A complete result the program hasn't processed is in the other buffer (#423) */
        uint8_t * const to = &_oreg_buf[_oreg_fill][offset];
        const bool status = (offset == 0) && _oreg_status[_oreg_fill];
        const uint8_t sr = MEMORY_READ(8, SMPC(SR));
        const bool last = ((sr & SR_PERIPHERAL_DATA) != 0) && ((sr & NPE) == 0);

        /* We don't have much time in the critical section. Just buffer the
         * registers: the ones that will be read, where which ones is known. Data in several batches is taken whole,
         * since only the last one, which says it is, tells where the data ends. */
        /* A batch past the buffer's end is left unread: only with a buffer sized for no multitap, and more on the ports
         * than it takes (#919) */
        if ((offset + SMPC_OREGS) <= _oreg_size) {
                if (status) {
                        _oregs_status_read(to);
                } else if (last && (offset == SMPC_OREGS)) {
                        _oregs_peripherals_read(to, _oreg_ireg1[_oreg_fill]);
                } else {
                        for (uint32_t oreg = 0; oreg < SMPC_OREGS; oreg++) {
                                to[oreg] = MEMORY_READ(8, OREG(oreg));
                        }
                }
        }
        offset += SMPC_OREGS;

        /* What follows answers the INTBACK these OREGs belong to: with the VBLANK-IN handler held off, one it dropped
         * and issued again meanwhile (#443) is left to the new one's own interrupt. Copied in the new one's buffer,
         * these bytes are written over from its start. */
        const uint8_t level = cpu_intc_mask_get();
        bool complete = false;

        cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

        if (issue == _intback_issue) {
                if (last) {
                        /* Mark that SMPC status and peripheral data collection
                         * is complete */
                        _oreg_ready = _oreg_fill;
                        _collection_complete = true;
                        _intback_pending = false;
                        complete = true;

                        _oreg_fill_offset = 0;

                        /* Nothing to write (#486): with no data left the INTBACK ends by itself (ST-169-R1 figure 3.3
                         * and p.50, termination condition 1). The BREAK libyaul wrote here is the request that stops
                         * one whose data remains (figure 3.4). */
                } else {
                        _oreg_fill_offset = offset;

                        /* Issue a "CONTINUE" for the "INTBACK" command */
                        MEMORY_WRITE(8, IREG(0), _continue_toggle);
                        _continue_toggle = (_continue_toggle & CONT) ? 0 : CONT;
                }
        }

        cpu_intc_mask_set(level);

        if (status && (_intback_status_ready != NULL)) {
                _intback_status_ready(to);
        }

        if (complete && (_intback_complete != NULL)) {
                _intback_complete();
        }

        /* Read once: the program's first force can set it meanwhile */
        void (* const turn)(void) = __smpc_port_turn;

        if (complete && (turn != NULL)) {
                turn();
        }
}

void
__smpc_peripheral_direct_ids(uint8_t ids[MAX_PORTS])
{
        const uint8_t ready = _oreg_ready;
        const uint8_t ireg1 = _oreg_ireg1[ready];
        const uint8_t *report = &_oreg_buf[ready][SMPC_OREGS];
        const uint8_t * const end = &_oreg_buf[ready][_oreg_size];

        /* Walked as smpc_peripheral_process() does, for the place of port 2's */
        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                ids[port_idx] = ID_UNCONNECTED;

                if (_port_0byte(ireg1, port_idx) || (report >= end)) {
                        continue;
                }

                const uint8_t status = *report++;

                for (uint32_t left = _port_peripherals(status); (left != 0) && (report < end); left--) {
                        const uint8_t id = *report++;

                        if (!_id_has_data(id)) {
                                continue;
                        }

                        uint32_t size = PC_GET_SIZE(id);

                        if (size == 0) {
                                size = (report < end) ? *report++ : 0;
                        }
                        if (size > (uint32_t)(end - report)) {
                                return;
                        }
                        report += size;

                        if (status == PORT_STATUS_DIRECT) {
                                ids[port_idx] = id;
                        }
                }
        }
}

const smpc_peripheral_gun_t *
smpc_peripheral_gun_get(uint8_t port)
{
        if ((port < 1) || (port > MAX_PORTS) || !_guns[port - 1].connected) {
                return NULL;
        }

        return &_guns[port - 1];
}

/* The Stunner's ID in SH-2 direct mode: bit 6 (TH) an output, the four ID bits from bits 3-0 with TH high and
 * low (Stunner bulletin; its formula repeats "BIT6=1" for ID0, read here as TH low, as for ID1). The pins go
 * back to inputs at 1 after.
 * //? The bulletin gives no wait between writing TH and reading the port. */
static uint8_t
_gun_id(uint32_t port_idx)
{
        const uint32_t pdr = (port_idx == 0) ? SMPC(PDR1) : SMPC(PDR2);
        const uint32_t ddr = (port_idx == 0) ? SMPC(DDR1) : SMPC(DDR2);

        MEMORY_WRITE(8, ddr, MD_ID_TH);
        MEMORY_WRITE(8, pdr, MD_ID_TH);
        const uint8_t th_high = MEMORY_READ(8, pdr);
        MEMORY_WRITE(8, pdr, MD_ID_TH_LOW);
        const uint8_t th_low = MEMORY_READ(8, pdr);

        MEMORY_WRITE(8, ddr, PORT_PINS_INPUT);
        MEMORY_WRITE(8, pdr, PORT_LINES);

        uint8_t id = 0;
        id |= ((th_high & MD_ID_BITS_32) != 0) ? MD_ID_3 : 0;
        id |= ((th_high & MD_ID_BITS_10) != 0) ? MD_ID_2 : 0;
        id |= ((th_low & MD_ID_BITS_32) != 0) ? MD_ID_1 : 0;
        id |= ((th_low & MD_ID_BITS_10) != 0) ? MD_ID_0 : 0;

        return id;
}

/* Switches a port whose status said Stunner to SH-2 direct mode, in the bulletin's order: EXTEN's EXLTEN, IOSEL,
 * the port's pins as inputs with PDR at 1; EXLE follows each frame in _guns_vblank_in(). */
static void
_gun_enter(uint32_t port_idx)
{
        vdp2_tvmd_external_latch_set(true);

        _blank.iosel |= 1 << port_idx;
        __smpc_port_guns_iosel(_blank.iosel);
        MEMORY_WRITE(8, (port_idx == 0) ? SMPC(DDR1) : SMPC(DDR2), PORT_PINS_INPUT);
        MEMORY_WRITE(8, (port_idx == 0) ? SMPC(PDR1) : SMPC(PDR2), PORT_LINES);

        memset(&_guns[port_idx], 0, sizeof(_guns[port_idx]));
        _guns[port_idx].connected = true;
}

/* Back to SMPC control mode, so the next INTBACK reports what the port has now */
static void
_gun_leave(uint32_t port_idx)
{
        _guns[port_idx].connected = false;

        _blank.iosel &= ~(1 << port_idx);
        __smpc_port_guns_iosel(_blank.iosel);
        MEMORY_WRITE(8, (port_idx == 0) ? SMPC(DDR1) : SMPC(DDR2), PORT_PINS_INPUT);
        MEMORY_WRITE(8, (port_idx == 0) ? SMPC(PDR1) : SMPC(PDR2), PORT_PINS_LOW);

        if (_blank.iosel == 0) {
                vdp2_tvmd_external_latch_set(false);
        }
}

/* A port's gun as this V-blank finds it: the buttons, and the shot of the frame that ended if it was its turn */
static void
_gun_read(uint32_t port_idx, bool turn, bool latched, uint16_t hcnt, uint16_t vcnt)
{
        smpc_peripheral_gun_t * const gun = &_guns[port_idx];
        const uint8_t pdr = MEMORY_READ(8, (port_idx == 0) ? SMPC(PDR1) : SMPC(PDR2));

        //? Neither button's level is stated in the bulletin: 0 when pressed, as every pad on this port.
        gun->trigger = (pdr & GUN_LINE_TRIGGER) == 0;
        gun->start = (pdr & GUN_LINE_START) == 0;
        gun->latched = latched && turn;

        if (turn) {
                gun->seen = latched;
        }
        if (gun->latched) {
                gun->hcnt = hcnt;
                gun->vcnt = vcnt;
        }
}

/* EXLE for the next frame: the one gun's port, or one at a time when both have one ("2 Player Mode": odd and even
 * frames) */
static void
_guns_arm(uint8_t ports)
{
        if (ports == GUN_PORTS_BOTH) {
                _gun_turn ^= 1;
        } else {
                _gun_turn = ((ports & 1) != 0) ? 0 : 1;
        }

        _exle = 1 << _gun_turn;
        __smpc_port_guns_exle(_exle);
}

/* The guns of the ports the program made direct (smpc_peripheral_guns_auto_set(false), #948): their pins are only read,
 * and only with the INTBACK on. A direct port isn't in the INTBACK, so its status is still the one from before. */
static void
_guns_program_vblank_in(void)
{
        const uint8_t direct = __smpc_port_direct();
        uint8_t ports = 0;
        uint8_t found = 0;

        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                const bool stunner = (__smpc_peripheral_ports[port_idx].status == PORT_STATUS_STUNNER);
                const bool gun = stunner && _blank.intback_on && ((direct & (1 << port_idx)) != 0);

                if (gun && !_guns[port_idx].connected) {
                        memset(&_guns[port_idx], 0, sizeof(_guns[port_idx]));
                }
                _guns[port_idx].connected = gun;
                ports |= gun ? (1 << port_idx) : 0;
                found |= stunner ? (1 << port_idx) : 0;
        }

        /* Looked at every VBLANK-IN until a collection shows something else, or nothing, in the port */
        _blank.guns_found = found;

        const uint8_t exle_was = _exle;

        if (exle_was != 0) {
                _exle = 0;
                __smpc_port_guns_exle(_exle);
        }

        if (ports == 0) {
                return;
        }

        uint16_t hcnt = 0;
        uint16_t vcnt = 0;
        const bool latched = vdp2_tvmd_external_latch_get(&hcnt, &vcnt);

        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                if ((ports & (1 << port_idx)) != 0) {
                        _gun_read(port_idx, (exle_was & (1 << port_idx)) != 0, latched, hcnt, vcnt);
                }
        }

        _guns_arm(ports);
}

/* Each V-blank: the shot of the frame that ended (one latch for both ports, so it is the port whose EXLE was on),
 * the buttons, and the ID check, which the bulletin asks for in the V-blank; then EXLE for the next frame, one
 * port at a time when both have a gun ("2 Player Mode": odd and even frames). */
static void
_guns_vblank_in(void)
{
        if (!_guns_auto) {
                _guns_program_vblank_in();
                return;
        }

        const uint8_t found = _blank.guns_found;
        _blank.guns_found = 0;

        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                if (((found & (1 << port_idx)) != 0) && ((_blank.iosel & (1 << port_idx)) == 0)) {
                        _gun_enter(port_idx);
                }
        }

        if (_blank.iosel == 0) {
                return;
        }

        uint16_t hcnt = 0;
        uint16_t vcnt = 0;
        const bool latched = vdp2_tvmd_external_latch_get(&hcnt, &vcnt);
        const uint8_t exle_was = _exle;

        /* Driving TH low for the ID check would pulse the latch input */
        _exle = 0;
        __smpc_port_guns_exle(_exle);

        for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
                if ((_blank.iosel & (1 << port_idx)) == 0) {
                        continue;
                }

                _gun_read(port_idx, (exle_was & (1 << port_idx)) != 0, latched, hcnt, vcnt);

                if (_gun_id(port_idx) != MD_ID_STUNNER) {
                        _gun_leave(port_idx);
                }
        }

        if (_blank.iosel == 0) {
                return;
        }

        _guns_arm(_blank.iosel);
}

/* The SMPC's clock as the newest complete INTBACK gave it (OREG1-7, ST-169-R1 p.39), whether or not the program has
 * processed that collection: time() reads it (libc/sys/time.c, #498), and once smpc_peripheral_init has started the
 * collection there is one every frame, read or not, since VBLANK-IN's handler asks for the SMPC status with every
 * INTBACK. The buffer, the index and
 * _blank.initialized are read through the cache-through partition, so the slave reads what the master wrote and not
 * its own cache's copy (SH7604 hardware manual 8.5.3, p.227); at the VBLANK-IN's level neither handler can change them
 * on the master meanwhile. NONE when no collection runs: time() then asks the SMPC itself, which it may not do while
 * the collection's INTBACKs go out. PENDING until the first INTBACK is complete: its buffer is still all 0, and the
 * RTC's year is never 0 (a cold reset starts it at 1993, ST-169-R1 p.46). */
smpc_rtc_latest_t
__smpc_rtc_latest_get(smpc_time_t *time)
{
        if (!*(volatile bool *)(CPU_CACHE_THROUGH | (uintptr_t)&_blank.initialized)) {
                return SMPC_RTC_LATEST_NONE;
        }

        const uint8_t level = cpu_intc_mask_get();

        cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

        const uint8_t ready = *(volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_oreg_ready);

        /* A collection without the SMPC's status (#486) has no clock: PENDING, which time() turns into EAGAIN, as it
         * may not ask the SMPC itself while the INTBACKs go out. */
        if (!*(volatile bool *)(CPU_CACHE_THROUGH | (uintptr_t)&_oreg_status[ready])) {
                cpu_intc_mask_set(level);

                return SMPC_RTC_LATEST_PENDING;
        }

        const volatile uint8_t * const oreg = (const volatile uint8_t *)(CPU_CACHE_THROUGH |
            (uintptr_t)*(uint8_t * volatile *)(CPU_CACHE_THROUGH | (uintptr_t)&_oreg_buf[ready]));

        time->year = (oreg[1] << 8) | oreg[2];
        time->week_day = oreg[3] >> 4;
        time->month = oreg[3] & 0x0F;
        time->day = oreg[4];
        time->hours = oreg[5];
        time->minutes = oreg[6];
        time->seconds = oreg[7];

        cpu_intc_mask_set(level);

        return (time->year != 0) ? SMPC_RTC_LATEST_READ : SMPC_RTC_LATEST_PENDING;
}
