#include <assert.h>
#include <stdlib.h>

#include "arena.h"

/* Every block starts on a 16-byte boundary, the alignment arena_alloc always
 * gave (it rounded with uint32_pow2_round(x, 4)) */
#define ARENA_ALIGN 16

void
arena_init(arena_t *arena, void *base, size_t byte_size)
{
    assert(arena != NULL);
    assert(base != NULL);
    assert(byte_size > 0);

    /* The arena ends where the caller's buffer ends: rounding the size up
     * handed out bytes past it */
    arena->buffer_size = byte_size;
    arena->buffer = base;
    arena->buffer_end = (void *)((uintptr_t)arena->buffer + arena->buffer_size);

    arena_reset(arena);
}

void *
arena_alloc(arena_t *arena, size_t byte_size)
{
    assert(arena != NULL);

    const uintptr_t buffer_end = (uintptr_t)arena->buffer_end;
    /* The start of the block is aligned, not its end, and in uintptr_t:
     * rounding in uint32_t truncates a pointer on a 64-bit host */
    const uintptr_t block_pos =
        ((uintptr_t)arena->buffer_offset + (ARENA_ALIGN - 1)) &
        ~((uintptr_t)ARENA_ALIGN - 1);

    /* Written so that neither side can wrap */
    if ((block_pos > buffer_end) || (byte_size > (buffer_end - block_pos))) {
        return NULL;
    }

    arena->buffer_offset = (void *)(block_pos + byte_size);

    return (void *)block_pos;
}

void
arena_reset(arena_t *arena)
{
    assert(arena != NULL);

    arena->buffer_offset = arena->buffer;
}
