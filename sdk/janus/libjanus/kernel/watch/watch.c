/**
 *    Name:         watch.c
 *    Description:  The watch for waits that never end (#1203): the count of fields with no sign of life, in the
 *                  V-blank-in interrupt, and its report
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The interrupt is taken as it is on the program's side: the handler that was there runs first (Janus's, with the
 *    program's callbacks), then the watch's look. A look that finds a sign of life costs the look and no more
 *    (tests/watch measures it).
 *
 *    A report reads and doesn't write, and sends nothing to the CD block, so a read under way isn't broken:
 *      - SCU DSTA, the DMA levels' and the DSP's DMA: a status register.
 *      - The master's DMAC CHCR0 and CHCR1: TE is cleared by writing 0 to it, and a read writes nothing (SH7604
 *        hardware manual 9.2.4).
 *      - VDP1 EDSR (ST-013-R3 §4.6, p. 54): read only, and reading it changes nothing.
 *      - CD block HIRQ: its bits are cleared by writing 0 to them, and a read writes nothing.
 *      - CD block CR1: CR1 to CR4 hold a command's answer until CR4 is read (cd-block_cmds.c's
 *        cd_block_cmd_sector_number_collect), and CR4 isn't read.
 *        //? From cd-block_read.c's answers read 100 us or more later, run on the console (#682, #715); what a read of
 *        CR1 alone does while the block has a periodic report to write is not measured
 *    The background reads' state is memory (cd_read_busy, cd_read_stats_get).
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <scu/dma.h>
#include <scu/ic.h>
#include <scu/map.h>
#include <vdp.h>

#include <cd-block/read.h>

#include <cpu-internal.h>

#include <crash/crash-internal.h>

#include <watch.h>

/* The background reads' are used only in a program that has them: a weak reference takes nothing out of the archive */
#pragma weak cd_read_busy
#pragma weak cd_read_stats_get

/* CD block HIRQ and CR1, at their offsets in cd-block-internal.h */
#define CD_HIRQ_REGISTER	CD_BLOCK(0x0008UL)
#define CD_CR1_REGISTER		CD_BLOCK(0x0018UL)

/* SCU DSTA, in its registers (scu/map.h): bit 0 on is the DSP's DMA, the levels' from bit 4 */
#define SCU_DSTA		((volatile scu_ioregs_t *)SCU_IOREG_BASE)->dsta

/* The master's own DMAC's control registers */
#define DMAC_CHCR(channel)	((volatile cpu_ioregs_t *)CPU_IOREG_BASE)->channels[(channel)].chcrn

/* The report's text: its lines, and two names of any length the program gives, which are cut here */
#define TEXT_SIZE		512U

/* The longest name the report prints: two of them, the rest of the lines and the end fit in TEXT_SIZE */
#define NAME_SIZE		80U

static struct {
	/* The wait each SH-2 is in, written past the caches by its own SH-2 */
	const char *volatile wait[2];
	/* The signs of life so far: the master's alone writes it, in the program or an interrupt */
	volatile uint32_t alive;
} _shared __uncached;

/* The master's, and its interrupt's */
static struct {
	scu_ic_ihr_t previous;
	watch_stands_t stands;
	void *work;
	uint32_t limit;
	uint32_t seen;
	uint32_t sectors;
	uint32_t fields;
	/* The program's function is running */
	bool telling;
	char text[TEXT_SIZE];
} _own;

/* The signs of life, past the caches: the slave's progress counts too */
static inline void
_sign(void)
{
	_shared.alive++;
}

const char *
watch_wait_begin(const char *name)
{
	const cpu_which_t which = cpu_dual_executor_get();
	const char *const outer = _shared.wait[which];

	_shared.wait[which] = name;

	return outer;
}

void
watch_wait_end(const char *outer)
{
	_shared.wait[cpu_dual_executor_get()] = outer;
}

void
watch_progress(void)
{
	_sign();
}

void
watch_alive(void)
{
	_sign();
}

static char *
_text_put(char *at, const char *end, const char *text)
{
	while ((*text != '\0') && (at < end)) {
		*at++ = *text++;
	}

	return at;
}

static char *
_name_put(char *at, const char *end, const char *name)
{
	if (name == NULL) {
		return _text_put(at, end, "-");
	}

	for (uint32_t i = 0; (i < NAME_SIZE) && (name[i] != '\0') && (at < end); i++) {
		*at++ = name[i];
	}

	return at;
}

static char *
_decimal_put(char *at, const char *end, uint32_t value)
{
	char digits[11];
	uint32_t count = sizeof(digits) - 1;

	digits[count] = '\0';
	do {
		digits[--count] = (char)('0' + (value % 10U));
		value /= 10U;
	} while (value != 0);

	return _text_put(at, end, &digits[count]);
}

static char *
_hex_put(char *at, const char *end, uint32_t value, uint32_t digits)
{
	while ((digits > 0) && (at < end)) {
		digits--;
		*at++ = "0123456789ABCDEF"[(value >> (digits * 4U)) & 0x0FU];
	}

	return at;
}

static void
_report_write(const watch_report_t *report)
{
	char *at = _own.text;
	const char *const end = &_own.text[TEXT_SIZE - 1];

#define PUT(text)		(at = _text_put(at, end, (text)))
#define PUT_NAME(name)		(at = _name_put(at, end, (name)))
#define PUT_DECIMAL(value)	(at = _decimal_put(at, end, (value)))
#define PUT_HEX(value, digits)	(at = _hex_put(at, end, (value), (digits)))

	PUT("THE PROGRAM STANDS\n");
	PUT_DECIMAL(report->fields);
	PUT(" fields with no sign of life\nmaster: ");
	PUT_NAME(report->master);
	PUT("\nslave:  ");
	PUT_NAME(report->slave);

	PUT("\nVDP1 busy ");
	/* Not vdp1_sync_busy(): it unmasks, and this is an interrupt's handler (#1209) */
	PUT_DECIMAL(__vdp1_sync_pending() ? 1U : 0U);
	PUT(" EDSR ");
	PUT_HEX(vdp1_transfer_status_get().raw, 4);

	PUT("\nSCU DMA busy ");
	for (uint32_t level = 0; level < 3; level++) {
		PUT_DECIMAL((scu_dma_level_busy((scu_dma_level_t)level) != 0) ? 1U : 0U);
		PUT((level < 2) ? " " : "");
	}
	PUT("\nSCU DSTA ");
	PUT_HEX(SCU_DSTA, 8);

	PUT("\nDMAC CHCR ");
	PUT_HEX(DMAC_CHCR(0), 8);
	PUT(" ");
	PUT_HEX(DMAC_CHCR(1), 8);

	PUT("\nCD HIRQ ");
	PUT_HEX(MEMORY_READ(16, CD_HIRQ_REGISTER), 4);
	PUT(" CR1 ");
	PUT_HEX(MEMORY_READ(16, CD_CR1_REGISTER), 4);

	if ((cd_read_busy != NULL) && (cd_read_stats_get != NULL)) {
		cd_read_stats_t reads;

		cd_read_stats_get(&reads);

		PUT("\nreads busy ");
		PUT_DECIMAL(cd_read_busy() ? 1U : 0U);
		PUT(" sectors ");
		PUT_DECIMAL(reads.sectors);
		PUT("\nreads done ");
		PUT_DECIMAL(reads.done);
		PUT(" failed ");
		PUT_DECIMAL(reads.failed);
	}
	PUT("\n");
	*at = '\0';

#undef PUT
#undef PUT_NAME
#undef PUT_DECIMAL
#undef PUT_HEX
}

/* Takes the screen from whoever has it, as a crash does, and stops the program. It does not return: what the program
 * stands on may be the thing it would take down */
static void __noreturn __noinline
_screen_show(void)
{
	cpu_intc_mask_set(15);

	/* From here on the slave's crash is not shown over this one (crash.c) */
	__crash_master_state = CRASH_MASTER_TAKEN;

	__cpu_sci_tx_crash_puts(_own.text);

	__crash_screen_start();
	__crash_screen_puts(_own.text);
	__crash_screen_show();

	while (true) {
	}
}

static void __noinline
_fire(void)
{
	const watch_report_t report = {
		.master = _shared.wait[CPU_MASTER],
		.slave  = _shared.wait[CPU_SLAVE],
		.fields = _own.fields,
		.text   = _own.text
	};

	_own.fields = 0;
	_report_write(&report);

	if (_own.stands == NULL) {
		_screen_show();
	}

	_own.telling = true;
	_own.stands(&report, _own.work);
	_own.telling = false;
}

static void
_look(void)
{
	uint32_t sectors = 0;

	if (cd_read_stats_get != NULL) {
		cd_read_stats_t reads;

		cd_read_stats_get(&reads);
		sectors = reads.sectors;
	}

	const uint32_t alive = _shared.alive;

	if ((alive != _own.seen) || (sectors != _own.sectors)) {
		_own.seen = alive;
		_own.sectors = sectors;
		_own.fields = 0;
		return;
	}

	if (!_own.telling && (++_own.fields >= _own.limit)) {
		_fire();
	}
}

static void
_vblank_in(void)
{
	if (_own.previous != NULL) {
		_own.previous();
	}

	_look();
}

void
watch_start(const watch_config_t *config)
{
	assert(cpu_dual_executor_get() == CPU_MASTER);

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	_own.limit = ((config != NULL) && (config->fields != 0)) ? config->fields : WATCH_FIELDS_DEFAULT;
	_own.stands = (config != NULL) ? config->stands : NULL;
	_own.work = (config != NULL) ? config->work : NULL;
	_own.seen = _shared.alive;
	_own.fields = 0;
	_own.telling = false;

	const scu_ic_ihr_t set = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_IN);

	/* A second watch_start() only changes the configuration */
	if (set != _vblank_in) {
		_own.previous = set;
		scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, _vblank_in);
	}

	cpu_intc_mask_set(mask);
}

void
watch_stop(void)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	if (scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_IN) == _vblank_in) {
		scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, _own.previous);
	}

	cpu_intc_mask_set(mask);
}
