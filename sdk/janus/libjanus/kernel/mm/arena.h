#ifndef _JANUS_KERNEL_MM_ARENA_H_
#define _JANUS_KERNEL_MM_ARENA_H_

/// @file
/// @brief Bump allocator over a caller-provided buffer with 16-byte aligned blocks.

#include <stdint.h>
#include <stddef.h>

/// @brief State of a bump arena: buffer bounds, total size, and current offset.
typedef struct {
    /// @brief Pointer to the start of the caller-provided memory block.
    void *buffer;
    /// @brief Pointer one past the end of the caller-provided memory block.
    void *buffer_end;
    /// @brief Total byte size of the caller-provided buffer.
    size_t buffer_size;

    /// @brief Current write position; advances with each allocation.
    void *buffer_offset;
} arena_t;

/// @brief Initializes an arena over a caller-provided buffer and resets it.
/// @param arena Pointer to the arena structure to initialize.
/// @param base Pointer to the start of the memory buffer.
/// @param byte_size Size of the buffer in bytes.
///
/// ### Example
/// @code{.c}
/// char buf[1024];
/// arena_t arena;
/// arena_init(&arena, buf, sizeof(buf));
/// @endcode
void arena_init(arena_t *arena, void *base, size_t byte_size);

/// @brief Allocates a 16-byte aligned block from the arena.
/// @param arena Pointer to an initialized arena.
/// @param byte_size Number of bytes to allocate.
/// @return Pointer to the allocated block, or NULL if insufficient space.
///
/// ### Example
/// @code{.c}
/// char buf[256];
/// arena_t arena;
/// arena_init(&arena, buf, sizeof(buf));
/// void *p = arena_alloc(&arena, 64);
/// @endcode
void *arena_alloc(arena_t *arena, size_t byte_size);

/// @brief Resets the arena so the next allocation starts at the buffer beginning.
/// @param arena Pointer to an initialized arena.
///
/// ### Example
/// @code{.c}
/// char buf[128];
/// arena_t arena;
/// arena_init(&arena, buf, sizeof(buf));
/// arena_reset(&arena);
/// @endcode
void arena_reset(arena_t *arena);

#endif /* !_JANUS_KERNEL_MM_ARENA_H_ */
