/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_CPU_DUAL_H_
#define _JANUS_CPU_DUAL_H_

/// @file
/// @brief Declares the dual-CPU helpers: master/slave notification, communication mode,
/// entry handlers, and stack accessors.

#include <stdint.h>

#include <scu/map.h>
#include <cpu/frt.h>
#include <cpu/registers.h>
#include <cpu/which.h>

__BEGIN_DECLS

/// @defgroup CPU_DUAL CPU Dual

/// @addtogroup CPU_DUAL
/// @{

/// The communication mode used for the slave CPU.
typedef enum cpu_dual_comm_mode {
    /// @brief Use polling for master/slave CPU communication.
    /// @details The slave CPU directly polls for a notification from the
    /// master CPU.
    CPU_DUAL_ENTRY_POLLING,
    /// @brief Use the CPU-FRT ICI interrupt for master/slave CPU communication.
    /// @details An interrupt is fired when the master CPU sends a
    /// notification to the slave CPU.
    CPU_DUAL_ENTRY_ICI
} cpu_dual_comm_mode_t;

/// Callback for master CPU entry point.
typedef void (*cpu_dual_master_entry_t)(void);
/// Callback for slave CPU entry point.
typedef void (*cpu_dual_slave_entry_t)(void);

/// @brief From the slave CPU, notify the master CPU.
///
/// @details Calling this function will send a notification to the master CPU,
/// which calls the entry handler set via @ref cpu_dual_master_set.
///
/// Nothing happens should the master CPU entry handler be `NULL`
///
/// The effects of multiple calls to this function while the master CPU entry
/// handler is executing may differ depending on the communication mode set by
/// @ref cpu_dual_comm_mode_set.
///
/// @see cpu_dual_master_set
/// @see cpu_dual_master_clear
///
/// ### Example
/// @code{.c}
/// // on the slave, when its part is done: the master runs what cpu_dual_master_set gave it
/// cpu_dual_master_notify();
/// @endcode
static inline void __always_inline
cpu_dual_master_notify(void)
{
    MEMORY_WRITE(16, SINIT, 0xFFFF);
}

/// @brief From the master CPU, notify the slave CPU.
///
/// @details Calling this function will send a notification to the slave CPU,
/// which calls the entry handler set via @ref cpu_dual_slave_set.
///
/// Nothing happens should the slave CPU entry handler be `NULL`
///
/// The effects of multiple calls to this function while the slave CPU entry
/// handler is executing may differ depending on the communication mode set by
/// @ref cpu_dual_comm_mode_set.
///
/// @see cpu_dual_slave_set
/// @see cpu_dual_slave_clear
///
/// ### Example
/// @code{.c}
/// // on the master: the slave runs what cpu_dual_slave_set gave it
/// cpu_dual_slave_notify();
/// @endcode
static inline void __always_inline
cpu_dual_slave_notify(void)
{
    MEMORY_WRITE(16, MINIT, 0xFFFF);
}

/// @brief From either CPU, wait for a notification from the other CPU.
///
/// @details This function blocks until a notification from the other CPU is
/// received.
///
/// The notification is a flag of this CPU's FRT (FTCSR's ICF) and nothing else: a
/// program that clears FTCSR by itself can lose one, and this function then never
/// returns (#992). Where that would stop a program, let the other CPU count what it has
/// done in uncached memory before it notifies, and wait on that count as well, as the
/// job system does (cpu/job.h).
///
/// ### Example
/// @code{.c}
/// cpu_dual_slave_notify();
/// cpu_dual_notification_wait(); // until the slave notifies the master back
/// @endcode
static inline void __always_inline
cpu_dual_notification_wait(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    while ((cpu_ioregs->ftcsr & 0x80) == 0x00) {
    }

    cpu_ioregs->ftcsr &= ~0x80;
}

/// @brief Obtain the top of the master CPU stack.
///
/// @details The pointer the master CPU can be changed per application via
/// changing the `IP_MASTER_STACK_ADDR` variable in the application `Makefile`.
///
/// @note The stack grows downward toward zero. Be sure to also specify an
/// address on a 4-byte boundary.
///
/// @returns A pointer.
///
/// ### Example
/// @code{.c}
/// const uintptr_t top = (uintptr_t)cpu_dual_master_stack_get();
/// const uintptr_t end = (uintptr_t)cpu_dual_master_stack_end_get();
/// uint32_t bytes = top - end; // the master's stack, its guard's bytes at the end
/// @endcode
static inline void * __always_inline
cpu_dual_master_stack_get(void)
{
    extern uint32_t __master_stack;

    return (void *)&__master_stack;
}

/// @brief Obtain the end of the master CPU stack: its lowest address, the top less the stack's size
/// (`IP_MASTER_STACK_SIZE` in the disc's `saturn_add_disc`, #194).
///
/// @details The stack's lowest bytes are the stack guard's (cpu/ubc.h): a write there stops the program.
///
/// @returns A pointer.
///
/// ### Example
/// @code{.c}
/// const uintptr_t top = (uintptr_t)cpu_dual_master_stack_get();
/// const uintptr_t end = (uintptr_t)cpu_dual_master_stack_end_get();
/// uint32_t bytes = top - end; // the master's stack, its guard's bytes at the end
/// @endcode
static inline void * __always_inline
cpu_dual_master_stack_end_get(void)
{
    extern uint32_t __master_stack_end;

    return (void *)&__master_stack_end;
}

/// @brief Obtain the top of the slave CPU stack.
///
/// @details The pointer the slave CPU can be changed per application via
/// changing the `IP_SLAVE_STACK_ADDR` variable in the application `Makefile`.
///
/// @note The stack grows downward toward zero. Be sure to also specify an
/// address on a 4-byte boundary.
///
/// @returns A pointer.
///
/// ### Example
/// @code{.c}
/// const uintptr_t top = (uintptr_t)cpu_dual_slave_stack_get();
/// const uintptr_t end = (uintptr_t)cpu_dual_slave_stack_end_get();
/// uint32_t bytes = top - end; // the slave's stack
/// @endcode
static inline void * __always_inline
cpu_dual_slave_stack_get(void)
{
    extern uint32_t __slave_stack;

    return (void *)&__slave_stack;
}

/// @brief Obtain the end of the slave CPU stack: its lowest address, the top less the stack's size
/// (`IP_SLAVE_STACK_SIZE` in the disc's `saturn_add_disc`, #194).
///
/// @returns A pointer.
///
/// ### Example
/// @code{.c}
/// const uintptr_t top = (uintptr_t)cpu_dual_slave_stack_get();
/// const uintptr_t end = (uintptr_t)cpu_dual_slave_stack_end_get();
/// uint32_t bytes = top - end; // the slave's stack
/// @endcode
static inline void * __always_inline
cpu_dual_slave_stack_end_get(void)
{
    extern uint32_t __slave_stack_end;

    return (void *)&__slave_stack_end;
}

/// @ingroup CPU_INTC_HELPERS
/// @brief Clear the master CPU entry handler.
#define cpu_dual_master_clear() do {                                           \
    cpu_dual_master_set(NULL);                                                 \
} while (false)

/// @ingroup CPU_INTC_HELPERS
/// @brief Clear the slave CPU entry handler.
#define cpu_dual_slave_clear() do {                                            \
    cpu_dual_slave_set(NULL);                                                  \
} while (false)

/// @brief Select or change the master-slave CPU communication mode.
///
/// @details Upon changing the communication @p mode, the slave CPU is
/// completely re-initialized. The call returns once a notification sent to the
/// slave is kept for it, so one sent right after the call is answered.
///
/// @param mode The communication mode.
///
/// ### Example
/// @code{.c}
/// cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_ICI);
/// @endcode
extern void cpu_dual_comm_mode_set(cpu_dual_comm_mode_t mode);

/// @ingroup CPU_INTC_HELPERS
/// @brief Set the entry handler for the master CPU.
///
/// @details When the master CPU calls @ref cpu_dual_master_notify, @p entry will
/// be invoked. The @p entry handler can be `NULL`
///
/// @param entry The entry handler.
///
/// @see cpu_dual_master_notify
/// @see cpu_dual_master_clear
///
/// ### Example
/// @code{.c}
/// static void slave_done(void)
/// {
/// 	// on the master, when the slave calls cpu_dual_master_notify()
/// }
///
/// static void start(void)
/// {
/// 	cpu_dual_master_set(slave_done);
/// }
/// @endcode
extern void cpu_dual_master_set(cpu_dual_master_entry_t entry);

/// @ingroup CPU_INTC_HELPERS
/// @brief Set the entry handler for the slave CPU.
///
/// @details When the master CPU calls @ref cpu_dual_slave_notify, @p entry will
/// be invoked. The @p entry handler can be `NULL`
///
/// @param entry The entry handler.
///
/// @see cpu_dual_slave_notify
/// @see cpu_dual_slave_clear
///
/// ### Example
/// @code{.c}
/// static void slave_work(void)
/// {
/// 	// on the slave, when the master calls cpu_dual_slave_notify()
/// }
///
/// static void start(void)
/// {
/// 	cpu_dual_slave_set(slave_work);
/// }
/// @endcode
extern void cpu_dual_slave_set(cpu_dual_slave_entry_t entry);

/// @brief Obtain which of the two CPUs this function was called on.
///
/// @returns Which CPU.
///
/// ### Example
/// @code{.c}
/// cpu_which_t which = cpu_dual_executor_get();
/// @endcode
static inline cpu_which_t __always_inline
cpu_dual_executor_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    return (cpu_which_t)((cpu_ioregs->bcr1 >> 15) & 0xFFFF);
}

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_DUAL_H_ */
