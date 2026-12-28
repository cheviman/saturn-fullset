/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_CPU_SYNC_H_
#define _JANUS_CPU_SYNC_H_

/// @file
/// @brief Declares spinlock and mutex primitives for SH-2 CPU synchronization via HWRAM locks.

#include <stdint.h>
#include <stdbool.h>

#include <sys/cdefs.h>

#include <scu/map.h>

__BEGIN_DECLS

/// @defgroup CPU_SYNC CPU Synchronization
///
/// @details All functions, otherwise noted make use of an exclusive area in the
/// first `0x4000` bytes of HWRAM for all the lock variables. The size of the
/// "lock array" is 256 bytes, and each lock variable is 1-byte.
///
/// For the lock array, the user is responsible for keeping track of usage.
/// There is no way to determine which locks are being used.

/// @addtogroup CPU_SYNC
/// @{

/// @brief An 8-bit integer value representing the lock index in the BIOS lock
/// array.
typedef uint8_t cpu_sync_lock_t;

/// @brief Provide functionality of mutual exclusion.
///
/// @details Implementation of the mutex is using test-and-set CPU instruction
/// `tas.b`.
///
/// @param b The lock index in the lock array.
///
/// @returns `true` if locking was previously unlocked, otherwise `false`.
///
/// ### Example
/// @code{.c}
/// if (cpu_sync_mutex(0)) {
/// 	// this CPU holds lock 0
/// 	cpu_sync_mutex_clear(0);
/// }
/// @endcode
__BEGIN_ASM
static inline bool __always_inline
cpu_sync_mutex(cpu_sync_lock_t b)
{
        /* The lock's address is C's to work out, and the asm takes it whole in one
         * register. An add inside the asm changed an operand of its own, and tas.b
         * could be given another register: the index, taken as an address (#1121). */
        volatile uint8_t * const lock =
            (volatile uint8_t *)HWRAM_UNCACHED(0x00000B00 + b);

        __register uint32_t result;

        /* TAS.B sets T when the byte was zero and sets its bit 7, with the bus held
         * between the read and the write. "memory": what the lock guards is not to
         * be read or written before it is taken.
         *
         * Comparing cpu_sync_mutex()'s value costs extra instructions: T already
         * says it, without the MOVT. */
        __declare_asm("\ttas.b @%[lock]\n"
                      "\tmovt %[result]"
            /* Output */
            : [result] "=r" (result)
            /* Input */
            : [lock] "r" (lock)
            /* Clobbers */
            : "t", "memory");

        return result;
}
__END_ASM

/// @brief Clear the lock.
///
/// @warning The clearing of @p b is not atomic.
///
/// @param b The lock index in the lock array.
///
/// ### Example
/// @code{.c}
/// if (cpu_sync_mutex(0)) {
/// 	// this CPU holds lock 0
/// 	cpu_sync_mutex_clear(0);
/// }
/// @endcode
static inline void __always_inline
cpu_sync_mutex_clear(cpu_sync_lock_t b)
{
        /* The compiler keeps the writes made under the lock before its release: a volatile store
         * alone doesn't hold back the others (#1121) */
        __declare_asm("" : : : "memory");

        MEMORY_WRITE(8, HWRAM_UNCACHED(0x00000B00 + b), 0x00);
}

/// @brief Provide functionality of a spinlock.
///
/// @details Busy wait in a loop while repeatedly checking if the @p b is
/// available.
///
/// @param b The lock index in the lock array.
///
/// ### Example
/// @code{.c}
/// cpu_sync_spinlock(1);
/// // critical section
/// cpu_sync_spinlock_clear(1);
/// @endcode
__BEGIN_ASM
static inline void __always_inline
cpu_sync_spinlock(cpu_sync_lock_t b)
{
        volatile uint8_t * const lock =
            (volatile uint8_t *)HWRAM_UNCACHED(0x00000B00 + b);

        /* As in cpu_sync_mutex() */
        __declare_asm("1:\n"
                      "\ttas.b @%[lock]\n"
                      "\tbf 1b"
            /* Output */
            :
            /* Input */
            : [lock] "r" (lock)
            /* Clobbers */
            : "t", "memory");
}
__END_ASM

/// @brief Clear the lock.
///
/// @warning The clearing of @p b is not atomic.
///
/// @param b The lock index in the lock array.
///
/// ### Example
/// @code{.c}
/// cpu_sync_spinlock(1);
/// // the work under lock 1
/// cpu_sync_spinlock_clear(1);
/// @endcode
static inline void __always_inline
cpu_sync_spinlock_clear(cpu_sync_lock_t b)
{
        cpu_sync_mutex_clear(b);
}

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_SYNC_H_ */
