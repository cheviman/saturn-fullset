/**
 *    Name:         main.c
 *    Description:  Janus's start's description at main (#583): R15, SR, GBR, VBR, main's arguments, the master's
 *                  exception vectors 4 to 12, its on-chip vector numbers and levels, its user break channel A, a
 *                  thread-local variable, the heap's end and color RAM and VDP1 VRAM, read as the BIOS left them
 *                  (user_early_init), at main and once the chips have started, and printed over the master's SCI
 *                  for start_options.py
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The program judges nothing: start_options.py holds what each description must give (sys/init.h, the SH7604
 *    hardware manual, spec/sgl/system.md for SGL's) and the BIOS's color RAM and VDP1 VRAM from the bios disc's
 *    dump. START_OPTIONS_DESCRIPTION (CMakeLists.txt) picks the program's sys_start, or none for libjanus.a's (or
 *    libsgl.a's, with LIBRARIES sgl).
 *
 *    Three points:
 *    - early: user_early_init, step 3 of the start (sys/init.h), after the BSS and the thread-local block and before
 *      anything of the start writes a chip register: the vectors, VCRs, IPRs and channel A as the BIOS left them.
 *    - main: entry.sx's registers, then the same reads, then color RAM and VDP1 VRAM hashed.
 *    - started: the same reads once the chips have started: at main with SYS_START_CHIPS_STARTED, after
 *      __sys_init_kept with SYS_START_CHIPS_LEFT, which the program then calls, as libsgl's slInitSystem does.
 *    Nothing is printed before the last read: the log claims the SCI's transmit vector and sets its level with its
 *    first line (cpu_sci_tx.c), which would be read as the start's.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <cpu/map.h>
#include <mm/mm_stats.h>
#include <scu/map.h>
#include <sys/init.h>
#include <vdp1/vram.h>
#include <vdp2/cram.h>

/* The descriptions (CMakeLists.txt's START_OPTIONS_DESCRIPTION, start_options.py's DESCRIPTIONS) */
#define DESCRIPTION_NONE		0	/* none of the program's: libjanus.a's, or libsgl.a's */
#define DESCRIPTION_GIVEN		1	/* every field other than its default */
#define DESCRIPTION_STARTED_BIOS	2	/* chips started, the BIOS's exceptions and on-chip numbers and levels */
#define DESCRIPTION_LEFT_JANUS		3	/* chips left, Janus's exceptions and on-chip numbers and levels */

#ifndef START_OPTIONS_DESCRIPTION
#error "START_OPTIONS_DESCRIPTION is set by CMakeLists.txt"
#endif

/* The given description's addresses (start_options.py's GIVEN): in high work RAM (scu/map.h's HWRAM, 06000000 to
 * 06100000), above the program and apart, the heap's end below the thread-local block below the stack, none of them
 * Janus's default. Its SR has every field the start loads at 1 or more (SH7604 hardware manual, figure 2.2, p. 16:
 * M bit 9, Q bit 8, I3-I0 bits 7-4 at 15, T bit 0), so a start that loaded only the mask or only some bits gives
 * another value. The mask stays 15: the BIOS's handlers take nothing until the program starts the chips. */
#define GIVEN_STACK_TOP		0x060F0000UL
#define GIVEN_GBR		0x060D8000UL
#define GIVEN_SR		0x000003F1UL
#define GIVEN_HEAP_END		0x060D0000UL

#if START_OPTIONS_DESCRIPTION == DESCRIPTION_GIVEN
static const void * const _given_stack = (const void *)GIVEN_STACK_TOP;
static const void * const _given_gbr = (const void *)GIVEN_GBR;

const sys_start_t sys_start = {
	.chips = SYS_START_CHIPS_LEFT,
	.exceptions = SYS_START_EXCEPTIONS_BIOS,
	.intc = SYS_START_INTC_BIOS,
	.stack = &_given_stack,
	.gbr = &_given_gbr,
	.sr = GIVEN_SR,
	.heap_end = (void *)GIVEN_HEAP_END
};
#elif START_OPTIONS_DESCRIPTION == DESCRIPTION_STARTED_BIOS
const sys_start_t sys_start = {
	.exceptions = SYS_START_EXCEPTIONS_BIOS,
	.intc = SYS_START_INTC_BIOS
};
#elif START_OPTIONS_DESCRIPTION == DESCRIPTION_LEFT_JANUS
const sys_start_t sys_start = {
	.chips = SYS_START_CHIPS_LEFT
};
#elif START_OPTIONS_DESCRIPTION != DESCRIPTION_NONE
#error "START_OPTIONS_DESCRIPTION: 0 to 3"
#endif

/* entry.sx's longwords: R15, SR, GBR and VBR at main's first instruction, then r4 and r5 (argc, argv) */
#define REG_R15		0
#define REG_SR		1
#define REG_GBR		2
#define REG_VBR		3
#define REG_ARGC	4
#define REG_ARGV	5
#define REG_COUNT	6

uint32_t start_options_regs[REG_COUNT] __attribute__((used));

/* The master's CPU exceptions, general illegal instruction to user break (table 4.3, pp. 67-68) */
#define VECTOR_FIRST	4
#define VECTOR_LAST	12
#define VECTOR_COUNT	(VECTOR_LAST - VECTOR_FIRST + 1)

typedef struct {
	uint32_t vbr;
	uint32_t vectors[VECTOR_COUNT];
	/* 16 bits: 5.3, pp. 88-95 */
	uint16_t iprb;
	uint16_t vcra;
	uint16_t vcrb;
	uint16_t vcrc;
	uint16_t vcrd;
	uint16_t ipra;
	uint16_t vcrwdt;
	/* 32 bits: VCRDIV (10.2.4, p. 291) and VCRDMA0 and VCRDMA1 (9.2.5, p. 241), longword access only */
	uint32_t vcrdiv;
	uint32_t vcrdma0;
	uint32_t vcrdma1;
	/* Channel A's address and bus cycle registers, 16 bits (6.2.1 and 6.2.5, pp. 110-114) */
	uint16_t barah;
	uint16_t baral;
	uint16_t bbra;
} cpu_state_t;

static cpu_state_t _at_early;
static cpu_state_t _at_main;
static cpu_state_t _at_started;

/* A thread-local variable with a value of its own: read at main, it holds the value only if the start copied the
 * template into the block GBR points at (picolibc's _init_tls), as sgl_system's start disc reads it (#269). */
#define TLS_PROBE	0x5A17C0DEUL

static _Thread_local uint32_t _tls_probe = TLS_PROBE;

/* FNV-1a, 32 bits (Fowler, Noll and Vo; draft-eastlake-fnv: offset basis 2166136261, prime 16777619), over the
 * memory's bytes in address order, read a 16-bit word at a time, as start_options.py hashes the dump's bytes. */
#define FNV_BASIS	0x811C9DC5UL
#define FNV_PRIME	0x01000193UL
#define BYTE_BITS	8
#define BYTE_MASK	0xFFU

/* The user pool's end, mm_stats_walk's MM_STATS_TYPE_USER entries (kernel/mm/internal.c) */
static uint32_t _heap_end;

/* Janus's chips without its clears (kernel/sys/init-kept.c), for SYS_START_CHIPS_LEFT */
extern void __sys_init_kept(void);

/* The link's symbols the checks compare with: the IP's master stack (saturn.cmake's --defsym), the master's
 * thread-local block in the BSS and bfd's SH TLS offset (janus-tls-blocks.x, janus-tls.x) */
extern char __master_stack[];
extern char __master_stack_end[];
extern char __master_tls[];
extern char __sh32_tls_tcb_offset[];

/* Janus's handlers for the master's exceptions (cpu_init.c, crash.c, cpu_ubc.c) */
extern void __exception_illegal_instruction(void);
extern void __exception_illegal_slot(void);
extern void __exception_cpu_address_error(void);
extern void __exception_dma_address_error(void);
extern void __exception_nmi(void);
extern void __exception_user_break_master(void);

/* A longword address in work RAM (scu/map.h), which argv can be read through: anything else, as a control may give,
 * would stop the CPU with an address error (SH7604 hardware manual, 5.2.2) before a line said what it was. */
#define POINTER_ALIGNMENT	4

int start_options_main(int argc, char *argv[]) __attribute__((used));

static void
_state_read(cpu_state_t *state)
{
	uint32_t vbr;

	__asm__ volatile ("stc vbr, %0" : "=r" (vbr));

	state->vbr = vbr;
	for (uint32_t k = 0; k < VECTOR_COUNT; k++) {
		state->vectors[k] = ((const volatile uint32_t *)(uintptr_t)vbr)[VECTOR_FIRST + k];
	}

	state->iprb = *(const volatile uint16_t *)CPU(IPRB);
	state->vcra = *(const volatile uint16_t *)CPU(VCRA);
	state->vcrb = *(const volatile uint16_t *)CPU(VCRB);
	state->vcrc = *(const volatile uint16_t *)CPU(VCRC);
	state->vcrd = *(const volatile uint16_t *)CPU(VCRD);
	state->ipra = *(const volatile uint16_t *)CPU(IPRA);
	state->vcrwdt = *(const volatile uint16_t *)CPU(VCRWDT);
	state->vcrdiv = *(const volatile uint32_t *)CPU(VCRDIV);
	state->vcrdma0 = *(const volatile uint32_t *)CPU(VCRDMA0);
	state->vcrdma1 = *(const volatile uint32_t *)CPU(VCRDMA1);
	state->barah = *(const volatile uint16_t *)CPU(BARAH);
	state->baral = *(const volatile uint16_t *)CPU(BARAL);
	state->bbra = *(const volatile uint16_t *)CPU(BBRA);
}

static uint32_t
_fnv_words(uint32_t address, uint32_t size)
{
	uint32_t hash = FNV_BASIS;

	for (uint32_t at = 0; at < size; at += sizeof(uint16_t)) {
		const uint16_t word = *(const volatile uint16_t *)(uintptr_t)(address + at);

		hash = (hash ^ ((uint32_t)word >> BYTE_BITS)) * FNV_PRIME;
		hash = (hash ^ ((uint32_t)word & BYTE_MASK)) * FNV_PRIME;
	}

	return hash;
}

static void
_heap_walker(const mm_stats_walk_entry_t *entry)
{
	if (entry->pool_type == MM_STATS_TYPE_USER) {
		_heap_end = (uint32_t)(entry->pool_address + entry->pool_size);
	}
}

static bool
_in_work_ram(uint32_t address)
{
	const bool in_high = (address >= HWRAM(0)) && (address < HWRAM(HWRAM_SIZE));
	const bool in_low = (address >= LWRAM(0)) && (address < LWRAM(LWRAM_SIZE));

	return (in_high || in_low) && ((address % POINTER_ALIGNMENT) == 0);
}

static void
_state_print(const char *point, const cpu_state_t *state)
{
	printf("state %s vbr=%08lx", point, (unsigned long)state->vbr);
	for (uint32_t k = 0; k < VECTOR_COUNT; k++) {
		printf(" v%lu=%08lx", (unsigned long)(VECTOR_FIRST + k), (unsigned long)state->vectors[k]);
	}
	printf(" iprb=%04x vcra=%04x vcrb=%04x vcrc=%04x vcrd=%04x ipra=%04x vcrwdt=%04x",
	    state->iprb, state->vcra, state->vcrb, state->vcrc, state->vcrd, state->ipra, state->vcrwdt);
	printf(" vcrdiv=%08lx vcrdma0=%08lx vcrdma1=%08lx", (unsigned long)state->vcrdiv,
	    (unsigned long)state->vcrdma0, (unsigned long)state->vcrdma1);
	printf(" barah=%04x baral=%04x bbra=%04x\n", state->barah, state->baral, state->bbra);
}

void
user_early_init(void)
{
	_state_read(&_at_early);
}

int
start_options_main(int argc __attribute__((unused)), char *argv[] __attribute__((unused)))
{
	_state_read(&_at_main);

	const uint32_t tls = _tls_probe;
	const uint32_t cram = _fnv_words(VDP2_CRAM(0), VDP2_CRAM_SIZE);
	const uint32_t vdp1 = _fnv_words(VDP1_VRAM(0), VDP1_VRAM_SIZE);

	/* The description in the link, the program's or a library's */
	if (sys_start.chips == SYS_START_CHIPS_LEFT) {
		__sys_init_kept();
	}

	_state_read(&_at_started);

	mm_stats_walk(_heap_walker, NULL);

	const uint32_t argv_at = start_options_regs[REG_ARGV];

	printf("regs r15=%08lx sr=%08lx gbr=%08lx vbr=%08lx argc=%08lx argv=%08lx",
	    (unsigned long)start_options_regs[REG_R15], (unsigned long)start_options_regs[REG_SR],
	    (unsigned long)start_options_regs[REG_GBR], (unsigned long)start_options_regs[REG_VBR],
	    (unsigned long)start_options_regs[REG_ARGC], (unsigned long)argv_at);
	if (_in_work_ram(argv_at)) {
		printf(" argv0=%08lx\n", (unsigned long)(uintptr_t)((char * const *)(uintptr_t)argv_at)[0]);
	} else {
		printf(" argv0=unread\n");
	}
	printf("symbols master_stack=%08lx master_stack_end=%08lx master_tls=%08lx tcb_offset=%08lx\n",
	    (unsigned long)(uintptr_t)__master_stack, (unsigned long)(uintptr_t)__master_stack_end,
	    (unsigned long)(uintptr_t)__master_tls, (unsigned long)(uintptr_t)__sh32_tls_tcb_offset);
	printf("handlers ill=%08lx slot=%08lx cpu_addr=%08lx dma_addr=%08lx nmi=%08lx ubc=%08lx\n",
	    (unsigned long)(uintptr_t)__exception_illegal_instruction,
	    (unsigned long)(uintptr_t)__exception_illegal_slot,
	    (unsigned long)(uintptr_t)__exception_cpu_address_error,
	    (unsigned long)(uintptr_t)__exception_dma_address_error,
	    (unsigned long)(uintptr_t)__exception_nmi,
	    (unsigned long)(uintptr_t)__exception_user_break_master);
	_state_print("early", &_at_early);
	_state_print("main", &_at_main);
	_state_print("started", &_at_started);
	printf("tls value=%08lx\n", (unsigned long)tls);
	printf("heap end=%08lx\n", (unsigned long)_heap_end);
	printf("memory cram=%08lx vdp1=%08lx\n", (unsigned long)cram, (unsigned long)vdp1);
	printf("start_options: done\n");

	return 0;
}
