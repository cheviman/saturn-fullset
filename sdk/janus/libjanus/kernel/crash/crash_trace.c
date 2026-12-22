/**
 *    Name:         crash_trace.c
 *    Description:  Where a program failed and through which calls it got there (#25), from the registers, the stack
 *                  and the program's symbol table (jsym.h)
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     21-12-2026 (0.2.0: the access by #364's rule, one or two instructions before PC, #679)
 *                  30-11-2026
 *                  09-12-2026 (#583: main's caller, __sys_main_enter, ends the list; libsgl has no start of its own)
 *    Author:       Sebastian Toyos
 *
 *    What can't be known is not guessed: the list of frames stops there, and the text says so with a `?`. Every read
 *    goes through _read16 and _read32, which take only aligned addresses in work RAM, so a crashed program's
 *    registers and stack can't make this fail in turn.
 *
 *    The opcodes are the SH7604 hardware manual's, tables 2.12 to 2.17.
 */

// Every program links this and only a crash runs it: the smallest code, not the fastest.
#pragma GCC optimize ("Os")

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>

#include <scu/map.h>

#include "crash-internal.h"

// Work RAM, where a program's code and its stacks are (scu/map.h), without the cache-through bit (SH7604 hardware
// manual, table 8.2, p. 216).
#define PHYSICAL(address)	((address) & ~CPU_CACHE_THROUGH)
#define LWRAM_START		PHYSICAL(LWRAM(0))
#define LWRAM_END		PHYSICAL(LWRAM(LWRAM_SIZE))
#define HWRAM_START		PHYSICAL(HWRAM(0))
#define HWRAM_END		PHYSICAL(HWRAM(HWRAM_SIZE))

#define REG_R0			0
#define REG_R14			14
#define REG_R15			15

// The branches, by what they do after the delay slot, when they have one.
#define OP_RTS			0x000B
#define OP_RTE			0x002B
#define OP_JSR(op)		(((op) & 0xF0FF) == 0x400B)
#define OP_JMP(op)		(((op) & 0xF0FF) == 0x402B)
#define OP_BSRF(op)		(((op) & 0xF0FF) == 0x0003)
#define OP_BRAF(op)		(((op) & 0xF0FF) == 0x0023)
#define OP_BSR(op)		(((op) & 0xF000) == 0xB000)
#define OP_BRA(op)		(((op) & 0xF000) == 0xA000)
#define OP_BT(op)		(((op) & 0xFF00) == 0x8900)
#define OP_BF(op)		(((op) & 0xFF00) == 0x8B00)
#define OP_BT_S(op)		(((op) & 0xFF00) == 0x8D00)
#define OP_BF_S(op)		(((op) & 0xFF00) == 0x8F00)

// What a call's delay slot may do to the stack.
#define OP_ADD_R15(op)		(((op) & 0xFF00) == 0x7F00)	// ADD #imm,R15
#define OP_PUSH(op)		(((op) & 0xFF0F) == 0x2F06)	// MOV.L Rm,@-R15
#define OP_PUSH_R14		0x2FE6

// How long a CPU address error takes to be accepted, in instructions after the one whose access errs (the console,
// docs/decisions.md, #161, #162, #233 and #364): one, and two when the access is the first half of its fetch longword
// (its PC's A1 is clear) and it is in a delay slot, or the next instruction accesses data too, or it is a word's
// write (_late). A delayed branch and its slot aren't parted, so a branch that is the one instruction takes its slot
// with it.
//? A write to the on-chip modules takes two (#161), and isn't looked for: it shows as `near`. What the console
//? does with a branch right after the access isn't measured (rows 49 and 50 of sh2_exceptions); this is the native's.
#define LATE_MAX		2UL
#define OP_SIZE			2UL
// The bit of an instruction's address that says which half of its fetch longword it is.
#define FETCH_SECOND_HALF	2UL

// Every access of any size from here up can be a CPU address error, by its size (table 4.6, p. 71): the on-chip
// modules'.
#define ON_CHIP_START		0xFFFFFE00UL

// How many instructions before a call its register's constant is looked for in.
#define CALL_CONSTANT_OPS	32

// How sure an access is the one that erred, with the registers as they are at PC.
#define SCORE_NONE		0	// its address is fine, and nothing has changed it since
#define SCORE_CHANGED		1	// its address is fine, but a register it comes from has changed since
#define SCORE_BAD		2	// its address is one that errs

typedef enum {
	PLACE_FUNCTION,		// in PC's own function
	PLACE_CALLER,		// before or in the delay slot of the call that PC is at the start of
	PLACE_CALLEE		// before or in the delay slot of the return that PC is right after
} place_t;

// An access, as its instruction says.
typedef struct {
	uint32_t address;
	uint32_t size;
	// The registers the address comes from and the one it loads, a bit each.
	uint32_t bases;
	uint32_t loaded;
} access_t;

typedef struct {
	uint32_t address;
	uint32_t score;
	place_t place;
	// For PLACE_CALLEE, the call that went to it.
	uint32_t call;
	bool tied;
} best_t;

typedef struct {
	uint32_t r14;
	uint32_t r15;
	uint32_t pr;
	// PR still holds what the frame was called with: only the first frame, when it wasn't making a call.
	bool pr_live;
	// Nothing from here up is the program's stack any more: the crash's own code runs there (a stack overflow).
	uint32_t limit;
} state_t;

static bool
_readable(uint32_t address, uint32_t size)
{
	const uint32_t physical = PHYSICAL(address);

	if ((address & (size - 1)) != 0) {
		return false;
	}

	return (((physical >= HWRAM_START) && (physical < HWRAM_END)) ||
	    ((physical >= LWRAM_START) && (physical < LWRAM_END)));
}

static bool
_read16(uint32_t address, uint16_t *value)
{
	if (!_readable(address, sizeof(*value))) {
		return false;
	}

	*value = *(const volatile uint16_t *)address;

	return true;
}

static bool
_read32(uint32_t address, uint32_t *value)
{
	if (!_readable(address, sizeof(*value))) {
		return false;
	}

	*value = *(const volatile uint32_t *)address;

	return true;
}

static uint32_t
_reg(const cpu_registers_t *regs, uint32_t n)
{
	return (n == REG_R15) ? regs->sp : regs->r[n];
}

// ============================================================================
//   THE CODE
// ============================================================================
static bool
_op_call(uint16_t op)
{
	return (OP_JSR(op) || OP_BSR(op) || OP_BSRF(op));
}

// A branch always taken, or a call: what follows its delay slot isn't what runs next.
static bool
_op_jump(uint16_t op)
{
	return (_op_call(op) || OP_JMP(op) || OP_BRA(op) || OP_BRAF(op) || (op == OP_RTS) || (op == OP_RTE));
}

static bool
_op_delayed(uint16_t op)
{
	return (_op_jump(op) || OP_BT_S(op) || OP_BF_S(op));
}

// Where a branch with a displacement goes. False for the others.
static bool
_op_target(uint32_t address, uint16_t op, uint32_t *target)
{
	if (OP_BRA(op) || OP_BSR(op)) {
		// 12 signed bits
		*target = address + 4 + (uint32_t)(((int32_t)((uint32_t)op << 20)) >> 19);
		return true;
	}

	if (OP_BT(op) || OP_BF(op) || OP_BT_S(op) || OP_BF_S(op)) {
		*target = address + 4 + (uint32_t)((int32_t)(int8_t)(op & 0xFF) * 2);
		return true;
	}

	return false;
}

// Whether the instruction at the address is a delay slot: the one before it says.
static bool
_slot(uint32_t address)
{
	uint16_t op;

	return (_read16(address - sizeof(op), &op) && _op_delayed(op));
}

static void
_access_set(const cpu_registers_t *regs, access_t *access, uint32_t base, uint32_t offset, uint32_t size)
{
	access->address = _reg(regs, base) + offset;
	access->size = size;
	access->bases = 1UL << base;
}

// The address an instruction accesses, with the registers as they are. A post-increment or a pre-decrement moves the
// base by the access's size, so it is as misaligned as before. False for the rest, and for a PC-relative read, which
// can't err, TAS.B, whose error isn't late (#161), and the logic operations on @(R0,GBR), which are bytes.
static bool
_access_decode(const cpu_registers_t *regs, uint16_t op, access_t *access)
{
	const uint32_t n = (op >> 8) & 0xF;
	const uint32_t m = (op >> 4) & 0xF;
	const uint32_t low = op & 0xF;
	// Bytes, words and longwords are 0, 1 and 2 in the low bits of the MOVs' codes.
	const uint32_t size = 1UL << (low & 0x3);

	access->loaded = 0;

	switch (op >> 12) {
	case 0x0:
		if ((low >= 0x4) && (low <= 0x6)) {		// MOV.s Rm,@(R0,Rn)
			_access_set(regs, access, n, regs->r[REG_R0], size);
			access->bases |= 1UL << REG_R0;
			return true;
		}
		if ((low >= 0xC) && (low <= 0xE)) {		// MOV.s @(R0,Rm),Rn
			_access_set(regs, access, m, regs->r[REG_R0], size);
			access->bases |= 1UL << REG_R0;
			access->loaded = 1UL << n;
			return true;
		}
		break;
	case 0x1:						// MOV.L Rm,@(disp,Rn)
		_access_set(regs, access, n, low * 4, 4);
		return true;
	case 0x2:
		if ((low <= 0x6) && (low != 0x3)) {		// MOV.s Rm,@Rn and MOV.s Rm,@-Rn
			_access_set(regs, access, n, 0, size);
			return true;
		}
		break;
	case 0x4:
		// STS.L and STC.L to @-Rn, LDS.L and LDC.L from @Rn+, of MACH, MACL and PR or SR, GBR and VBR
		if ((m <= 2) && ((low == 0x2) || (low == 0x3) || (low == 0x6) || (low == 0x7))) {
			_access_set(regs, access, n, 0, 4);
			return true;
		}
		break;
	case 0x5:						// MOV.L @(disp,Rm),Rn
		_access_set(regs, access, m, low * 4, 4);
		access->loaded = 1UL << n;
		return true;
	case 0x6:
		if ((low <= 0x6) && (low != 0x3)) {		// MOV.s @Rm,Rn and MOV.s @Rm+,Rn
			_access_set(regs, access, m, 0, size);
			access->loaded = 1UL << n;
			return true;
		}
		break;
	case 0x8:
		if ((n == 0x0) || (n == 0x1)) {			// MOV.B and MOV.W R0,@(disp,Rn)
			_access_set(regs, access, m, low << n, 1UL << n);
			return true;
		}
		if ((n == 0x4) || (n == 0x5)) {			// MOV.B and MOV.W @(disp,Rm),R0
			_access_set(regs, access, m, low << (n - 4), 1UL << (n - 4));
			access->loaded = 1UL << REG_R0;
			return true;
		}
		break;
	case 0xC:
		// MOV.s with @(disp,GBR). Nothing that can run between the access and PC changes GBR but an LDC.
		if ((n <= 0x2) || ((n >= 0x4) && (n <= 0x6))) {
			access->size = 1UL << (n & 0x3);
			access->address = regs->gbr + ((op & 0xFFUL) << (n & 0x3));
			access->bases = 0;
			return true;
		}
		break;
	default:
		break;
	}

	// MAC.L and MAC.W @Rm+,@Rn+: either may be the one that erred.
	if (((op & 0xF00F) == 0x000F) || ((op & 0xF00F) == 0x400F)) {
		access->size = ((op >> 12) == 0x0) ? 4 : 2;
		access->address = _reg(regs, m) | _reg(regs, n);
		access->bases = (1UL << m) | (1UL << n);
		return true;
	}

	return false;
}

// Whether the instruction at the address may write one of the registers, a bit each: nearly every one that writes
// one writes its second digit, and the others R0 or a post-increment's base. An address of 0 is no instruction.
static bool
_may_write(uint32_t address, uint32_t registers)
{
	uint16_t op;

	if ((address == 0) || !_read16(address, &op)) {
		return false;
	}

	uint32_t written = 1UL << ((op >> 8) & 0xF);

	if (((op >> 12) == 0x6) || ((op & 0xB00F) == 0x000F)) {
		written |= 1UL << ((op >> 4) & 0xF);
	}
	if (((op >> 12) == 0x8) || ((op >> 12) == 0xC)) {
		written = 1UL << REG_R0;
	}

	return ((written & registers) != 0);
}

// ============================================================================
//   THE ACCESS THAT ERRED
// ============================================================================
// Takes the access at the address if it may be the one that erred, as sure as it is. `ran` and `ran_2` are the
// instructions that ran between it and PC, or 0, and `call` is PLACE_CALLEE's.
static void
_callee_candidate(best_t *best, const cpu_registers_t *regs, uint32_t address, place_t place, uint32_t ran,
    uint32_t ran_2, uint32_t call)
{
	uint16_t op;
	access_t access;

	if (!_read16(address, &op) || !_access_decode(regs, op, &access)) {
		return;
	}

	uint32_t score = SCORE_NONE;

	if (((access.address & (access.size - 1)) != 0) || (access.address >= ON_CHIP_START)) {
		score = SCORE_BAD;
	} else if (((access.loaded & access.bases) != 0) || _may_write(ran, access.bases) ||
	    _may_write(ran_2, access.bases)) {
		score = SCORE_CHANGED;
	}

	if ((score == SCORE_NONE) || (score < best->score)) {
		return;
	}

	if (score > best->score) {
		best->address = address;
		best->score = score;
		best->place = place;
		best->call = call;
		best->tied = false;
	} else if (address != best->address) {
		best->tied = true;
	}
}

// The function a call goes to: its displacement, or what the code before it puts in its register, the constant GCC
// loads (MOV.L @(disp,PC),Rn). The register itself may be something else by now. False when it isn't found.
static bool
_call_target(uint32_t call, uint32_t *target)
{
	uint16_t op;

	if (!_read16(call, &op)) {
		return false;
	}

	if (OP_BSR(op)) {
		return _op_target(call, op, target);
	}

	if (!OP_JSR(op)) {
		return false;
	}

	const uint32_t n = (op >> 8) & 0xF;

	for (uint32_t i = 1; i <= CALL_CONSTANT_OPS; i++) {
		const uint32_t address = call - (i * sizeof(op));

		if (!_read16(address, &op) || (_op_jump(op) && !_op_call(op))) {
			return false;
		}
		if (((op >> 12) == 0xD) && (((op >> 8) & 0xF) == n)) {
			return _read32((address & ~3UL) + 4 + ((op & 0xFFUL) * 4), target);
		}
		if (_may_write(address, 1UL << n)) {
			return false;
		}
	}

	return false;
}

// Whether the instruction accesses data: what _access_decode reads, and the ones it leaves out because they can't be
// the access that erred late.
static bool
_op_accesses(const cpu_registers_t *regs, uint16_t op)
{
	access_t access;

	return (_access_decode(regs, op, &access) ||
	    ((op >> 12) == 0x9) || ((op >> 12) == 0xD) ||	// MOV.W and MOV.L @(disp,PC),Rn
	    ((op & 0xFC00) == 0xCC00) ||			// TST.B, AND.B, XOR.B and OR.B #imm,@(R0,GBR)
	    ((op & 0xF0FF) == 0x401B));				// TAS.B @Rn
}

// Whether the instruction writes a word.
static bool
_op_writes_word(uint16_t op)
{
	return (((op & 0xF00F) == 0x0005) ||			// MOV.W Rm,@(R0,Rn)
	    ((op & 0xF00F) == 0x2001) || ((op & 0xF00F) == 0x2005) ||	// MOV.W Rm,@Rn and Rm,@-Rn
	    ((op & 0xFF00) == 0x8100) ||			// MOV.W R0,@(disp,Rn)
	    ((op & 0xFF00) == 0xC100));				// MOV.W R0,@(disp,GBR)
}

// How many instructions end after the access at the address before its error is taken, 1 or 2.
//? Measured on the console with a longword's write and a word's read as the access, and a longword's write as the
//? next one's (#364). The next one a read, PC-relative or not, is taken as any access, as the native takes it; so is
//? a slot at A1 clear whose target is in its own longword.
static uint32_t
_late(const cpu_registers_t *regs, uint32_t address, bool slot)
{
	uint16_t op;

	if ((address & FETCH_SECOND_HALF) != 0) {
		return 1;
	}
	if (slot || (_read16(address, &op) && _op_writes_word(op)) ||
	    (_read16(address + OP_SIZE, &op) && _op_accesses(regs, op))) {
		return LATE_MAX;
	}

	return 1;
}

// The accesses outside a delay slot whose error is taken after the instruction at `last`, which `ran` is too unless
// it is a branch: then `ran` is its slot. Between a late access and `last` runs one more, which can't be a branch.
static void
_before_find(best_t *best, const cpu_registers_t *regs, uint32_t last, place_t place, uint32_t ran, uint32_t call)
{
	for (uint32_t late = 1; late <= LATE_MAX; late++) {
		const uint32_t address = last - (late * OP_SIZE);

		if (_slot(address) || ((late > 1) && _slot(last)) || (_late(regs, address, false) != late)) {
			continue;
		}
		_callee_candidate(best, regs, address, place, ran, (late > 1) ? (last - OP_SIZE) : 0, call);
	}
}

// The access in the delay slot at the address, whose branch goes to `target`, when its error is taken at PC.
static void
_slot_find(best_t *best, const cpu_registers_t *regs, uint32_t address, uint32_t target, place_t place, uint32_t call)
{
	const uint32_t late = _late(regs, address, true);

	if ((target + (late * OP_SIZE)) == regs->pc) {
		_callee_candidate(best, regs, address, place, target, (late > 1) ? (target + OP_SIZE) : 0, call);
	}
}

// The accesses before the returns of the function a call goes to, or in their delay slots.
static void
_returns_find(best_t *best, const cpu_registers_t *regs, const jsym_t *sym, uint32_t call)
{
	uint16_t op;
	uint32_t callee;
	jsym_where_t where;

	if (!_read16(call, &op) || !_op_call(op) ||
	    !_call_target(call, &callee) || !jsym_where(sym, callee, &where) || (where.function_start != callee)) {
		return;
	}

	for (uint32_t offset = 0; offset < where.function_size; offset += sizeof(op)) {
		const uint32_t ret = callee + offset;

		if (!_read16(ret, &op) || (op != OP_RTS)) {
			continue;
		}
		if ((call + CRASH_CALL_SIZE) == regs->pc) {
			_before_find(best, regs, ret, PLACE_CALLEE, ret + OP_SIZE, call);
		}
		_slot_find(best, regs, ret + OP_SIZE, call + CRASH_CALL_SIZE, PLACE_CALLEE, call);
	}
}

// The accesses PC can come from, by how late the error is taken. False when none of them can have erred, or when
// two of them can, and then which one did isn't known.
static bool
_access_find(const cpu_registers_t *regs, const jsym_t *sym, best_t *best)
{
	const uint32_t pc = regs->pc;

	uint16_t op;
	jsym_where_t where;

	best->address = 0;
	best->score = SCORE_NONE;
	best->place = PLACE_FUNCTION;
	best->call = 0;
	best->tied = false;

	// In a row: the access, the instructions that ran, PC.
	if (_read16(pc - OP_SIZE, &op) && !_op_jump(op) && !_slot(pc - OP_SIZE)) {
		_before_find(best, regs, pc - OP_SIZE, PLACE_FUNCTION, pc - OP_SIZE, 0);
	}
	// The same with a conditional branch that wasn't taken and its slot, or with the access in such a slot.
	if (_read16(pc - (2 * OP_SIZE), &op) && (OP_BT_S(op) || OP_BF_S(op))) {
		_before_find(best, regs, pc - (2 * OP_SIZE), PLACE_FUNCTION, pc - OP_SIZE, 0);
	}
	for (uint32_t late = 1; late <= LATE_MAX; late++) {
		const uint32_t slot = pc - ((late + 1) * OP_SIZE);

		if (_read16(slot - OP_SIZE, &op) && (OP_BT_S(op) || OP_BF_S(op))) {
			_slot_find(best, regs, slot, slot + OP_SIZE, PLACE_FUNCTION, 0);
		}
	}

	if ((sym == NULL) || !jsym_where(sym, pc, &where)) {
		return ((best->score != SCORE_NONE) && !best->tied);
	}

	// Through a branch of the function. A constant between its instructions can look like one; what it would name
	// has to be an access that can have erred.
	for (uint32_t offset = 0; offset < where.function_size; offset += sizeof(op)) {
		const uint32_t branch = where.function_start + offset;
		uint32_t target;

		if (!_read16(branch, &op) || OP_BSR(op) || !_op_target(branch, op, &target)) {
			continue;
		}

		if (target == pc) {
			_before_find(best, regs, branch, PLACE_FUNCTION, _op_delayed(op) ? (branch + OP_SIZE) : 0, 0);
		}
		if (_op_delayed(op)) {
			_slot_find(best, regs, branch + OP_SIZE, target, PLACE_FUNCTION, 0);
		}
	}

	// Through the call that PR returns after, when PC is at the start of a function.
	const uint32_t call = regs->pr - CRASH_CALL_SIZE;

	if (_read16(call, &op) && _op_call(op)) {
		if (pc == where.function_start) {
			_before_find(best, regs, call, PLACE_CALLER, call + OP_SIZE, 0);
		}
		_slot_find(best, regs, call + OP_SIZE, where.function_start, PLACE_CALLER, 0);
	}

	// Through the return from a call before PC: right before it, or with what ran after a return's slot between. PR
	// can't say which, as those instructions may be the ones that take the caller's own PR back.
	for (uint32_t ran = 0; ran <= LATE_MAX; ran++) {
		_returns_find(best, regs, sym, pc - (ran * OP_SIZE) - CRASH_CALL_SIZE);
	}

	return ((best->score != SCORE_NONE) && !best->tied);
}

// ============================================================================
//   THE CALLS
// ============================================================================
// The first functions of each CPU: nothing called them, so the list of frames ends there. Janus's start, the program
// on the SGL face's too since #583: __sys_init, and __sys_main_enter (janus-crt0.sx), which calls main. Weak
// references, 0 in a program without Janus's start (a disc of its own start file); no function is at 0, so it
// matches none. Each declared with its own type (init.c's): another type warned at every program's link, where LTO
// sees both (-Wlto-type-mismatch).
static bool
_base(uint32_t function)
{
	extern void __sys_init(void) __weak;
	extern void __sys_main_enter(uint32_t sr, const void *stack, char **argv) __weak;
	extern void __slave_polling_entry(void);
	extern void __slave_ici_entry(void);

	return ((function == (uint32_t)__sys_init) ||
	    (function == (uint32_t)__sys_main_enter) ||
	    (function == (uint32_t)__slave_polling_entry) ||
	    (function == (uint32_t)__slave_ici_entry));
}

// Whether the function returns from an exception: it is in a vector, and nothing called it. Its unwind data gives PR,
// as any function's, but that is the PR of the code it interrupted. A constant between the instructions can look
// like an RTE, and then the list of frames ends too soon.
//? Where the interrupted code was is on the stack, past what the prologue saved, and isn't followed.
static bool
_handler(const jsym_where_t *where)
{
	uint16_t op;

	for (uint32_t offset = 0; offset < where->function_size; offset += sizeof(op)) {
		if (_read16(where->function_start + offset, &op) && (op == OP_RTE)) {
			return true;
		}
	}

	return false;
}

static bool
_stack_read(const state_t *state, uint32_t address, uint32_t *value)
{
	return ((address >= state->r15) && (address < state->limit) && _read32(address, value));
}

// From a frame to its caller: the state becomes the caller's, and *ret is the address it goes back to. The rule is
// the one at the address, PC itself or a call.
//
// For a call it is the rule before its delay slot, and what the slot does to the stack is added here. The rule
// after the slot (a row at the return address) can't be told apart from one that belongs to other code: a call that
// doesn't return has anything after it. GCC does put the frame's room in the first call's slot (`add #-80,r15`),
// and the rule before it would be that many bytes short.
static bool
_caller(const jsym_t *sym, uint32_t address, bool call, state_t *state, uint32_t *ret)
{
	jsym_rule_t rule;
	jsym_where_t where;

	if (!jsym_where(sym, address, &where) || _handler(&where) || !jsym_rule(sym, address, &rule)) {
		return false;
	}

	uint16_t slot;

	if (call && !rule.cfa_r14 && _read16(address + 2, &slot)) {
		if (OP_ADD_R15(slot)) {
			rule.cfa_offset -= (uint32_t)(int32_t)(int8_t)(slot & 0xFF);
		} else if (OP_PUSH(slot)) {
			rule.cfa_offset += sizeof(uint32_t);
			if (slot == OP_PUSH_R14) {
				rule.r14_offset = -(int32_t)rule.cfa_offset;
			}
		}
	}

	const uint32_t cfa = (rule.cfa_r14 ? state->r14 : state->r15) + rule.cfa_offset;

	// The stack grows down, so a caller's frame is above. A frame that made a call has PR in it, 4 bytes or more.
	if ((cfa < state->r15) || (cfa > state->limit) || (!state->pr_live && (cfa == state->r15))) {
		return false;
	}

	if (rule.pr_offset != 0) {
		if (!_stack_read(state, cfa + (uint32_t)rule.pr_offset, ret)) {
			return false;
		}
	} else if (state->pr_live) {
		*ret = state->pr;
	} else {
		return false;
	}

	if ((rule.r14_offset != 0) && !_stack_read(state, cfa + (uint32_t)rule.r14_offset, &state->r14)) {
		return false;
	}

	state->r15 = cfa;
	state->pr_live = false;

	return true;
}

static void
_frame_add(crash_t *crash, uint32_t address)
{
	crash->frames[crash->frame_count] = address;
	crash->frame_count++;
}

// The frames from a call up, the call's own included.
static void
_calls_trace(crash_t *crash, const jsym_t *sym, uint32_t call, state_t *state)
{
	for (;;) {
		jsym_where_t where;
		uint32_t ret;

		const bool base = (jsym_where(sym, call, &where) && _base(where.function_start));

		// The first functions aren't listed, unless the failure is in one.
		if (base && (crash->frame_count > 0)) {
			crash->end = CRASH_END_BASE;
			return;
		}

		if (crash->frame_count == CRASH_FRAMES) {
			crash->end = CRASH_END_MORE;
			return;
		}

		_frame_add(crash, call);

		if (base) {
			crash->end = CRASH_END_BASE;
			return;
		}

		if (!_caller(sym, call, true, state, &ret) || ((ret & 1) != 0) || (ret < CRASH_CALL_SIZE)) {
			return;
		}

		call = ret - CRASH_CALL_SIZE;
	}
}

void
__crash_trace(crash_t *crash, const jsym_t *sym)
{
	const cpu_registers_t * const regs = &crash->regs;

	state_t state = {
		.r14 = regs->r[REG_R14],
		.r15 = regs->sp,
		.pr = regs->pr,
		.pr_live = true,
		.limit = crash->stack_limit
	};

	jsym_where_t where;
	uint32_t ret;

	if (crash->at == CRASH_AT_CALL) {
		// The registers are the call's, after its delay slot: what it called has touched none of them.
		state.pr_live = false;
		if (sym == NULL) {
			_frame_add(crash, regs->pr - CRASH_CALL_SIZE);
		} else {
			_calls_trace(crash, sym, regs->pr - CRASH_CALL_SIZE, &state);
		}
		return;
	}

	best_t best;
	bool found = false;

	best.address = regs->pc;
	best.place = PLACE_FUNCTION;
	best.call = 0;

	crash->near = (crash->at == CRASH_AT_NEAR);

	// A fetch at an odd address is an address error too, and then PC is that address (#161).
	if ((crash->at == CRASH_AT_ACCESS) && _readable(regs->pc, sizeof(uint16_t))) {
		found = _access_find(regs, sym, &best);
		if (!found) {
			best.address = regs->pc;
			best.place = PLACE_FUNCTION;
			crash->near = true;
		}
	}

	if (best.place != PLACE_CALLER) {
		_frame_add(crash, best.address);
	}

	if (sym == NULL) {
		return;
	}

	if (((regs->pc & 1) != 0) || !jsym_where(sym, regs->pc, &where)) {
		// PC isn't in the program's code. When the instruction before PR's delay slot is a JSR and its register
		// still holds PC, that call is how it got there, with nothing of the program run since.
		uint16_t op;

		if (_read16(regs->pr - CRASH_CALL_SIZE, &op) && OP_JSR(op) && (_reg(regs, (op >> 8) & 0xF) == regs->pc)) {
			state.pr_live = false;
			_calls_trace(crash, sym, regs->pr - CRASH_CALL_SIZE, &state);
		} else {
			crash->pr_shown = true;
		}
		return;
	}

	if (best.place == PLACE_CALLEE) {
		// PC's function is the caller already, at its call.
		_frame_add(crash, best.call);
	}

	if (_base(where.function_start)) {
		crash->end = CRASH_END_BASE;
		return;
	}

	if (!_caller(sym, regs->pc, false, &state, &ret) || ((ret & 1) != 0) || (ret < CRASH_CALL_SIZE)) {
		if (best.place == PLACE_CALLER) {
			_frame_add(crash, best.address);
		} else {
			crash->pr_shown = (best.place != PLACE_CALLEE);
		}
		return;
	}

	if (best.place == PLACE_CALLER) {
		// The caller's frame, at the access and not at the call. Its own caller comes from the call's rule.
		_calls_trace(crash, sym, ret - CRASH_CALL_SIZE, &state);
		crash->frames[0] = best.address;
		return;
	}

	_calls_trace(crash, sym, ret - CRASH_CALL_SIZE, &state);
}
