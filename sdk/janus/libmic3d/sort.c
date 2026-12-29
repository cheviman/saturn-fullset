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
    sort->under = (sort_chain_t){ 0 };
    sort->over = (sort_chain_t){ 0 };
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

/* chain's commands after the last one linked, as __sort_iterate links a sort
 * list's */
void
__sort_chain_iterate(const sort_chain_t *chain)
{
    render_t * const render = __state.render;
    const sort_t * const sort = __state.sort;

    const sort_single_t * const singles = sort->singles_pool;
    vdp1_cmdt_t * const cmdts = render->cmdts_pool;
    const uint32_t link_base = render->sort_link;

    vdp1_cmdt_t *last_cmdt = render->sort_cmdt;

    for (uint32_t index = chain->head; index != 0;
         index = singles[index].next_single) {
        vdp1_cmdt_link_set(last_cmdt, (index - 1) + link_base);

        last_cmdt = &cmdts[index - 1];
    }

    render->sort_cmdt = last_cmdt;
}
