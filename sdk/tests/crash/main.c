/**
 *    Name:         main.c
 *    Description:  Failures on the master SH-2 (#25): the screen must say the exception, the registers, and the
 *                  function and source line of the failure and of each caller
 *    Version:      0.1.2
 *    Created:      30-11-2026
 *    Modified:     05-12-2026 (#25: CRASH_STACK_PAINT)
 *    Author:       Sebastian Toyos
 *
 *    Built once for each case (CMakeLists.txt). level.h says what the "frame N" marks are. With CRASH_STACK_PAINT the
 *    stack below main is painted before the failure, for crash.py to read how much of it the crash took.
 */

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <janus.h>

#include "jsym.h"

#include "level.h"

#define CASE_ADDRESS	0	// a longword read from a misaligned address, three calls deep
#define CASE_UNDEFINED	1	// undefined code, three calls deep
#define CASE_NULL	2	// a NULL dereference GCC sees, so it calls abort()
#define CASE_ASSERT	3	// a failed assert
#define CASE_UNKNOWN	4	// a call that goes through a function with no unwind data
#define CASE_REGISTERS	5	// known values in the registers
#define CASE_WILD	6	// a call to an odd address
#define CASE_COPY	7	// in memcpy's place: an address error in a function with no unwind data
#define CASE_PLACE	8	// the places an address error can come from (places.sx), by CRASH_PLACE
#define CASE_BROKEN	9	// CASE_ADDRESS with the heap written over and the VDP2 left so it shows nothing
#define CASE_OVERWRITE	10	// CASE_ADDRESS with the symbols written over
#define CASE_NESTED	11	// an assert whose text can't be read
#define CASE_INTERRUPT	12	// in a function that a handler in a vector calls
#define CASE_OVERSIZE	13	// CASE_ADDRESS with the symbols' size written over (#410)
#define CASE_HEAP	14	// CASE_ADDRESS when malloc gives nothing: crash.py runs it with a size past work RAM (#410)
#define CASE_CFI	15	// CASE_ADDRESS called through assembly whose unwind rows are in .eh_frame (cfi.sx, #397)
#define CASE_CXX	16	// CASE_ADDRESS called through C++ built with -fexceptions (cxx_frame.cpp, #397)

#ifndef CRASH_CASE
#error "CRASH_CASE is set by CMakeLists.txt: one of the cases above"
#endif

static volatile uint32_t _address = MISALIGNED_ADDRESS;
static volatile uint32_t _zero;

#ifdef CRASH_STACK_PAINT
// #25: how much stack a crash's own code takes, against CRASH_STACK_ROOM (kernel/crash/crash.c). The words below
// stack_paint's stack pointer are painted with the interrupts masked, so that only the failure and the crash write
// there, and crash.py reads after the crash how far down the paint was written over. 4 KB, within the master's
// stack below main (0x2200 bytes, saturn.cmake's IP_MASTER_STACK_SIZE).
#define STACK_PAINT_BYTES	0x1000
#define STACK_PAINT_WORD	0x5AA5C33CUL
#define MASK_ALL		15	// SR's I3-I0: every interrupt but the NMI

// Where the paint is, for crash.py, which finds them with nm.
volatile uint32_t __used crash_paint_top;
volatile uint32_t __used crash_paint_bottom;

static void LEVEL
stack_paint(void)
{
	uint32_t sp;

	__asm__ volatile ("mov r15, %0" : "=r" (sp));

	cpu_intc_mask_set(MASK_ALL);

	volatile uint32_t *word = (volatile uint32_t *)(sp & ~3UL);

	crash_paint_top = (uint32_t)word;
	for (uint32_t i = 0; i < (STACK_PAINT_BYTES / sizeof(uint32_t)); i++) {
		*--word = STACK_PAINT_WORD;
	}
	crash_paint_bottom = (uint32_t)word;
}
#endif

#if (CRASH_CASE == CASE_ADDRESS) || (CRASH_CASE == CASE_BROKEN) || (CRASH_CASE == CASE_OVERWRITE) || \
    (CRASH_CASE == CASE_OVERSIZE) || (CRASH_CASE == CASE_HEAP) || (CRASH_CASE == CASE_CFI) || \
    (CRASH_CASE == CASE_CXX)
static uint32_t LEVEL
level_three(uint32_t value)
{
	value += *(volatile uint32_t *)_address;			// ADDRESS: frame 0
	value ^= _zero;

	return value;
}

static uint32_t LEVEL
level_two(uint32_t value)
{
	const uint32_t read = level_three(value + 1);			// ADDRESS: frame 1

	return (read + _zero);
}

static uint32_t LEVEL
level_one(uint32_t value)
{
	return (level_two(value * 3) ^ value);				// ADDRESS: frame 2
}
#endif

#if CRASH_CASE == CASE_UNDEFINED
static uint32_t LEVEL
undefined_three(uint32_t value)
{
	__asm__ volatile (OP_UNDEFINED);				// UNDEFINED: frame 0

	return (value + _zero);
}

static uint32_t LEVEL
undefined_two(uint32_t value)
{
	uint32_t values[8];

	for (uint32_t i = 0; i < 8; i++) {
		values[i] = value + _zero;
	}

	const uint32_t read = undefined_three(values[_zero]);		// UNDEFINED: frame 1

	return (read + values[_zero + 1]);
}

static uint32_t LEVEL
undefined_one(uint32_t value)
{
	return (undefined_two(value * 3) ^ value);			// UNDEFINED: frame 2
}
#endif

#if CRASH_CASE == CASE_NULL
static uint32_t LEVEL
null_read(void)
{
	const volatile uint32_t * const nothing = NULL;

	return *nothing;						// NULL: frame 0
}

static uint32_t LEVEL
null_caller(uint32_t value)
{
	return (null_read() + value);					// NULL: frame 1
}
#endif

#if (CRASH_CASE == CASE_ASSERT) || (CRASH_CASE == CASE_NESTED)
static uint32_t LEVEL
check(uint32_t value)
{
#if CRASH_CASE == CASE_ASSERT
	assert((value - 2) == _zero);					// ASSERT: frame 0
#else
	// Reading the file's name is a CPU address error: a byte of the on-chip modules' longwords (SH7604 hardware
	// manual, table 4.6, p. 71; the console, #161, row 14).
	__assert_func((const char *)0xFFFFFF00, 1, "check", "nested");
#endif
	return (value ^ _zero);
}

static uint32_t LEVEL
check_caller(uint32_t value)
{
	return (check(value + 2) + value);				// ASSERT: frame 1
}
#endif

#if CRASH_CASE == CASE_UNKNOWN
// nounwind.sx: calls the function with no unwind data of its own.
extern uint32_t no_unwind_call(uint32_t (*function)(uint32_t value), uint32_t value);

static uint32_t LEVEL
unknown_inner(uint32_t value)
{
	value += *(volatile uint32_t *)_address;			// UNKNOWN: frame 0
	value ^= _zero;

	return value;
}

static uint32_t LEVEL
unknown_outer(uint32_t value)
{
	return (no_unwind_call(unknown_inner, value) + value);
}
#endif

#if CRASH_CASE == CASE_REGISTERS
// nounwind.sx: puts REGISTERS_VALUE's values in the registers and runs undefined code.
extern void registers_set(void);
#endif

#if CRASH_CASE == CASE_WILD
static uint32_t LEVEL
wild_call(uint32_t (*function)(uint32_t value), uint32_t value)
{
	return (function(value) + value);				// WILD: frame 1
}
#endif

#if CRASH_CASE == CASE_COPY
// nounwind.sx: copies longwords with no unwind data, as picolibc's memcpy has none.
extern void no_unwind_copy(uint32_t *to, const uint32_t *from, uint32_t count);

static uint32_t LEVEL
copy_caller(uint32_t value)
{
	static uint32_t _copy[4];

	no_unwind_copy(_copy, (const uint32_t *)_address, 4);		// COPY: frame 1

	return (_copy[_zero] + value);
}
#endif

#if CRASH_CASE == CASE_INTERRUPT
static uint32_t LEVEL
interrupt_fails(uint32_t value)
{
	value += *(volatile uint32_t *)_address;			// INTERRUPT: frame 0
	value ^= _zero;

	return value;
}

static void __interrupt_handler
interrupt_entry(void)
{
	_zero = interrupt_fails(_zero) & _zero;				// INTERRUPT: frame 1
}
#endif

#if CRASH_CASE == CASE_PLACE
// places.sx
extern uint32_t place_run(uint32_t address);
#endif

int
main(void)
{
	uint32_t value = _zero;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts(RUNNING_TEXT "\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

#ifdef CRASH_STACK_PAINT
	stack_paint();
#endif

#if CRASH_CASE == CASE_ADDRESS
	value = level_one(value + 5);					// ADDRESS: frame 3
#elif CRASH_CASE == CASE_BROKEN
	extern uint8_t _end[] __asm__ ("___end");
	// The mark, the symbols' size and their sum (jsym.h).
	extern const volatile uint32_t _symbols[] __asm__ ("___crash_symbols");

	// The heap, its control block included, all ones: an allocation there takes an address error of its own.
	// It starts after the symbols.
	volatile uint8_t * const heap = &_end[_symbols[1]];

	for (uint32_t i = 0; i < 0x10000; i++) {
		heap[i] = 0xFF;
	}

	// A fade to black, the screens inside a window that covers nothing, every bank's cycle pattern the CPU's
	// (#348's state), and colour RAM in mode 2, in both the registers and Janus's copy of them. VDP2 User's
	// Manual, ST-058-R2: COAR, COAG and COAB (p. 253), CLOFEN (p. 251), WCTLB (pp. 193-197) and RAMCTL (p. 45).
	static const struct {
		uint32_t offset;
		uint16_t value;
	} _hidden[] = {
		{ 0x110, 0x003F },
		{ 0x114, 0x0101 }, { 0x116, 0x0101 }, { 0x118, 0x0101 },
		{ 0x0D2, 0x0303 },
		{ 0x010, 0xEEEE }, { 0x012, 0xEEEE }, { 0x014, 0xEEEE }, { 0x016, 0xEEEE },
		{ 0x018, 0xEEEE }, { 0x01A, 0xEEEE },
		{ 0x00E, 0x2300 }
	};

	for (uint32_t i = 0; i < (sizeof(_hidden) / sizeof(_hidden[0])); i++) {
		MEMORY_WRITE(16, VDP2(_hidden[i].offset), _hidden[i].value);
		vdp2_regs_get()->buffer[_hidden[i].offset / 2] = _hidden[i].value;
	}

	value = level_one(value + 5);					// BROKEN: frame 3
#elif CRASH_CASE == CASE_OVERWRITE
	extern volatile uint8_t _table[] __asm__ ("___end");

	// One bit of the first function's name.
	_table[JSYM_HEADER_SIZE + 11] ^= 0x01;

	value = level_one(value + 5);					// OVERWRITE: frame 3
#elif CRASH_CASE == CASE_OVERSIZE
	// The mark, the symbols' size and their sum (jsym.h): a size that would take the sum past 4 GB, a multiple of
	// JSYM_EMBED_ALIGN, so that only its place past work RAM gives it away.
	extern volatile uint32_t _symbols[] __asm__ ("___crash_symbols");

	_symbols[1] = 0xFFFFFFF0;

	value = level_one(value + 5);					// OVERSIZE: frame 3
#elif CRASH_CASE == CASE_CFI
	extern uint32_t cfi_call(uint32_t (*function)(uint32_t), uint32_t value);

	value = cfi_call(level_one, value + 5);				// CFI: frame 4
#elif CRASH_CASE == CASE_CXX
	extern uint32_t cxx_call(uint32_t (*function)(uint32_t), uint32_t value);

	value = cxx_call(level_one, value + 5);				// CXX: frame 4
#elif CRASH_CASE == CASE_HEAP
	// crash.py gives this disc a symbols' size that puts the heap's start past its end: there is no heap, and the
	// crash says so. With one, the disc goes on running.
	if (malloc(16) == NULL) {
		value = level_one(value + 5);				// HEAP: frame 3
	}
#elif CRASH_CASE == CASE_UNDEFINED
	value = undefined_one(value + 5);				// UNDEFINED: frame 3
#elif CRASH_CASE == CASE_NULL
	value = null_caller(value + 5);					// NULL: frame 2
#elif (CRASH_CASE == CASE_ASSERT) || (CRASH_CASE == CASE_NESTED)
	value = check_caller(value + 5);				// ASSERT: frame 2
#elif CRASH_CASE == CASE_UNKNOWN
	value = unknown_outer(value + 5);
#elif CRASH_CASE == CASE_REGISTERS
	registers_set();
#elif CRASH_CASE == CASE_WILD
	value = wild_call((uint32_t (*)(uint32_t))(_address + 1), 5);	// WILD: frame 2
#elif CRASH_CASE == CASE_COPY
	value = copy_caller(value + 5);
#elif CRASH_CASE == CASE_INTERRUPT
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, interrupt_entry);
	smpc_smc_nmireq_call();
#elif CRASH_CASE == CASE_PLACE
	// Odd, so that a word errs as well as a longword.
	value = place_run(_address + 1);				// PLACE: main's
#endif

	// Nothing above comes back.
	dbgio_printf("it came back: %lu\n", (unsigned long)(value + _zero));
	dbgio_flush();
	vdp2_sync();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 7));
	vdp2_tvmd_display_set();
}
