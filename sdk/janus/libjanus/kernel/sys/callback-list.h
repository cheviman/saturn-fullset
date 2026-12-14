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
/// @details The pair is read whole, as callback_set() or callback_init() last stored it on either CPU: under the
/// lock those take, through the slot's cache-through address (the SH-2's cache doesn't see the other CPU's stores).
/// The handler is called after the lock is given back, so it may set slots itself. Not from an NMI handler: the
/// lock is taken with the CPU's interrupts masked, which an NMI is not (#781).
/// @param callback Pointer to the callback to invoke.
/// @par Example
/// @code{.c}
/// callback_t cb;
/// callback_init(&cb);
/// callback_set(&cb, NULL, NULL);
/// callback_call(&cb);
/// @endcode
extern void callback_call(const callback_t *callback);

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
/// @details Each slot is read and reset to the default no-op in one step and called after it, so a slot set or added
/// meanwhile, by an interrupt or by the other CPU, is either called now or kept for the next time: never cleared
/// without its call, as a set between callback_list_process() and callback_list_clear() can be (#781).
/// @param callback_list Pointer to the callback list to process and clear.
/// @par Example
/// @code{.c}
/// callback_list_t *list = callback_list_alloc(4);
/// callback_list_process_clear(list);
/// callback_list_free(list);
/// @endcode
extern void callback_list_process_clear(callback_list_t *callback_list);

/// @brief Registers a handler in the first free slot of the list.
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
/// @details Safe against the interrupts of both CPUs: the pair is stored with this CPU's interrupts masked and under
/// a lock the other CPU's callback_call() takes too, so a call on either CPU gets the old pair or the new one (#762,
/// #781).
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

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_CALLBACK_LIST_H_ */
