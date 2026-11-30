/**
 *    Name:         order.c
 *    Description:  The log beside what else goes through the SCI (#26): stdout, dbgio's SCI device, an interrupt's
 *                  lines inside stdout's, the slave's, a line longer than the FIFO, and the lines still in it when
 *                  the program ends
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The controls (CMakeLists.txt): ORDER_CONTROL_STDOUT gives the program a stdout that writes TDR with #48's own
 *    loop, as it did before #26, so its characters must land inside the log's lines; ORDER_CONTROL_EXIT stops with
 *    interrupts masked and doesn't go through _exit, so the last lines must not all come out.
 */

#include <fcntl.h>
#include <stdio.h>

#include <janus.h>

// log.py has these same numbers and texts (keep them in step).
#define TICK_FIELDS	4	// the fields between two lines of the interrupt's: 65 characters at 9600 bit/s, so
				// its 29 leave stdout the rest
#define PRINTS		12	// the lines stdout writes meanwhile
#define SLAVE_LINES	5
#define EXIT_LINES	5	// more characters than TSR and TDR hold
#define BIG_SIZE	1200	// more than the FIFO's 1024

#define SETTLE_FIELDS	80	// the FIFO's 1024 characters and the overflow line are 66 fields

// The V-BLANK-INs since the start: the waits count them, as TVSTAT's flag doesn't end with the display off.
static volatile uint32_t _fields = 0;
static volatile bool _ticking = false;
static int _ticks = 0;

#if defined(ORDER_CONTROL_STDOUT)
// SSR's TDRE (SH7604 hardware manual, 13.2.7, p. 342).
#define SSR_TDRE	0x80

// libjanus's stdout before #26, as its stdio.c had it since #48.
static int
_old_put(char ch, FILE *f __unused)
{
	while (true) {
		while ((MEMORY_READ(8, CPU(SSR)) & SSR_TDRE) == 0) {
		}

		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);

		const uint8_t ssr = MEMORY_READ(8, CPU(SSR));

		if ((ssr & SSR_TDRE) != 0) {
			MEMORY_WRITE(8, CPU(TDR), (uint8_t)ch);
			MEMORY_WRITE(8, CPU(SSR), ssr & ~SSR_TDRE);

			cpu_intc_mask_set(mask);

			return (unsigned char)ch;
		}

		cpu_intc_mask_set(mask);
	}
}

static FILE _old_file = FDEV_SETUP_STREAM(_old_put, NULL, NULL, _FDEV_SETUP_WRITE);
#define OUT	(&_old_file)
#else
#define OUT	stdout
#endif

static void
_vblank_in(void *work __unused)
{
	_fields++;

	if (_ticking && ((_fields % TICK_FIELDS) == 0)) {
		log_warn("tick %02d from interrupt", _ticks);
		_ticks++;
	}
}

static void
_settle(void)
{
	const uint32_t start = _fields;

	while ((_fields - start) < SETTLE_FIELDS) {
		cpu_instr_sleep();
	}
}

static void
_slave_entry(void)
{
	for (int i = 0; i < SLAVE_LINES; i++) {
		log_warn("slave line %d", i);
	}

	printf("slave stdout\n");
	log_error("slave end");
}

void
main(void)
{
	static char big[BIG_SIZE + 1];

	vdp_sync_vblank_in_set(_vblank_in, NULL);

	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	// libjanus's own line, when its threshold keeps it (libc/sys/file.c), and not this program's.
	open("NOFILE.TXT", O_RDONLY);

	// The master's own lines and stdout's, one after the other.
	log_warn("one");
	fprintf(OUT, "two\n");
	log_error("three");
	log_warn("four");
	fprintf(OUT, "five\n");
	_settle();

	// The same with every interrupt masked, as in a V-BLANK-IN handler: stdout's characters wait for the lines
	// before them with no TXI to send them. Below, where TXI gets to TDR before stdout's polling does, the control's
	// stdout can't get inside a line; here it can.
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	log_warn("masked one");
	fprintf(OUT, "masked two\n");
	log_warn("masked three");
	cpu_intc_mask_set(mask);
	_settle();

	// dbgio's SCI device between two of them. Its puts is two lines, the second with no newline.
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_SCI);
	log_warn("before dbgio");
	dbgio_printf("dbgio %d of %s\n", 1, "two");
	dbgio_puts("dbgio two\nand more");
	dbgio_puts("\n");
	log_warn("after dbgio");
	_settle();

	// A dbgio text longer than the FIFO with no newline goes in pieces, and the FIFO takes the ones that fit; the
	// rest are lost, the newline with them, and nothing comes after it to bring the error line in.
	for (int i = 0; i < BIG_SIZE; i++) {
		big[i] = 'b';
	}

	dbgio_puts(big);
	_settle();

	// The interrupt logs while stdout is inside its lines.
	_ticking = true;

	for (int i = 0; i < PRINTS; i++) {
		fprintf(OUT, "<%02d abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ >\n", i);
	}

	_ticking = false;
	_settle();

	for (int i = 0; i < EXIT_LINES; i++) {
		log_error("exit line %d", i);
	}

#if defined(ORDER_CONTROL_EXIT)
	cpu_intc_mask_set(15);

	while (true) {
	}
#endif
}
