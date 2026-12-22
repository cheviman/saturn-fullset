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

void
__sort_iterate(void)
{
    sort_t * const sort = __state.sort;

    assert(sort->sort_lists_pool != NULL);

    sort_list_t *list_head;
    list_head = &sort->sort_lists_pool[sort->max_depth];

    for (; list_head >= sort->sort_lists_pool; list_head--) {
        if (list_head->head == 0) {
            continue;
        }

        const sort_single_t *single;
        single = &sort->singles_pool[list_head->head];

        list_head->head = 0;

        while (true) {
            __render_single(single);

            if (single->next_single == 0) {
                break;
            }

            single = &sort->singles_pool[single->next_single];
        }
    }
}
