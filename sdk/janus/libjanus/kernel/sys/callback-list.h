/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_KERNEL_SYS_CALLBACK_LIST_H_
#define _JANUS_KERNEL_SYS_CALLBACK_LIST_H_

/// @file
/// @brief Callback list management: typed callbacks invoked by index, with add, remove, and process
/// operations.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdint.h>

#include <stdbool.h>

__BEGIN_DECLS

/// @brief Index into a callback list identifying a registered callback.
typedef int32_t callback_id_t;

/// @brief Function pointer type for a callback, receiving an opaque work pointer.
typedef void (*callback_handler_t)(void *work);

/// @brief A single callback slot: a handler function and its opaque work pointer.
typedef struct callback {
    /// @brief The function to invoke, or the internal default no-op when unset.
    callback_handler_t handler;
    /// @brief Opaque pointer passed as the argument to the handler.
    void *work;
} callback_t;

/// @brief An ordered array of callback slots with a fixed capacity.
typedef struct callback_list {
    /// @brief Pointer to the array of callback slots.
    callback_t *callbacks;
    /// @brief Number of slots in the callbacks array.
    uint32_t count;
} callback_list_t;

/// @brief Invokes the callback's handler with its work pointer.
/// @details For a slot one CPU sets and reads, its code and its interrupts: every slot of Janus's own (the SCU's
/// interrupts reach the master alone, and their setters check it; each CPU's DMAC and SCI tables are its own). The pair is read with two
/// plain loads; callback_set() stores it with this CPU's interrupts masked, so a call in an interrupt never sees half
/// of a set (#762). A slot the other CPU sets too takes callback_shared_set() and callback_shared_call(): this CPU's
/// cache doesn't see the other CPU's stores (#781).
//? A call preempted between its two loads by a higher interrupt that sets the same slot gets one pair's handler with
//? the other's work: the loads aren't masked, as they weren't before #781, since a mask costs every call (#794).
//? No slot of Janus's is set from an interrupt that can preempt its reader, as far as is known.
/// @param callback Pointer to the callback to invoke.
/// @par Example
/// @code{.c}
/// callback_t cb;
/// callback_init(&cb);
/// callback_set(&cb, NULL, NULL);
/// callback_call(&cb);
/// @endcode
static inline void __always_inline
callback_call(const callback_t *callback)
{
    assert(callback != NULL);
    assert(callback->handler != NULL);

    callback->handler(callback->work);
}

/// @brief Invokes the handler of a slot both CPUs set, with its work pointer.
/// @details The pair is read whole, as callback_shared_set() last stored it on either CPU: under the lock that takes,
/// through the slot's cache-through address (the SH-2's cache doesn't see the other CPU's stores). The handler is
/// called after the lock is given back, so it may set slots itself. Not from an NMI handler: the lock is taken with
/// the CPU's interrupts masked, which an NMI is not. Dearer than callback_call(): with Janus's four slots of the
/// V-blank-in on these functions, the native's handler took about 200 master cycles more (#781, #794).
/// @param callback Pointer to the callback to invoke.
/// @par Example
/// @code{.c}
/// static callback_t cb;
/// callback_shared_set(&cb, NULL, NULL);
/// callback_shared_call(&cb);
/// @endcode
extern void callback_shared_call(const callback_t *callback);

/// @brief Allocates a callback list with the given number of slots.
/// @param count Number of callback slots to allocate.
/// @return Pointer to the new callback list, or NULL on failure.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(8);
/// callback_list_free(list);
/// @endcode
extern callback_list_t *callback_list_alloc(uint32_t count);
/// @brief Frees a callback list and its backing storage.
/// @param callback_list Pointer to the callback list to free.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_list_free(list);
/// @endcode
extern void callback_list_free(callback_list_t *callback_list);
/// @brief Initializes a callback list in-place from a caller-provided array.
/// @param callback_list Pointer to the callback list structure to initialize.
/// @param callbacks Pointer to the array of callback slots.
/// @param count Number of slots in the array.
/// @par Example
/// @code{.c}
/// callback_t slots[4];
/// callback_list_t list;
/// callback_list_init(&list, slots, 4);
/// @endcode
extern void callback_list_init(callback_list_t *callback_list,
    callback_t *callbacks, uint32_t count);

/// @brief Invokes every callback in the list from index 0 to the last.
/// @param callback_list Pointer to the callback list to process.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_list_process(list);
/// callback_list_free(list);
/// @endcode
extern void callback_list_process(callback_list_t *callback_list);
/// @brief Invokes every callback in the list from the last index down to 0.
/// @param callback_list Pointer to the callback list to process in reverse.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_list_rev_process(list);
/// callback_list_free(list);
/// @endcode
extern void callback_list_rev_process(callback_list_t *callback_list);
/// @brief Invokes every callback in the list from index 0 to the last, each slot cleared as it is taken.
/// @details Each slot is read and reset to the default no-op in one step, with this CPU's interrupts masked, and
/// called after it, so a slot added meanwhile by an interrupt or by a callback of the list is either called now or
/// kept for the next time: never cleared without its call, as an add between callback_list_process() and
/// callback_list_clear() can be (#781). A list one CPU adds to; one both CPUs add to takes
/// callback_list_shared_process_clear().
/// @param callback_list Pointer to the callback list to process and clear.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_list_process_clear(list);
/// callback_list_free(list);
/// @endcode
extern void callback_list_process_clear(callback_list_t *callback_list);
/// @brief callback_list_process_clear() for a list both CPUs add to.
/// @details Each slot is read through its cache-through address and reset under the lock callback_shared_call()
/// takes, and called after the lock is given back: an add of either CPU is called now or kept for the next time.
/// The adds take callback_list_shared_callback_add() (#781).
/// @param callback_list Pointer to the callback list to process and clear.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_list_shared_process_clear(list);
/// callback_list_free(list);
/// @endcode
extern void callback_list_shared_process_clear(callback_list_t *callback_list);

/// @brief Registers a handler in the first free slot of the list.
/// @details The free slot is found and taken with this CPU's interrupts masked, so an interrupt that adds meanwhile
/// takes another (#781). A list one CPU adds to; one both CPUs add to takes callback_list_shared_callback_add().
/// @param callback_list Pointer to the callback list.
/// @param handler Function to call when the callback is invoked.
/// @param work Opaque pointer passed to the handler.
/// @return The callback_id_t index of the new callback, or -1 if the list is full.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_id_t id = callback_list_callback_add(list, NULL, NULL);
/// callback_list_free(list);
/// @endcode
extern callback_id_t callback_list_callback_add(callback_list_t *callback_list,
    callback_handler_t handler, void *work);
/// @brief callback_list_callback_add() for a list both CPUs add to.
/// @details The free slot is found and taken under the lock, reading each slot through its cache-through address:
/// two CPUs that add at once take two slots, and callback_list_shared_process_clear() on the other CPU can't clear
/// the slot between the two (#781).
/// @param callback_list Pointer to the callback list.
/// @param handler Function to call when the callback is invoked.
/// @param work Opaque pointer passed to the handler.
/// @return The callback_id_t index of the new callback, or -1 if the list is full.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_id_t id = callback_list_shared_callback_add(list, NULL, NULL);
/// callback_list_free(list);
/// @endcode
extern callback_id_t callback_list_shared_callback_add(callback_list_t *callback_list,
    callback_handler_t handler, void *work);
/// @brief Resets the slot at the given index back to the default no-op handler.
/// @param callback_list Pointer to the callback list.
/// @param id Index of the callback to remove.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_id_t id = callback_list_callback_add(list, NULL, NULL);
/// callback_list_callback_remove(list, id);
/// callback_list_free(list);
/// @endcode
extern void callback_list_callback_remove(callback_list_t *callback_list,
    callback_id_t id);
/// @brief Resets every slot in the list to the default no-op handler.
/// @param callback_list Pointer to the callback list to clear.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_list_clear(list);
/// callback_list_free(list);
/// @endcode
extern void callback_list_clear(callback_list_t *callback_list);

/// @brief Initializes a single callback slot to the default no-op handler with NULL work.
/// @param callback Pointer to the callback to initialize.
/// @par Example
/// @code{.c}
/// callback_t cb;
/// callback_init(&cb);
/// @endcode
extern void callback_init(callback_t *callback);
/// @brief Sets a callback's handler and work pointer.
/// @details Safe against this CPU's interrupts: the pair is stored with them masked, so a call in one gets the old
/// pair or the new one (#762). For a slot one CPU sets and reads: one the other CPU sets too takes
/// callback_shared_set() (#781).
/// @param callback Pointer to the callback to set.
/// @param handler Function to call, or NULL to fall back to the default no-op.
/// @param work Opaque pointer passed to the handler.
/// @par Example
/// @code{.c}
/// callback_t cb;
/// callback_init(&cb);
/// callback_set(&cb, NULL, NULL);
/// @endcode
extern void callback_set(callback_t *callback, callback_handler_t handler,
    void *work);
/// @brief Sets the handler and work pointer of a slot both CPUs set or read.
/// @details Safe against the interrupts of both CPUs: the pair is stored with this CPU's interrupts masked and under
/// a lock the other CPU's callback_shared_call() takes too, so a call on either CPU gets the old pair or the new one
/// (#762, #781). The slot is read with callback_shared_call() alone, and gets its first pair from a callback_init()
/// or a callback_shared_set() (NULL for the default no-op) before the other CPU uses it.
/// @param callback Pointer to the callback to set.
/// @param handler Function to call, or NULL to fall back to the default no-op.
/// @param work Opaque pointer passed to the handler.
/// @par Example
/// @code{.c}
/// static callback_t cb;
/// callback_shared_set(&cb, NULL, NULL);
/// @endcode
extern void callback_shared_set(callback_t *callback, callback_handler_t handler,
    void *work);

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_CALLBACK_LIST_H_ */
