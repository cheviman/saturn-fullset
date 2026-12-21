#ifndef _FIBER_H_
#define _FIBER_H_

/**
 * @file
 * @brief Fibers: execution contexts with their own stacks that a program switches between with fiber_yield().
 */

#include <sys/cdefs.h>

#include <sys/types.h>

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/registers.h>

/** A fiber: a saved execution context with its own stack. */
typedef struct fiber fiber_t;

/** The entry point of a fiber: a function that takes no arguments and returns void. */
typedef void (*fiber_entry_t)(void);

/** The fiber's saved state: CPU registers, stack size, and stack pointer. */
struct fiber {
    /** The CPU register file saved when the fiber was last suspended. */
    cpu_registers_t reg_file;
    /** The size in bytes of the allocated stack, rounded up to a power of two and clamped between 16 and 4096. */
    ssize_t size;
    /** Pointer to the fiber's stack memory; the stack grows towards lower addresses. */
    uint8_t *stack;
} __aligned(16);

static_assert(sizeof(fiber_t) == ((92 + 20)));

/**
 * Callback that allocates aligned memory for a fiber stack.
 *
 * @param align The required alignment.
 * @param amount The number of bytes to allocate.
 * @returns A pointer to the allocated memory, or NULL on failure.
 */
typedef void *(*fiber_stack_alloc_t)(size_t align, size_t amount);
/**
 * Callback that frees memory previously allocated by fiber_stack_alloc_t.
 *
 * @param p The pointer to free.
 */
typedef void (*fiber_stack_free_t)(void *p);

/**
 * Saves the multiply-accumulate registers (MACH and MACL) into the fiber's register file.
 *
 * @param fiber The fiber whose MAC registers are to be saved.
 *
 * ### Example
 * @code{.c}
 * fiber_t my_fiber;
 * fiber_context_mac_save(&my_fiber);
 * @endcode
 */
static inline void __always_inline
fiber_context_mac_save(fiber_t *fiber)
{
    fiber->reg_file.mach = cpu_reg_mach_get();
    fiber->reg_file.macl = cpu_reg_macl_get();
}

/**
 * Restores the multiply-accumulate registers (MACH and MACL) from the fiber's register file.
 *
 * @param fiber The fiber whose MAC registers are to be restored.
 *
 * ### Example
 * @code{.c}
 * extern fiber_t my_fiber; // saved before with fiber_context_mac_save
 * fiber_context_mac_restore(&my_fiber);
 * @endcode
 */
static inline void __always_inline
fiber_context_mac_restore(fiber_t *fiber)
{
    cpu_reg_mach_set(fiber->reg_file.mach);
    cpu_reg_macl_set(fiber->reg_file.macl);
}

/**
 * Initializes the parent fiber context with the current dual master stack and VBR.
 *
 * ### Example
 * @code{.c}
 * fiber_init();
 * @endcode
 */
extern void fiber_init(void);
/**
 * Sets the callbacks used to allocate and free fiber stacks; defaults to memalign and free when NULL is passed.
 *
 * @param stack_alloc The allocation callback, or NULL to use memalign.
 * @param stack_free The deallocation callback, or NULL to use free.
 *
 * ### Example
 * @code{.c}
 * extern void *my_alloc(size_t align, size_t amount); // the program's own
 * extern void my_free(void *p);
 * fiber_stack_allocator_set(my_alloc, my_free);
 * @endcode
 */
extern void fiber_stack_allocator_set(fiber_stack_alloc_t stack_alloc, fiber_stack_free_t stack_free);

/**
 * Initializes a fiber with a new stack and entry point; the stack is rounded to the next power of two and clamped to
 * 16–4096 bytes.
 *
 * Every register the first switch to the fiber loads is set here, whatever the fiber_t held before: R0 to R14 at 0,
 * and SR with the caller's interrupt mask and S bit and T, Q and M clear, so the entry runs at the caller's interrupt
 * level (#767).
 *
 * @param fiber The fiber to initialize.
 * @param stack_size The requested stack size in bytes.
 * @param entry The function to call when the fiber first runs.
 * @returns 0 on success, -1 if stack allocation failed.
 *
 * ### Example
 * @code{.c}
 * extern void my_entry(void); // the program's own
 * static fiber_t my_fiber;
 * fiber_fiber_init(&my_fiber, 1024, my_entry);
 * @endcode
 */
extern int32_t fiber_fiber_init(fiber_t *fiber, ssize_t stack_size, fiber_entry_t entry);
/**
 * Gives the fiber's stack back to the stack allocator's free function, then clears the stack field and the stack
 * pointer in its register file; on a fiber already deinitialized it frees nothing.
 *
 * @param fiber The fiber to deinitialize.
 *
 * ### Example
 * @code{.c}
 * extern fiber_t my_fiber; // from fiber_fiber_init
 * fiber_fiber_deinit(&my_fiber);
 * @endcode
 */
extern void fiber_fiber_deinit(fiber_t *fiber);

/**
 * Switches execution to another fiber (or the parent if to is NULL), masking interrupts during the switch.
 *
 * @param to The fiber to switch to, or NULL to switch to the parent fiber.
 *
 * ### Example
 * @code{.c}
 * extern fiber_t other_fiber; // from fiber_fiber_init
 * fiber_yield(&other_fiber);
 * @endcode
 */
extern void fiber_yield(fiber_t *to);

#endif /* !_FIBER_H_ */
