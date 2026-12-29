/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <gamemath/defs.h>

#include "internal.h"

void
__sort_init(void)
{
    workarea_mic3d_t * const workarea = __state.workarea;

    sort_t * const sort = __state.sort;

    sort->singles_pool = (void *)workarea->sort_singles;

    __sort_reset();
}

void
__sort_reset(void)
{
    sort_t * const sort = __state.sort;

    sort->singles_index = 0;
    sort->max_depth = 0;
}

void
__sort_insert(uint32_t z)
{
    assert(__state.sort->sort_lists_pool != NULL);

    __sort_face_insert(z);
}

/* The last count commands taken go in sort list z as a run, drawn from the
 * first taken to the last: the whole run is spliced at the head, so it is
 * under what is inserted in z after it and over what was there (#1145) */
void
__sort_run_insert(uint32_t z, uint32_t count)
{
    sort_t * const sort = __state.sort;

    assert(sort->sort_lists_pool != NULL);

    if (count == 0) {
        return;
    }

    if (z > sort->max_depth) {
        sort->max_depth = z;
    }

    sort_list_t * const list_head = &sort->sort_lists_pool[z];
    sort_single_t * const singles = sort->singles_pool;

    const uint32_t first = sort->singles_index + 1;
    const uint32_t last = sort->singles_index + count;

    for (uint32_t index = first; index < last; index++) {
        singles[index].next_single = index + 1;
    }

    singles[last].next_single = list_head->head;
    list_head->head = first;

    sort->singles_index = last;
}

void
__sort_iterate(void)
{
    render_t * const render = __state.render;
    sort_t * const sort = __state.sort;

    assert(sort->sort_lists_pool != NULL);

    const sort_single_t * const singles = sort->singles_pool;
    vdp1_cmdt_t * const cmdts = render->cmdts_pool;
    const uint32_t link_base = render->sort_link;

    sort_list_t * const first_list = sort->sort_lists_pool;

    sort_list_t *list_head;
    list_head = &first_list[sort->max_depth];

    vdp1_cmdt_t *last_cmdt;
    last_cmdt = render->sort_cmdt;

    for (; list_head >= first_list; list_head--) {
        uint32_t index = list_head->head;

        if (index == 0) {
            continue;
        }

        list_head->head = 0;

        do {
            /* A single's command table is the one of its own index, from 0:
             * command tables and singles are always allocated together, one
             * after another, each from its pool, whose single 0 is the end of
             * a list. This implementation will be an issue should we implement
             * the ability for users to insert their command tables into the
             * sort */
            const uint32_t link = index - 1;

            vdp1_cmdt_link_set(last_cmdt, link + link_base);

            last_cmdt = &cmdts[link];

            index = singles[index].next_single;
        } while (index != 0);
    }

    render->sort_cmdt = last_cmdt;
}
