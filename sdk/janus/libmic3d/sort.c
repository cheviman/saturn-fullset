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

/* As __sort_iterate, for a frame with faces clipped to a portal's rectangle
 * (#1016): the VDP1 has one, so before a face of another than the last one's
 * goes a command that sets it */
void
__sort_windows_iterate(void)
{
    render_t * const render = __state.render;
    sort_t * const sort = __state.sort;

    assert(sort->sort_lists_pool != NULL);

    const sort_single_t * const singles = sort->singles_pool;
    vdp1_cmdt_t * const cmdts = render->cmdts_pool;
    const uint32_t link_base = render->sort_link;

    sort_list_t * const first_list = sort->sort_lists_pool;

    vdp1_cmdt_t *last_cmdt;
    last_cmdt = render->sort_cmdt;

    const window_t *window;
    window = NULL;

    for (sort_list_t *list_head = &first_list[sort->max_depth];
         list_head >= first_list; list_head--) {
        uint32_t index = list_head->head;

        list_head->head = 0;

        for (; index != 0; index = singles[index].next_single) {
            vdp1_cmdt_t * const cmdt = &cmdts[index - 1];

            if ((cmdt->cmd_pmod & PMOD_USER_CLIPPING_INSIDE) != 0) {
                vdp1_cmdt_t * const window_cmdt =
                    __render_window_cmdt_make(index - 1, &window);

                if (window_cmdt != NULL) {
                    vdp1_cmdt_link_set(last_cmdt,
                        (window_cmdt - cmdts) + link_base);

                    last_cmdt = window_cmdt;
                }
            }

            vdp1_cmdt_link_set(last_cmdt, (index - 1) + link_base);

            last_cmdt = cmdt;
        }
    }

    render->sort_cmdt = last_cmdt;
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
