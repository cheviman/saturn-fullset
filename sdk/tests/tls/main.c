/**
 *    Name:         main.c
 *    Description:  The thread-local storage test disc (#48): the master and the slave each read and write their
 *                  thread-local variables and errno and leave what they saw in VDP2 VRAM, which sdk/tests/tls.py
 *                  reads.
 *    Version:      0.2.0
 *    Created:      24-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Each CPU's cache is its own and watches nothing the other writes (SH7604 hardware manual 8.5.2, p. 227), so a
 *    CPU that read a block before can go on reading its old copy. Both purge their cache before they read what the
 *    other may have written (#378): the checks are of the blocks in memory, not of when a line is replaced.
 */

#include <janus.h>
#include <errno.h>
#include <picotls.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "tls_test.h"

// The thread-local variables. volatile so that every read in the program is a load from the CPU's block; the
// compiler may otherwise keep a value it wrote in a register and never read the block again.
static __thread volatile uint32_t _tdata_var = TLS_TDATA_INIT;
static __thread volatile uint32_t _tbss_var;

// The linker script's symbols (janus.x).
extern char __master_tls[];
extern char __slave_tls[];
extern char __tls_size[];
extern char __sh32_tls_tcb_offset[];

static volatile bool _slave_done __uncached;

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + TLS_RECORD_OFFSET))

// errno is not volatile, and after the wait on the slave, with no call in between, the compiler could reuse the
// value it read before.
#define ERRNO (*(volatile int *)&errno)

static void
_record(uint32_t w)
{
	RECORD[w] = cpu_reg_gbr_get();
	RECORD[w + 1] = (uint32_t)(uintptr_t)&_tdata_var;
	RECORD[w + 2] = (uint32_t)(uintptr_t)&_tbss_var;
	RECORD[w + 3] = (uint32_t)(uintptr_t)&errno;
	RECORD[w + 4] = _tdata_var;
	RECORD[w + 5] = _tbss_var;
	RECORD[w + 6] = (uint32_t)ERRNO;
}

static void
_slave_entry(void)
{
#ifdef TLS_CONTROL_SHARED
	// The control, the slave takes the master's block, so it sees what the master wrote and tls.py's checks must
	// fail.
	_set_tls(__master_tls);
#endif

	// From memory, as the master's end reads are: a line of the other block may be in this cache since the slave's
	// start, as the blocks are next to each other (janus.x).
	cpu_cache_purge();

	_record(TLS_W_S_GBR);
	_tdata_var = TLS_SLAVE_TDATA;
	_tbss_var = TLS_SLAVE_TBSS;
	(void)strtol(TLS_SLAVE_STRTOL_TEXT, NULL, TLS_SLAVE_STRTOL_BASE);
	RECORD[TLS_W_S_ERRNO_STRTOL] = (uint32_t)ERRNO;
	_slave_done = true;
}

void
main(void)
{
	RECORD[TLS_W_MASTER_TLS] = (uint32_t)(uintptr_t)__master_tls;
	RECORD[TLS_W_SLAVE_TLS] = (uint32_t)(uintptr_t)__slave_tls;
	RECORD[TLS_W_TLS_SIZE] = (uint32_t)(uintptr_t)__tls_size;
	RECORD[TLS_W_TCB_OFFSET] = (uint32_t)(uintptr_t)__sh32_tls_tcb_offset;

	// The master reads its block: it must hold the template's values, TLS_TDATA_INIT and zeroes, as each CPU's
	// block is a copy of the template (janus.x).
	_record(TLS_W_M_GBR);

	_tdata_var = TLS_MASTER_TDATA;
	_tbss_var = TLS_MASTER_TBSS;
	(void)strtol(TLS_MASTER_STRTOL_TEXT, NULL, 10);
	RECORD[TLS_W_M_ERRNO_STRTOL] = (uint32_t)ERRNO;

	_slave_done = false;
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();
	while (!_slave_done) {
	}

	// The master's first reads loaded these lines and its writes updated them (write-through, 8.4.2, p. 219), and
	// the slave's writes go to memory past that cache: without the purge the master reads its own values back even
	// when the slave wrote over them, and the three checks pass whatever the slave did (#378: 7 of the control's
	// 10 failed). With the cache off, purged, or read through 0x20000000, the native gives the slave's values.
	// cpu_cache_purge reads CCR back, so the next read is already from memory (#242, #243). The slave's writes are
	// there: _slave_done is written after them, past the cache.
	//? Neither disc has run on the console. Its sh2_cache runs (28-11-2026, #242) read the old value of a line the
	//? other CPU had written, and the new one after a line purge and through 0x20000000, so without this purge it
	//? should also give 7 while it keeps the lines, and 10 with it.
	cpu_cache_purge();

	// The master reads its block again: it must hold its own values, whatever the slave wrote to its own.
	RECORD[TLS_W_M_TDATA_END] = _tdata_var;
	RECORD[TLS_W_M_TBSS_END] = _tbss_var;
	RECORD[TLS_W_M_ERRNO_END] = (uint32_t)ERRNO;

	RECORD[TLS_W_DONE] = TLS_DONE;

	while (true) {
	}
}
