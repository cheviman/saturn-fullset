/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_SORT_H_
#define _MIC3D_SORT_H_

#include <assert.h>
#include <stdint.h>

#include "state.h"

typedef struct sort_single {
    int16_t next_single;
} __aligned(2) sort_single_t;

/* Commands that go in no sort list, linked through their singles in the order
 * they were given: from head to tail, both 0 with none (#1145) */
typedef struct sort_chain {
    uint32_t head;
    uint32_t tail;
} sort_chain_t;

typedef struct sort {
    sort_single_t *singles_pool;
    sort_list_t *sort_lists_pool;

    /* The last single taken of singles_pool, whose single 0 is the end of a
     * list */
    uint32_t singles_index;
    uint32_t max_depth;

    /* The program's commands under every sort list and over them (#1145) */
    sort_chain_t under;
    sort_chain_t over;
} sort_t;

/* A command of sort list z, on top of the list's others. The program's sort
 * lists are set (__sort_insert) */
static inline void __always_inline
__sort_face_insert(uint32_t z)
{
    sort_t * const sort = __state.sort;

    /* Keep track of the max depth used to save time when iterating */
    if (z > sort->max_depth) {
        sort->max_depth = z;
    }

    sort_list_t * const list_head = &sort->sort_lists_pool[z];

    const uint32_t index = sort->singles_index + 1;

    sort->singles_index = index;
    sort->singles_pool[index].next_single = list_head->head;

    list_head->head = index;
}

/* A command right after the one of entry sibling in its sort list, whichever
 * list that is: a quad of the same face (render.c's _inner_command_cut, #1124).
 * A command's entry is its index in the command tables' pool plus 1 */
static inline void __always_inline
__sort_face_insert_after(uint32_t sibling)
{
    sort_t * const sort = __state.sort;

    const uint32_t index = sort->singles_index + 1;

    sort->singles_index = index;
    sort->singles_pool[index].next_single =
        sort->singles_pool[sibling].next_single;
    sort->singles_pool[sibling].next_single = index;
}

/* The last count commands taken go at the end of chain, in the order they
 * were taken. Each takes its single as a sorted one does, so that command
 * tables and singles keep the same index; their tables and singles being one
 * after another, the chain is made once a call, not once a command */
static inline void __always_inline
__sort_chain_append(sort_chain_t *chain, uint32_t count)
{
    sort_t * const sort = __state.sort;

    if (count == 0) {
        return;
    }

    sort_single_t * const singles = sort->singles_pool;

    const uint32_t first = sort->singles_index + 1;
    const uint32_t last = sort->singles_index + count;

    for (uint32_t index = first; index < last; index++) {
        singles[index].next_single = index + 1;
    }
    singles[last].next_single = 0;

    if (chain->tail == 0) {
        chain->head = first;
    } else {
        singles[chain->tail].next_single = first;
    }

    chain->tail = last;
    sort->singles_index = last;
}

void __sort_init(void);
void __sort_reset(void);
void __sort_insert(uint32_t z);
void __sort_iterate(void);
void __sort_chain_iterate(const sort_chain_t *chain);

#endif /* _MIC3D_SORT_H_ */
