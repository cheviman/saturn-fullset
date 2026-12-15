/**
 *    Name:         atomic.c
 *    Description:  The __atomic and __sync functions GCC calls for C11's and C++'s atomics on the SH-2 (#497): each
 *                  read-modify-write with the interrupts of its CPU masked and a TAS.B lock that keeps the other
 *                  CPU out; atomic_flag's test and set is TAS.B itself
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     15-12-2026 (0.2.0: __atomic_lock_abandon, the lock given back when Janus stops the slave, #793)
 *    Author:       Sebastian Toyos
 *
 *    Why functions and not an atomic model of GCC's. The SH-2 has one read-modify-write that the bus keeps whole,
 *    TAS.B: it reads a byte, sets its bit 7 and writes it back, and the bus is not released between the read and
 *    the write (SH7604 hardware manual, 7.10, p. 202), whatever other bus master asks for it, the other SH-2
 *    included. Nothing else is atomic: no load-linked, no compare-and-swap, nothing wider than a byte. For that GCC
 *    leaves every atomic read-modify-write, and every atomic of 8 bytes or of another size, to a call (its default
 *    model for the SH-2, none; the functions are libatomic's, which the toolchain doesn't build). GCC's other
 *    models don't fit the Saturn: soft-imask only masks the interrupts of the CPU that runs it, so it is atomic for
 *    one CPU, and the Saturn has two that share work RAM (GCC's manual says it is for single-core systems);
 *    soft-gusa is for the SH-3 and SH-4; soft-tcb needs every interrupt handler to take part. And soft-imask still
 *    leaves the 8-byte ones and the generic ones to calls (measured 08-12-2026 on GCC 14.3: __atomic_fetch_add_8,
 *    __atomic_compare_exchange_8, __atomic_load_8, __atomic_store_8, __atomic_load and __atomic_is_lock_free were
 *    called with it), so the functions are needed in any case, and here they serve both CPUs.
 *
 *    How each one is atomic:
 *     - against the interrupts of its own CPU, by raising SR's interrupt mask to 15 for the operation (I3-I0, SH7604
 *       hardware manual, 2.1.2, p. 16): every interrupt of level 15 or lower waits. The NMI, level 16, can't be
 *       masked (4.4.1, p. 72): an NMI handler must not call these functions, as it could find its own CPU holding
 *       the lock. Each SH-2 runs one thing at a time, and Janus's fibers switch only when one yields, so masking
 *       the interrupts is all one CPU needs;
 *     - against the other CPU, by one lock taken with TAS.B on a byte reached through the cache-through area
 *       (address | 0x20000000, table 7.3, p. 134): TAS.B's read never comes from the cache (8.4.4, p. 221), and its
 *       read and write are one bus operation, so of two CPUs that try at once one gets the byte at 0. The holder has
 *       its interrupts masked, so it gives the lock back after a few instructions;
 *     - the object itself is read and written at the address the program gives. Each SH-2's cache has no snoop
 *       function (8.5.3, p. 227): an object that both CPUs use must be one they reach through its cache-through
 *       address, as the manual asks of a flag the two share, or one CPU may read a value its cache kept. On one CPU
 *       any address serves: the cache writes through and updates its own line (8.4.2, p. 219).
 *    The memory order a call asks for is not looked at: each call is sequentially consistent, since it masks the
 *    interrupts and holds the lock for the whole operation, and the SH-2 executes in order (registers.h's
 *    cpu_reg_sr_set, 4.6.2). A call is also a barrier for the compiler.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <cpu/cache.h>
#include <cpu/registers.h>

// SR's interrupt mask at its highest, 15 in I3-I0 (bits 7-4, SH7604 hardware manual, 2.1.2, p. 16).
#define ATOMIC_SR_MASKED	CPU_SR_I_BITS_MASK

// The lock that keeps the other CPU out, one byte for every object: 0 when free, bit 7 set by the TAS.B that took
// it. In .bss, so it is 0 before main (__sys_init clears .bss before the slave can start); reached only through its
// cache-through address, so neither CPU's cache keeps a copy.
static uint8_t _atomic_lock;

#define ATOMIC_LOCK		((volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_atomic_lock))

// GCC's types for the functions of each size (its builtin types I1, I2, I4 and I8, unsigned).
typedef unsigned char atomic_i1_t;
typedef unsigned short atomic_i2_t;
typedef unsigned int atomic_i4_t;
typedef unsigned long long atomic_i8_t;

static inline uint32_t __always_inline
_atomic_enter(void)
{
	const uint32_t sr = cpu_reg_sr_get();

	cpu_reg_sr_set(sr | ATOMIC_SR_MASKED);

	// T is 1 when the byte was 0: the lock is this CPU's. Otherwise the other CPU has it: try again.
	__asm__ volatile ("1:\n"
	                  "\ttas.b @%0\n"
	                  "\tbf 1b"
	    : /* No outputs */
	    : "r" (ATOMIC_LOCK)
	    : "t", "memory");

	return sr;
}

// Called by the master once the slave is stopped (cpu-internal.h's __cpu_dual_slave_stopped, #793): a slave stopped
// inside an atomic would leave the lock taken, and the master's next atomic would wait for good. The lock, if taken,
// is the slave's: the master runs no stop path inside an atomic (a few instructions with its interrupts masked).
//? The object the slave was writing may be left half written: nothing tells.
void
__atomic_lock_abandon(void)
{
	*ATOMIC_LOCK = 0;
}

static inline void __always_inline
_atomic_leave(uint32_t sr)
{
	// The object's writes reach memory before this one: the CPU writes in order, and the cache writes through.
	__asm__ volatile ("" : : : "memory");
	*ATOMIC_LOCK = 0;

	cpu_reg_sr_set(sr);
}

static void
_atomic_copy(volatile uint8_t *dst, const volatile uint8_t *src, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		dst[i] = src[i];
	}
}

static bool
_atomic_equal(const volatile uint8_t *a, const volatile uint8_t *b, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		if (a[i] != b[i]) {
			return false;
		}
	}

	return true;
}

// __used on every function, as _exit.c says of _exit: GCC emits these calls only when it expands an atomic, which with
// LTO is in LTO's own output, after it has dropped what no LTO object named.

// The functions of one size, N bytes of type T: what libatomic gives for each size and what GCC's __sync builtins
// call.
#define ATOMIC_FETCH_OP(N, T, NAME, EXPR)                                                                     \
	__used T                                                                                               \
	__atomic_fetch_##NAME##_##N(volatile void *p, T v, int order __unused)                                \
	{                                                                                                      \
		volatile T * const object = p;                                                                 \
		const uint32_t sr = _atomic_enter();                                                           \
		const T old = *object;                                                                         \
		*object = (T)(EXPR);                                                                           \
		_atomic_leave(sr);                                                                             \
		return old;                                                                                    \
	}                                                                                                      \
	__used T                                                                                               \
	__atomic_##NAME##_fetch_##N(volatile void *p, T v, int order __unused)                                \
	{                                                                                                      \
		volatile T * const object = p;                                                                 \
		const uint32_t sr = _atomic_enter();                                                           \
		const T old = *object;                                                                         \
		const T new = (T)(EXPR);                                                                       \
		*object = new;                                                                                 \
		_atomic_leave(sr);                                                                             \
		return new;                                                                                    \
	}                                                                                                      \
	__used T                                                                                               \
	__sync_fetch_and_##NAME##_##N(volatile void *p, T v)                                                  \
	{                                                                                                      \
		return __atomic_fetch_##NAME##_##N(p, v, __ATOMIC_SEQ_CST);                                    \
	}                                                                                                      \
	__used T                                                                                               \
	__sync_##NAME##_and_fetch_##N(volatile void *p, T v)                                                  \
	{                                                                                                      \
		return __atomic_##NAME##_fetch_##N(p, v, __ATOMIC_SEQ_CST);                                    \
	}

#define ATOMIC_SIZE(N, T)                                                                                     \
	__used T                                                                                               \
	__atomic_load_##N(const volatile void *p, int order __unused)                                         \
	{                                                                                                      \
		const volatile T * const object = p;                                                           \
		const uint32_t sr = _atomic_enter();                                                           \
		const T value = *object;                                                                       \
		_atomic_leave(sr);                                                                             \
		return value;                                                                                  \
	}                                                                                                      \
	__used void                                                                                            \
	__atomic_store_##N(volatile void *p, T v, int order __unused)                                         \
	{                                                                                                      \
		volatile T * const object = p;                                                                 \
		const uint32_t sr = _atomic_enter();                                                           \
		*object = v;                                                                                   \
		_atomic_leave(sr);                                                                             \
	}                                                                                                      \
	__used T                                                                                               \
	__atomic_exchange_##N(volatile void *p, T v, int order __unused)                                      \
	{                                                                                                      \
		volatile T * const object = p;                                                                 \
		const uint32_t sr = _atomic_enter();                                                           \
		const T old = *object;                                                                         \
		*object = v;                                                                                   \
		_atomic_leave(sr);                                                                             \
		return old;                                                                                    \
	}                                                                                                      \
	__used bool                                                                                            \
	__atomic_compare_exchange_##N(volatile void *p, void *expected, T desired, bool weak __unused,        \
	    int success __unused, int failure __unused)                                                        \
	{                                                                                                      \
		volatile T * const object = p;                                                                 \
		T * const want = expected;                                                                     \
		const uint32_t sr = _atomic_enter();                                                           \
		const T old = *object;                                                                         \
		const bool equal = (old == *want);                                                             \
		if (equal) {                                                                                   \
			*object = desired;                                                                     \
		}                                                                                              \
		_atomic_leave(sr);                                                                             \
		if (!equal) {                                                                                  \
			*want = old;                                                                           \
		}                                                                                              \
		return equal;                                                                                  \
	}                                                                                                      \
	ATOMIC_FETCH_OP(N, T, add, old + v)                                                                    \
	ATOMIC_FETCH_OP(N, T, sub, old - v)                                                                    \
	ATOMIC_FETCH_OP(N, T, and, old & v)                                                                    \
	ATOMIC_FETCH_OP(N, T, or, old | v)                                                                     \
	ATOMIC_FETCH_OP(N, T, xor, old ^ v)                                                                    \
	ATOMIC_FETCH_OP(N, T, nand, ~(old & v))                                                                \
	__used bool                                                                                            \
	__sync_bool_compare_and_swap_##N(volatile void *p, T oldval, T newval)                                \
	{                                                                                                      \
		return __atomic_compare_exchange_##N(p, &oldval, newval, false, __ATOMIC_SEQ_CST,             \
		    __ATOMIC_SEQ_CST);                                                                         \
	}                                                                                                      \
	__used T                                                                                               \
	__sync_val_compare_and_swap_##N(volatile void *p, T oldval, T newval)                                 \
	{                                                                                                      \
		__atomic_compare_exchange_##N(p, &oldval, newval, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); \
		return oldval;                                                                                 \
	}                                                                                                      \
	__used T                                                                                               \
	__sync_lock_test_and_set_##N(volatile void *p, T v)                                                   \
	{                                                                                                      \
		return __atomic_exchange_##N(p, v, __ATOMIC_ACQUIRE);                                          \
	}                                                                                                      \
	__used void                                                                                            \
	__sync_lock_release_##N(volatile void *p)                                                             \
	{                                                                                                      \
		__atomic_store_##N(p, 0, __ATOMIC_RELEASE);                                                    \
	}

ATOMIC_SIZE(1, atomic_i1_t)
ATOMIC_SIZE(2, atomic_i2_t)
ATOMIC_SIZE(4, atomic_i4_t)
ATOMIC_SIZE(8, atomic_i8_t)

// The generic functions, for an object of any size: GCC calls them for a size it has no function of its own for
// (a structure of 12 bytes, say). The object is copied a byte at a time, so its alignment doesn't matter.
__used void
__atomic_load(size_t size, const volatile void *p, void *ret, int order __unused)
{
	const uint32_t sr = _atomic_enter();
	_atomic_copy(ret, p, size);
	_atomic_leave(sr);
}

__used void
__atomic_store(size_t size, volatile void *p, void *val, int order __unused)
{
	const uint32_t sr = _atomic_enter();
	_atomic_copy(p, val, size);
	_atomic_leave(sr);
}

// ret may be val: the old value goes out only after the new one is in.
__used void
__atomic_exchange(size_t size, volatile void *p, void *val, void *ret, int order __unused)
{
	volatile uint8_t * const object = p;
	volatile uint8_t * const value = val;
	volatile uint8_t * const old = ret;

	const uint32_t sr = _atomic_enter();
	for (size_t i = 0; i < size; i++) {
		const uint8_t byte = object[i];

		object[i] = value[i];
		old[i] = byte;
	}
	_atomic_leave(sr);
}

__used bool
__atomic_compare_exchange(size_t size, volatile void *p, void *expected, void *desired, int success __unused,
    int failure __unused)
{
	const uint32_t sr = _atomic_enter();
	const bool equal = _atomic_equal(p, expected, size);

	if (equal) {
		_atomic_copy(p, desired, size);
	} else {
		_atomic_copy(expected, p, size);
	}
	_atomic_leave(sr);

	return equal;
}

// Lock-free for no size: every read-modify-write takes the lock, and the other CPU waits for it. GCC calls this only
// where it can't answer at the compile (its __GCC_ATOMIC_*_LOCK_FREE are 1 on the SH-2, "sometimes").
__used bool
__atomic_is_lock_free(size_t size __unused, const volatile void *p __unused)
{
	return false;
}

// atomic_flag's test and set is TAS.B on the flag itself, with no lock: one bus operation, against both CPUs and
// every interrupt, and its read never comes from the cache (8.4.4, p. 221), so a flag works at any address. GCC's
// value for a set flag on the SH is 128, __GCC_ATOMIC_TEST_AND_SET_TRUEVAL, bit 7, which TAS.B sets; atomic_flag_clear
// is a plain store of 0. T is 1 when the byte was 0, that is when the flag was clear.
__used bool
__atomic_test_and_set(volatile void *p, int order __unused)
{
	uint32_t was_clear;

	__asm__ volatile ("tas.b @%1\n"
	                  "\tmovt %0"
	    : "=r" (was_clear)
	    : "r" (p)
	    : "t", "memory");

	return (was_clear == 0);
}

// A full barrier: the SH-2 executes and writes in order, so only the compiler has to be kept from moving accesses.
__used void
__sync_synchronize(void)
{
	__asm__ volatile ("" : : : "memory");
}
